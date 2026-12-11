// Download.File.cpp
// SimpleCraft Launcher 1.6.0.0 - 并发能力检测 / 分片下载 / 线程清理
#include "Launcher.Common.h"
#include "Download.Internal.h"
#include <cstdio>
#include <algorithm>
// ---------------------------------------------------------------------------
// 1.5.7.2 并发下载：系统能力检测 + 分片多线程下载
// ---------------------------------------------------------------------------
static int CountPhysicalCores() {
    DWORD len = 0;
    if (!GetLogicalProcessorInformation(NULL, &len)) {
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) return 0;
    }
    size_t count = (size_t)len / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION) + 1;
    std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> info(count);
    if (!GetLogicalProcessorInformation(info.data(), &len)) return 0;
    count = (size_t)len / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION);
    int cores = 0;
    for (size_t i = 0; i < count; ++i)
        if (info[i].Relationship == RelationProcessorCore) ++cores;
    return cores;
}

DownloadCapability Downloader_GetCapability() {
    DownloadCapability cap;
    cap.logicalCpus = 1;
    cap.physicalCpus = 1;
    cap.availMemMB = -1;
    cap.suggestedThreads = 1;
    cap.multiSupported = FALSE;

    SYSTEM_INFO si;
    GetSystemInfo(&si);
    if (si.dwNumberOfProcessors > 0) cap.logicalCpus = (int)si.dwNumberOfProcessors;

    int phys = CountPhysicalCores();
    cap.physicalCpus = (phys > 0) ? phys : cap.logicalCpus;

    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms))
        cap.availMemMB = (long long)(ms.ullAvailPhys / (1024ull * 1024ull));

    // 建议线程数：不超过逻辑核心，也不超过物理核心的 2 倍（避免超线程抢同一执行单元），上限 8
    int byCpu = cap.logicalCpus;
    if (cap.physicalCpus * 2 < byCpu) byCpu = cap.physicalCpus * 2;
    if (byCpu > 8) byCpu = 8;

    if (!System_IsWin7OrGreater()) {
        cap.reason = L"系统版本低于 Windows 7，WinHTTP 分段请求不可靠，使用单线程下载";
    } else if (cap.logicalCpus < 2) {
        cap.reason = L"只有 1 个逻辑核心，使用单线程下载";
    } else if (cap.availMemMB >= 0 && cap.availMemMB < 512) {
        cap.reason = Format(L"可用物理内存仅 %lld MB（低于 512 MB），使用单线程下载", cap.availMemMB);
    } else if (byCpu < 2) {
        cap.reason = L"可用核心数不足，使用单线程下载";
    } else {
        cap.multiSupported = TRUE;
        cap.suggestedThreads = byCpu;
        cap.reason = Format(L"逻辑核心 %d / 物理核心 %d / 可用内存 %lld MB，支持最多 %d 线程",
                            cap.logicalCpus, cap.physicalCpus, cap.availMemMB, byCpu);
    }
    return cap;
}

int Downloader_GetDownloadThreads() {
    DownloadCapability cap = Downloader_GetCapability();
    if (!cap.multiSupported) return 1;
    int want = g_Settings.downloadThreads;
    if (want <= 0) want = DOWNLOAD_THREADS_DEFAULT;
    if (want > DOWNLOAD_THREADS_MAX) want = DOWNLOAD_THREADS_MAX;
    if (want < 1) want = 1;
    return want;
}

// 1.6.4.0：线程上限 256，超过 64 时分批等待。
void Downloader_WaitAllHandles(const std::vector<HANDLE>& handles) {
    size_t i = 0;
    while (i < handles.size()) {
        size_t n = handles.size() - i;
        if (n > MAXIMUM_WAIT_OBJECTS) n = MAXIMUM_WAIT_OBJECTS;
        WaitForMultipleObjects((DWORD)n, &handles[i], TRUE, INFINITE);
        i += n;
    }
}

// 解析 206 响应里的 Content-Range: bytes 0-0/123456，取出总大小
static long long QueryContentRangeTotal(HINTERNET req) {
    WCHAR buf[256];
    DWORD len = sizeof(buf);
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, L"Content-Range",
                             buf, &len, WINHTTP_NO_HEADER_INDEX))
        return -1;
    size_t chars = (size_t)len / sizeof(WCHAR);
    while (chars > 0 && (buf[chars - 1] == L'\0' || buf[chars - 1] == L'\r' || buf[chars - 1] == L'\n'))
        --chars;
    std::wstring s(buf, chars);
    size_t slash = s.find(L'/');
    if (slash == std::wstring::npos) return -1;
    std::wstring tail = s.substr(slash + 1);
    while (!tail.empty() && (tail.back() == L' ' || tail.back() == L'\r' || tail.back() == L'\n'))
        tail.pop_back();
    if (tail.empty() || tail == L"*") return -1;
    return (long long)std::wcstoll(tail.c_str(), NULL, 10);
}

namespace {

struct SegTask {
    std::wstring url;
    std::wstring file;          // 分片文件：<目标>.part.<序号>
    long long    start, end;    // 字节区间，含端点
    long long    total;         // 整个文件大小，用于算进度
    int          pctStart, pctEnd;
    volatile LONGLONG* done;    // 所有分片累计已下载字节
    volatile LONG*     failed;  // 分片失败计数
};

static void ReportSegProgress(const SegTask* t, long long doneBytes) {
    if (t->total <= 0 || t->pctEnd <= t->pctStart) return;
    int pct = t->pctStart + (int)((long long)(t->pctEnd - t->pctStart) * doneBytes / t->total);
    if (pct > t->pctEnd) pct = t->pctEnd;
    Progress_SetPercent(pct);
}

static DWORD WINAPI SegWorker(LPVOID p) {
    DownloaderThreadScope scope;          // 线程退出时关闭本线程的 WinHTTP 会话
    SegTask* t = (SegTask*)p;
    const long long need = t->end - t->start + 1;
    long long accounted = 0;              // 已计入全局进度的本片字节，避免重试时重复累加

    for (int attempt = 0; attempt < 3; ++attempt) {
        if (Progress_IsCancelled()) break;

        long long have = FileSizeOf(t->file);
        if (have < 0) have = 0;
        if (have > need) have = need;
        if (have > accounted) {
            InterlockedExchangeAdd64(t->done, have - accounted);
            accounted = have;
        }
        if (have >= need) return 0;       // 这片已经下完（上次中断后续传）

        HttpHandle h;
        std::wstring err;
        if (!OpenRequest(t->url, h, err)) { Sleep(500 * (attempt + 1)); continue; }

        std::wstring range = L"Range: bytes=" + std::to_wstring(t->start + have) + L"-" +
                             std::to_wstring(t->end) + L"\r\n";
        DWORD status = 0;
        if (!SendRequest(h, range, status, err)) { Sleep(500 * (attempt + 1)); continue; }
        if (status != 206) break;         // 服务器/代理不再支持分段

        FILE* fp = _wfopen(t->file.c_str(), have > 0 ? L"ab" : L"wb");
        if (!fp) break;

        std::vector<char> buf(65536);
        long long got = have;
        bool ioOk = true;
        for (;;) {
            if (Progress_IsCancelled()) { ioOk = false; break; }
            DWORD rd = 0;
            if (!WinHttpReadData(h.req, buf.data(), (DWORD)buf.size(), &rd)) { ioOk = false; break; }
            if (rd == 0) break;
            if (fwrite(buf.data(), 1, rd, fp) != rd) { ioOk = false; break; }
            got += rd;
            accounted += rd;
            long long totalDone = InterlockedExchangeAdd64(t->done, (long long)rd) + (long long)rd;
            ReportSegProgress(t, totalDone);
            if (got >= need) break;
        }
        fclose(fp);
        if (got >= need) return 0;
        if (!ioOk) Sleep(500 * (attempt + 1));
    }

    InterlockedIncrement(t->failed);
    return 0;
}

static bool ConcatSegments(const std::vector<SegTask>& tasks, const std::wstring& part, std::wstring& err) {
    FILE* out = _wfopen(part.c_str(), L"wb");
    if (!out) { err = L"无法写入文件: " + part; return false; }
    std::vector<char> buf(1024 * 1024);
    for (size_t i = 0; i < tasks.size(); ++i) {
        FILE* in = _wfopen(tasks[i].file.c_str(), L"rb");
        if (!in) { fclose(out); err = L"分片文件丢失: " + tasks[i].file; return false; }
        for (;;) {
            if (Progress_IsCancelled()) {
                fclose(in); fclose(out); DeleteFileW(part.c_str());
                err = L"用户取消"; return false;
            }
            size_t rd = fread(buf.data(), 1, buf.size(), in);
            if (rd == 0) break;
            if (fwrite(buf.data(), 1, rd, out) != rd) {
                fclose(in);
                fclose(out);
                err = L"写入磁盘失败";
                return false;
            }
        }
        bool bad = ferror(in) != 0;
        fclose(in);
        if (bad) { fclose(out); err = L"读取分片文件失败"; return false; }
    }
    fflush(out);
    fclose(out);
    return true;
}

// 分片下载：探测服务器是否支持 Range → 切分 → 多线程各自下载 → 顺序合并 → 校验
static bool DownloadSegmented(const std::wstring& url, const std::wstring& file, int threads,
                              int pctStart, int pctEnd,
                              const std::wstring& sha1, long long expectedSize,
                              std::wstring& err) {
    long long total = -1;
    {
        HttpHandle h;
        DWORD status = 0;
        if (!OpenRequest(url, h, err)) { err = L"探测失败：" + err; return false; }
        if (!SendRequest(h, L"Range: bytes=0-0\r\n", status, err)) { err = L"探测失败：" + err; return false; }
        if (status != 206) { err = Format(L"服务器不支持 Range（HTTP %u）", status); return false; }
        total = QueryContentRangeTotal(h.req);
        if (total <= 0) { err = L"响应缺少有效的 Content-Range"; return false; }
    }
    if (expectedSize >= 0 && total != expectedSize) {
        err = Format(L"远端大小 %lld 与预期 %lld 不符", total, expectedSize);
        return false;
    }
    if (Progress_IsCancelled()) { err = L"用户取消"; return false; }

    int n = threads;
    const long long kMinSeg = 2 * 1024 * 1024;   // 每片至少 2 MB，否则线程开销不划算
    while (n > 1 && total / n < kMinSeg) --n;
    if (n < 2) { err = L"文件太小，不值得分片"; return false; }

    std::wstring part = file + L".part";
    std::wstring meta = part + L".meta";
    size_t slash = file.find_last_of(L"\\/");
    if (slash != std::wstring::npos) EnsureFolder(file.substr(0, slash));

    // 1.6.2.6：分片下载支持断点续传。
    // .meta 记录 total 和分片数；只有两者都与本次一致时才复用旧分片，
    // 否则旧分片的区间对不上，必须丢掉重下。
    bool reuse = false;
    {
        FILE* mf = _wfopen(meta.c_str(), L"rb");
        if (mf) {
            long long mt = -1; int mn = 0;
            if (fwscanf(mf, L"%lld %d", &mt, &mn) == 2 && mt == total && mn == n) reuse = true;
            fclose(mf);
        }
    }
    if (!reuse) {
        // 旧分片数可能比这次多，统一清到上限，避免残留。
        for (int i = 0; i < DOWNLOAD_THREADS_MAX; ++i)
            DeleteFileW((part + L"." + std::to_wstring(i)).c_str());
    }
    {
        FILE* mf = _wfopen(meta.c_str(), L"wb");
        if (mf) { fwprintf(mf, L"%lld %d\n", total, n); fclose(mf); }
    }

    std::vector<SegTask> tasks((size_t)n);
    // 32 位构建下 InterlockedExchangeAdd64 要求 8 字节对齐
    DECLSPEC_ALIGN(8) volatile LONGLONG done = 0;
    volatile LONG failed = 0;

    const long long chunk = total / n;
    for (int i = 0; i < n; ++i) {
        long long start = (long long)i * chunk;
        long long end = (i == n - 1) ? (total - 1) : (start + chunk - 1);
        SegTask& t = tasks[(size_t)i];
        t.url = url;
        t.file = part + L"." + std::to_wstring(i);
        t.start = start;
        t.end = end;
        t.total = total;
        t.pctStart = pctStart;
        t.pctEnd = pctEnd;
        t.done = &done;
        t.failed = &failed;
        // 旧分片过大（上次边界不同/文件被替换）时直接丢弃这一片。
        long long need = end - start + 1;
        if (FileSizeOf(t.file) > need) DeleteFileW(t.file.c_str());
    }

    std::vector<HANDLE> handles;
    handles.reserve((size_t)n);
    for (int i = 0; i < n; ++i) {
        HANDLE h = CreateThread(NULL, 0, SegWorker, &tasks[(size_t)i], 0, NULL);
        if (h) handles.push_back(h);
        else InterlockedIncrement(&failed);
    }
    if (!handles.empty()) {
        // 必须等所有线程退出，它们持有 tasks 的指针
        Downloader_WaitAllHandles(handles);
        for (size_t i = 0; i < handles.size(); ++i) CloseHandle(handles[i]);
    }

    bool ok = (failed == 0) && !Progress_IsCancelled();
    if (Progress_IsCancelled()) err = L"用户取消";
    if (ok) {
        for (int i = 0; i < n; ++i) {
            long long need = tasks[(size_t)i].end - tasks[(size_t)i].start + 1;
            if (FileSizeOf(tasks[(size_t)i].file) != need) { err = L"分片不完整"; ok = false; break; }
        }
    }
    if (ok) ok = ConcatSegments(tasks, part, err);
    if (ok && Progress_IsCancelled()) {
        // 合并期间用户点了返回：不能把刚合并好的文件当成完整下载结果。
        ok = false;
        err = L"用户取消";
    }
    if (ok) {
        long long merged = FileSizeOf(part);
        if (merged != total) {
            ok = false;
            err = Format(L"合并后大小不符 (%lld/%lld)", merged, total);
        } else if (!sha1.empty()) {
            std::wstring actual;
            if (!Sha1OfFile(part, actual)) { ok = false; err = L"计算 SHA-1 失败"; }
            else if (!SameHash(actual, sha1)) { ok = false; err = L"SHA-1 校验失败"; }
        }
        if (ok && !MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            ok = false;
            err = L"重命名下载文件失败";
        }
    }

    if (ok) {
        for (int i = 0; i < n; ++i) DeleteFileW(tasks[(size_t)i].file.c_str());
        DeleteFileW(meta.c_str());
    } else {
        // 1.6.3.0：用户取消时只保留完整文件，未完成的分片全部清掉；
        // 网络失败仍保留分片，下一次可续传。
        if (Progress_IsCancelled()) {
            Downloader_CleanupPartial(file);
            LauncherLog_InfoM(L"ModDownload", L"下载已取消，已清理未完成分片：%ls",
                              FileNameOf(file).c_str());
            return false;
        }
        // 合并或 SHA 失败说明数据本身坏了，丢掉分片重新下。
        bool allComplete = true;
        for (int i = 0; i < n; ++i) {
            long long need = tasks[(size_t)i].end - tasks[(size_t)i].start + 1;
            if (FileSizeOf(tasks[(size_t)i].file) != need) { allComplete = false; break; }
        }
        if (allComplete) {
            for (int i = 0; i < n; ++i) DeleteFileW(tasks[(size_t)i].file.c_str());
            DeleteFileW(meta.c_str());
        }
        DeleteFileW(part.c_str());
        return false;
    }
    if (pctEnd > pctStart) Progress_SetPercent(pctEnd);
    return true;
}

static void CleanupSegParts(const std::wstring& file) {
    Downloader_CleanupPartial(file);
}

} // namespace

void Downloader_CleanupPartial(const std::wstring& file) {
    std::wstring part = file + L".part";
    DeleteFileW(part.c_str());
    DeleteFileW((part + L".meta").c_str());
    for (int i = 0; i < DOWNLOAD_THREADS_MAX; ++i)
        DeleteFileW((part + L"." + std::to_wstring(i)).c_str());
}

bool Downloader_HttpGetToFileMulti(const std::wstring& url, const std::wstring& file,
                                   int pctStart, int pctEnd,
                                   const std::wstring& sha1, long long size) {
    if (Downloader_VerifyFile(file, sha1, size)) {
        if (pctEnd > pctStart) Progress_SetPercent(pctEnd);
        return true;
    }

    DownloadCapability cap = Downloader_GetCapability();
    int threads = Downloader_GetDownloadThreads();
    static LONG s_logged = 0;
    if (InterlockedCompareExchange(&s_logged, 1, 0) == 0) {
        LauncherLog_InfoM(L"ModDownload", L"下载线程检测：%ls → 本次使用 %d 线程",
                          cap.reason.c_str(), threads);
    }

    if (threads > 1) {
        std::wstring err;
        if (DownloadSegmented(url, file, threads, pctStart, pctEnd, sha1, size, err)) {
            CleanupSegParts(file);
            return true;
        }
        if (Progress_IsCancelled()) {
            Downloader_CleanupPartial(file);
            return false;
        }
        // 分片不可用时退回单线程续传，行为与 1.5.7 一致
        LauncherLog_WarnM(L"ModDownload", L"分片下载未启用（%ls），回退单线程", err.c_str());
        Progress_SetPercent(pctStart);
    }
    bool ok = DownloadWithRetry(url, file, pctStart, pctEnd, sha1, size);
    if (ok) CleanupSegParts(file);
    else if (Progress_IsCancelled()) Downloader_CleanupPartial(file);
    return ok;
}


bool Downloader_HttpGetToFile(const std::wstring& url, const std::wstring& file,
                              const std::wstring& sha1, long long size) {
    return DownloadWithRetry(url, file, 0, 0, sha1, size);
}

