// Download.Version.cpp
// SimpleCraft Launcher 1.6.0.0 - JSON 校验 / 规则 / manifest / 版本文件补全与校验
#include "Launcher.Common.h"
#include "Download.Internal.h"
#include "Version.Merge.h"
#include <cstdio>
#include <algorithm>
#include <set>
// ---------------------------------------------------------------------------
// JSON validation
// ---------------------------------------------------------------------------
bool IsValidJsonContent(const std::string& body) {
    if (body.empty()) return false;
    std::string s = body;
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF &&
        (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
        s.erase(0, 3);
    mj::Value v;
    return mj::Parse(s, v);
}

static bool IsValidJsonFile(const std::wstring& path) {
    if (!FileExists(path)) return false;
    std::wstring w = ReadFileUtf8W(path);
    if (w.empty()) return false;
    mj::Value v;
    return mj::Parse(W2U8(w), v);
}

bool WriteTextFileAtomic(const std::wstring& path, const std::string& body) {
    size_t pos = path.find_last_of(L"\\/");
    if (pos != std::wstring::npos) EnsureFolder(path.substr(0, pos));
    std::wstring tmp = path + L".part";
    FILE* fp = _wfopen(tmp.c_str(), L"wb");
    if (!fp) return false;
    size_t w = body.empty() ? 0 : fwrite(body.data(), 1, body.size(), fp);
    fclose(fp);
    if (w != body.size()) { DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Rules (OS + features)
// ---------------------------------------------------------------------------
static bool FeatureMatches(const mj::Value& features, const RuleContext& ctx) {
    if (features.type != mj::Value::OBJECT) return true;
    for (size_t i = 0; i < features.obj.size(); ++i) {
        const std::string& key = features.obj[i].first;
        const mj::Value& v = features.obj[i].second;
        if (v.type != mj::Value::BOOL) continue;
        bool actual = false;
        if (key == "is_demo_user")                     actual = ctx.demo;
        else if (key == "has_custom_resolution")       actual = ctx.customResolution;
        else if (key == "has_quick_plays_support")     actual = ctx.quickPlay;
        else if (key == "is_quick_play_singleplayer")  actual = ctx.quickPlay;
        else if (key == "is_quick_play_multiplayer")   actual = ctx.quickPlay;
        else if (key == "is_quick_play_realms")        actual = ctx.quickPlay;
        else actual = false;
        if (actual != v.b) return false;
    }
    return true;
}

bool RulesAllow(const mj::Value& item, const RuleContext& ctx) {
    const mj::Value* rules = item.find("rules");
    if (!rules || rules->type != mj::Value::ARRAY) return true;

    bool allowed = false;
    for (size_t i = 0; i < rules->arr.size(); ++i) {
        const mj::Value& rule = rules->arr[i];
        const mj::Value* action = rule.find("action");
        if (!action || action->type != mj::Value::STRING) continue;

        bool match = true;
        const mj::Value* os = rule.find("os");
        if (os && os->type == mj::Value::OBJECT) {
            const mj::Value* name = os->find("name");
            if (name && name->type == mj::Value::STRING && name->str != "windows") match = false;
            const mj::Value* arch = os->find("arch");
            if (arch && arch->type == mj::Value::STRING) {
                bool is64 = !g_Java32;
                if (arch->str == "x86" && is64) match = false;
                if ((arch->str == "x86_64" || arch->str == "amd64") && !is64) match = false;
            }
        }
        if (match) {
            const mj::Value* features = rule.find("features");
            if (features && !FeatureMatches(*features, ctx)) match = false;
        }
        if (!match) continue;
        if (action->str == "allow") allowed = true;
        else if (action->str == "disallow") allowed = false;
    }
    return allowed;
}

bool LibRulesAllow(const mj::Value& lib) {
    RuleContext ctx;
    return RulesAllow(lib, ctx);
}

// ---------------------------------------------------------------------------
// Version manifest
// ---------------------------------------------------------------------------
static std::vector<McVersion> g_Versions;

void Downloader_GetVersionsCopy(std::vector<McVersion>& out) {
    DlLock lk;
    out = g_Versions;
}

std::wstring Downloader_GetVersionUrl(const std::wstring& id) {
    DlLock lk;
    for (size_t i = 0; i < g_Versions.size(); ++i)
        if (g_Versions[i].id == id) return g_Versions[i].url;
    return std::wstring();
}

bool Downloader_IsVersionDownloaded(const std::wstring& id) {
    // 1.6.2.6：文件对话框可能改过 cwd，AbsPath 必须基于 exe 目录。
    SetCurrentDirectoryW(GetExeDir().c_str());
    if (id.empty() || id.find(L"..") != std::wstring::npos ||
        id.find(L'\\') != std::wstring::npos || id.find(L'/') != std::wstring::npos)
        return false;
    std::wstring dir = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + id);
    std::wstring js = dir + L"\\" + id + L".json";
    if (!FileExists(js)) return false;
    mj::Value root;
    if (!mj::Parse(W2U8(ReadFileUtf8W(js)), root)) return false;
    // 本体 jar（部分整合版本用父版本的 jar）
    std::wstring jar = dir + L"\\" + id + L".jar";
    if (FileExists(jar)) return true;
    if (const mj::Value* jf = root.find("jar")) {
        if (jf->type == mj::Value::STRING) {
            std::wstring jv = U82W(jf->str);
            if (FileExists(AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + jv + L"\\" + jv + L".jar"))) return true;
        }
    }
    // 整合版本必须父版本 JSON 和父版本 jar 都在，才算是“可启动的已安装版本”。
    // 旧版只搜字符串 "inheritsFrom"，父版本丢了也显示已安装。
    if (const mj::Value* in = root.find("inheritsFrom")) {
        if (in->type == mj::Value::STRING) {
            std::wstring pv = U82W(in->str);
            std::wstring pdir = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + pv);
            if (FileExists(pdir + L"\\" + pv + L".json") &&
                FileExists(pdir + L"\\" + pv + L".jar")) return true;
        }
    }
    return false;
}

static std::wstring ManifestCachePath() {
    return std::wstring(FOLDER_CACHE) + L"\\version_manifest.json";
}

static bool ReadWholeFile(const std::wstring& path, std::string& out) {
    FILE* fp = _wfopen(path.c_str(), L"rb");
    if (!fp) return false;
    _fseeki64(fp, 0, SEEK_END);
    long long sz = _ftelli64(fp);
    _fseeki64(fp, 0, SEEK_SET);
    if (sz <= 0) { fclose(fp); return false; }
    out.resize((size_t)sz);
    size_t got = fread(&out[0], 1, (size_t)sz, fp);
    fclose(fp);
    out.resize(got);
    return got > 0;
}

static void CacheManifest(const std::string& body) {
    if (body.empty()) return;
    EnsureFolder(FOLDER_CACHE);
    std::wstring path = ManifestCachePath();
    std::wstring tmp = path + L".part";
    FILE* fp = _wfopen(tmp.c_str(), L"wb");
    if (!fp) return;
    fwrite(body.data(), 1, body.size(), fp);
    fclose(fp);
    MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

static DWORD WINAPI ManifestFetchThread(LPVOID) {
    DownloaderThreadScope scope;
    std::string body;
    bool ok = false;
    bool bmcl = (g_Settings.downloadSource == DSM_BMCLAPI);
    if (!bmcl) {
        ok = Downloader_HttpGet(L"https://launchermeta.mojang.com/mc/game/version_manifest_v2.json", body);
    }
    if (!ok) ok = Downloader_HttpGet(L"https://launchermeta.mojang.com/mc/game/version_manifest.json", body);

    if (ok) {
        CacheManifest(body);
    } else if (ReadWholeFile(ManifestCachePath(), body)) {
        ok = true;
        LauncherLog_Warn(L"无法连接版本清单服务器，使用本地缓存");
        UI_SetStatus(L"无法连接官方源，已使用本地缓存的版本清单。");
    }

    std::vector<McVersion> list;
    if (ok) {
        mj::Value root;
        if (mj::Parse(body, root)) {
            const mj::Value* arr = root.find("versions");
            if (arr && arr->type == mj::Value::ARRAY) {
                for (size_t i = 0; i < arr->arr.size(); ++i) {
                    const mj::Value& it = arr->arr[i];
                    McVersion v;
                    const mj::Value* id = it.find("id");
                    const mj::Value* ty = it.find("type");
                    const mj::Value* u  = it.find("url");
                    const mj::Value* rt = it.find("releaseTime");
                    if (id && id->type == mj::Value::STRING) v.id = U82W(id->str);
                    if (ty && ty->type == mj::Value::STRING) v.type = U82W(ty->str);
                    if (u && u->type == mj::Value::STRING) v.url = U82W(u->str);
                    if (rt && rt->type == mj::Value::STRING) v.releaseTime = U82W(rt->str);
                    if (v.id.empty()) continue;
                    v.downloaded = Downloader_IsVersionDownloaded(v.id);
                    list.push_back(v);
                }
            }
        }
    }
    if (list.empty()) {
        LauncherLog_Error(L"获取版本清单失败");
        UI_SetStatus(L"获取版本清单失败，请检查网络或代理设置。");
        if (g_App.hMain) PostMessageW(g_App.hMain, WM_APP_VERSIONS_READY, 0, 0);
        return 0;
    }
    {
        DlLock lk;
        g_Versions = list;
    }
    if (g_App.hMain) PostMessageW(g_App.hMain, WM_APP_VERSIONS_READY, 0, 0);
    return 0;
}

void Downloader_FetchVersionManifestAsync() {
    HANDLE h = CreateThread(NULL, 0, ManifestFetchThread, NULL, 0, NULL);
    if (h) CloseHandle(h);
}

// ---------------------------------------------------------------------------
// Version files
// ---------------------------------------------------------------------------
bool EnsureJsonFile(const std::wstring& jsonFile, const std::wstring& fallbackUrl,
                           const std::wstring& sha1, long long size) {
    // 1.6.2.6：JSON 能解析不代表内容对。资源索引/版本描述如果大小或 SHA 不符，
    // 仍然要删掉重下，否则旧索引会让整批资源对象“看起来都在”。
    if (FileExists(jsonFile) && IsValidJsonFile(jsonFile) &&
        Downloader_VerifyFile(jsonFile, sha1, size)) return true;
    if (FileExists(jsonFile)) {
        LauncherLog_Warn(L"JSON 文件无效，删除重下: %ls", jsonFile.c_str());
        SetFileAttributesW(jsonFile.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(jsonFile.c_str());
    }
    if (fallbackUrl.empty()) return false;

    Progress_SetTask(L"下载版本描述文件...");
    std::string body;
    if (!Downloader_HttpGet(fallbackUrl, body) || body.empty()) return false;
    if (!IsValidJsonContent(body)) {
        SetLastErrorMsg(L"下载内容不是有效 JSON: " + fallbackUrl);
        return false;
    }
    if (!sha1.empty() && !SameHash(Sha1OfBytes(body.data(), body.size()), sha1)) {
        SetLastErrorMsg(L"版本描述文件 SHA-1 校验失败: " + fallbackUrl);
        return false;
    }
    if (size >= 0 && (long long)body.size() != size) {
        SetLastErrorMsg(L"版本描述文件大小不符: " + fallbackUrl);
        return false;
    }
    return WriteTextFileAtomic(jsonFile, body);
}


void AddTask(std::vector<DlTask>& tasks, const std::wstring& url, const std::wstring& path,
                    const std::wstring& sha1, long long size) {
    if (Downloader_VerifyFile(path, sha1, size)) return;
    DlTask t;
    t.url = url;
    t.path = path;
    t.sha1 = sha1;
    t.size = size;
    tasks.push_back(t);
}

void MergeLibraries(mj::Value& root, const mj::Value* parentLibs) {
    if (!parentLibs || parentLibs->type != mj::Value::ARRAY) return;
    mj::Value* ml = root.find("libraries");
    if (!ml || ml->type != mj::Value::ARRAY) {
        root.obj.push_back(std::make_pair(std::string("libraries"), *parentLibs));
        return;
    }
    std::set<std::string> existing;
    for (size_t i = 0; i < ml->arr.size(); ++i) {
        const mj::Value* n = ml->arr[i].find("name");
        if (n && n->type == mj::Value::STRING) existing.insert(n->str);
    }
    for (size_t i = 0; i < parentLibs->arr.size(); ++i) {
        const mj::Value* n = parentLibs->arr[i].find("name");
        if (n && n->type == mj::Value::STRING && existing.count(n->str)) continue;
        ml->arr.push_back(parentLibs->arr[i]);
    }
}

std::wstring NativesKey(const mj::Value& lib, const mj::Value& classifiers) {
    bool is64 = !g_Java32;
    const char* keys64[] = { "natives-windows-64", "natives-windows-x86_64", "natives-windows" };
    const char* keys32[] = { "natives-windows-32", "natives-windows-x86", "natives-windows" };
    const char** keys = is64 ? keys64 : keys32;
    for (int i = 0; i < 3; ++i) {
        if (classifiers.find(keys[i])) return U82W(keys[i]);
    }
    const mj::Value* natives = lib.find("natives");
    if (natives && natives->type == mj::Value::OBJECT) {
        const mj::Value* win = natives->find("windows");
        if (win && win->type == mj::Value::STRING) {
            std::string name = win->str;
            size_t p = name.find("${arch}");
            if (p != std::string::npos) name.replace(p, 7, is64 ? "64" : "32");
            if (classifiers.find(name.c_str())) return U82W(name);
        }
    }
    return std::wstring();
}

static void CollectVersionTasks(const mj::Value& root, const std::wstring& id,
                                std::vector<DlTask>& tasks) {
    std::wstring verDir = std::wstring(FOLDER_VERSIONS) + L"\\" + id;
    bool hasInherits = root.find("inheritsFrom") != nullptr;

    const mj::Value* dl = root.find("downloads");
    if (dl) {
        const mj::Value* cl = dl->find("client");
        if (cl) {
            const mj::Value* u = cl->find("url");
            const mj::Value* s = cl->find("sha1");
            const mj::Value* z = cl->find("size");
            if (u && u->type == mj::Value::STRING) {
                // 1.6.2.6：Forge/Fabric 的 inheritsFrom 版本本体没有 jar，
                // 旧版直接跳过 client 下载，父版本 jar 缺失时永远补不上。
                // 合并后的 downloads.client 属于父版本，落到父版本目录。
                std::wstring jar;
                if (!hasInherits) {
                    jar = verDir + L"\\" + id + L".jar";
                } else if (const mj::Value* in = root.find("inheritsFrom")) {
                    if (in->type == mj::Value::STRING) {
                        std::wstring parent = U82W(in->str);
                        jar = std::wstring(FOLDER_VERSIONS) + L"\\" + parent + L"\\" + parent + L".jar";
                    }
                }
                if (!jar.empty()) AddTask(tasks, U82W(u->str), jar,
                        s && s->type == mj::Value::STRING ? U82W(s->str) : std::wstring(),
                        (z && z->type == mj::Value::NUMBER) ? (long long)z->n : -1);
            }
        }
    }

    const mj::Value* libs = root.find("libraries");
    if (libs && libs->type == mj::Value::ARRAY) {
        for (size_t i = 0; i < libs->arr.size(); ++i) {
            const mj::Value& lib = libs->arr[i];
            if (!LibRulesAllow(lib)) continue;
            const mj::Value* d = lib.find("downloads");
            if (!d) {
                // Fabric profile 的库只有 name/url/sha1/size，没有 downloads。
                std::wstring rel, u, sha; long long sz = -1;
                if (MavenLibraryInfo(lib, rel, u, sha, sz))
                    AddTask(tasks, u, std::wstring(FOLDER_LIBRARIES) + L"\\" + rel, sha, sz);
                continue;
            }
            const mj::Value* art = d->find("artifact");
            if (art) {
                const mj::Value* path = art->find("path");
                const mj::Value* u = art->find("url");
                const mj::Value* s = art->find("sha1");
                const mj::Value* z = art->find("size");
                if (path && u && path->type == mj::Value::STRING && u->type == mj::Value::STRING) {
                    std::wstring p = U82W(path->str);
                    std::replace(p.begin(), p.end(), L'/', L'\\');
                    AddTask(tasks, U82W(u->str), std::wstring(FOLDER_LIBRARIES) + L"\\" + p,
                            s && s->type == mj::Value::STRING ? U82W(s->str) : std::wstring(),
                            (z && z->type == mj::Value::NUMBER) ? (long long)z->n : -1);
                }
            }
            const mj::Value* cls = d->find("classifiers");
            if (cls && cls->type == mj::Value::OBJECT) {
                // 同时准备 32/64 位 natives：用户之后换成 32 位 Java 也不用重新下载整个版本。
                for (size_t ci = 0; ci < cls->obj.size(); ++ci) {
                    const std::string& key = cls->obj[ci].first;
                    if (key.find("natives-windows") == std::string::npos) continue;
                    const mj::Value& c = cls->obj[ci].second;
                    const mj::Value* path = c.find("path");
                    const mj::Value* u = c.find("url");
                    const mj::Value* s = c.find("sha1");
                    const mj::Value* z = c.find("size");
                    if (path && u && path->type == mj::Value::STRING && u->type == mj::Value::STRING) {
                        std::wstring p = U82W(path->str);
                        std::replace(p.begin(), p.end(), L'/', L'\\');
                        AddTask(tasks, U82W(u->str), std::wstring(FOLDER_LIBRARIES) + L"\\" + p,
                                s && s->type == mj::Value::STRING ? U82W(s->str) : std::wstring(),
                                (z && z->type == mj::Value::NUMBER) ? (long long)z->n : -1);
                    }
                }
            }
        }
    }

    const mj::Value* ai = root.find("assetIndex");
    (void)ai;   // 1.6.4.0：资源索引与资源对象统一放到“下载原版资源文件”阶段处理
}

// ---------------------------------------------------------------------------
// Parallel downloads (1.5.6: 1-64 threads from settings)
// ---------------------------------------------------------------------------
struct ParallelCtx {
    std::vector<DlTask>* jobs;
    std::vector<char>* okFlags;   // 1.5.7.4：每个任务的结果，用于第二轮重试
    volatile LONG next;
    volatile LONG done;
    volatile LONG failed;
    volatile LONG logCount;
    int pctStart;
    int pctEnd;
    const WCHAR* label;
};

static DWORD WINAPI ParallelWorker(LPVOID param) {
    DownloaderThreadScope scope;
    ParallelCtx* c = (ParallelCtx*)param;
    LONG total = (LONG)c->jobs->size();
    for (;;) {
        if (Progress_IsCancelled()) break;
        LONG i = InterlockedIncrement(&c->next) - 1;
        if (i >= total) break;
        DlTask& t = (*c->jobs)[i];
        bool okOne = DownloadWithRetry(t.url, t.path, 0, 0, t.sha1, t.size);
        if (c->okFlags && i < (LONG)c->okFlags->size()) (*c->okFlags)[(size_t)i] = okOne ? 1 : 0;
        if (!okOne) {
            InterlockedIncrement(&c->failed);
            // 1.5.7.4：把失败的文件和原因写进日志，不再只报一句“有 N 个文件下载失败”
            LONG n = InterlockedIncrement(&c->logCount);
            if (n <= 5) LauncherLog_Warn(L"下载失败: %ls → %ls", t.url.c_str(), Downloader_LastError().c_str());
        }
        LONG d = InterlockedIncrement(&c->done);
        if (c->pctEnd > c->pctStart && (d % 2 == 0 || d == total)) {
            int pct = c->pctStart +
                (int)((long long)(c->pctEnd - c->pctStart) * d / (total > 0 ? total : 1));
            Progress_SetPercent(pct);
            Progress_SetTask(Format(L"%ls %d/%d", c->label, (int)d, (int)total).c_str());
        }
    }
    return 0;
}

int RunParallelDownloads(std::vector<DlTask>& jobs, int pctStart, int pctEnd, const WCHAR* label) {
    if (jobs.empty()) {
        if (pctEnd > pctStart) Progress_SetPercent(pctEnd);
        return 0;
    }
    std::vector<char> okFlags(jobs.size(), 0);
    ParallelCtx ctx;
    ctx.jobs = &jobs;
    ctx.okFlags = &okFlags;
    ctx.next = 0;
    ctx.done = 0;
    ctx.failed = 0;
    ctx.logCount = 0;
    ctx.pctStart = pctStart;
    ctx.pctEnd = pctEnd;
    ctx.label = label;

    // 1.6.4.0: 线程数取自设置，1-256；超过 64 时 Downloader_WaitAllHandles 分批等待。
    int workers = g_Settings.downloadThreads;
    if (workers < 1)  workers = DOWNLOAD_THREADS_DEFAULT;
    if (workers > DOWNLOAD_THREADS_MAX) workers = DOWNLOAD_THREADS_MAX;
    if (workers > (int)jobs.size()) workers = (int)jobs.size();
    if (workers < 1) workers = 1;

    // 只把真正创建成功的句柄放进数组：一旦某个 CreateThread 失败，
    // 旧写法会让数组中间出现 NULL，WaitForMultipleObjects 直接失败返回，
    // 后建的线程仍在读写栈上的 ctx / jobs（use-after-free），并泄漏句柄。
    std::vector<HANDLE> handles;
    handles.reserve((size_t)workers);
    for (int i = 0; i < workers; ++i) {
        HANDLE h = CreateThread(NULL, 0, ParallelWorker, &ctx, 0, NULL);
        if (h) handles.push_back(h);
    }
    if (handles.empty()) {
        ParallelWorker(&ctx);   // 无法建线程时退化为单线程，仍在本线程跑完
    } else {
        // 必须等所有工作线程真正退出，它们持有 &ctx 与 jobs 的裸指针
        Downloader_WaitAllHandles(handles);
        for (size_t i = 0; i < handles.size(); ++i) CloseHandle(handles[i]);
    }

    // 1.5.7.4：失败的文件再补一轮。新版本的库/资源动辄上千个小文件，
    // 单个 502 就让整次“补全”判失败太苛刻，而用户看到的就是“校验并补全失败”。
    if (ctx.failed > 0 && !Progress_IsCancelled()) {
        std::vector<DlTask> retry;
        for (size_t i = 0; i < jobs.size(); ++i)
            if (i < okFlags.size() && !okFlags[i]) retry.push_back(jobs[i]);
        if (!retry.empty()) {
            LauncherLog_Warn(L"%ls：%d 个文件失败，重试一轮", label, (int)retry.size());
            Progress_SetTask(Format(L"%ls 重试 %d 个失败文件...", label, (int)retry.size()).c_str());
            int failed2 = 0;
            for (size_t i = 0; i < retry.size(); ++i) {
                if (Progress_IsCancelled()) break;
                if (!DownloadWithRetry(retry[i].url, retry[i].path, 0, 0, retry[i].sha1, retry[i].size))
                    ++failed2;
            }
            ctx.failed = failed2;
        } else {
            ctx.failed = 0;
        }
    }
    if (Progress_IsCancelled()) {
        // 1.6.3.0：取消时把这一批任务里所有未完成分片清掉。
        // 已经完成并改名的文件不会被删除，下次下载会直接跳过。
        for (size_t i = 0; i < jobs.size(); ++i) Downloader_CleanupPartial(jobs[i].path);
        LauncherLog_WarnM(L"ModDownload", L"%ls：任务已取消，未完成文件已清理", label);
        return 0;
    }
    return (int)ctx.failed;
}

// ---------------------------------------------------------------------------
// Version ensure
// ---------------------------------------------------------------------------
// 1.5.7.4：结构自检。镜像/代理返回的 "{}"、被截断的页面、别的版本的 JSON
// 都能“解析成功”，旧代码当成有效文件 → 下载任务为空 → 秒完成 → 依赖一个都没下。
bool VersionJsonUsable(const mj::Value& root, const std::wstring& id) {
    if (root.type != mj::Value::OBJECT) return false;
    // 1.6.2.6：不再强制 libraries/inheritsFrom。合法的最小 profile 可能只有
    // id/mainClass/arguments，旧判定会把它当坏文件反复删除。
    if (!root.find("mainClass") && !root.find("libraries") &&
        !root.find("inheritsFrom") && !root.find("arguments") &&
        !root.find("minecraftArguments")) return false;
    if (const mj::Value* rid = root.find("id")) {
        if (rid->type == mj::Value::STRING && !rid->str.empty() && U82W(rid->str) != id)
            LauncherLog_Warn(L"版本 JSON 的 id(%ls) 与目录名(%ls) 不一致，按内容继续",
                             U82W(rid->str).c_str(), id.c_str());
    }
    return true;
}

bool Downloader_EnsureVersionFilesSync(const std::wstring& id, const std::wstring& fallbackUrl,
                                       int libStage, bool showJsonStage) {
    SetCurrentDirectoryW(GetExeDir().c_str());
    if (id.empty()) return false;
    LauncherLog_InfoM(L"ModDownload", L"开始检查版本文件：%ls", id.c_str());
    std::wstring verDir = std::wstring(FOLDER_VERSIONS) + L"\\" + id;
    std::wstring jsonFile = verDir + L"\\" + id + L".json";
    EnsureFolder(verDir);

    if (showJsonStage) {
        Progress_SetStage(STAGE_VERSION_JSON);
        Progress_SetTask(L"下载原版 json 文件...");
    }

    // 1.5.7.4：没给 URL 时从缓存的版本清单里找，保证“校验并补全”能修好一个缺 JSON 的版本
    std::wstring url = fallbackUrl.empty() ? Downloader_GetVersionUrl(id) : fallbackUrl;
    if (!EnsureJsonFile(jsonFile, url, L"", -1)) return false;

    mj::Value root;
    if (!mj::Parse(W2U8(ReadFileUtf8W(jsonFile)), root)) {
        SetLastErrorMsg(L"版本 JSON 解析失败: " + jsonFile);
        return false;
    }

    if (!VersionJsonUsable(root, id)) {
        LauncherLog_Warn(L"版本描述文件缺少必要字段，删除重下: %ls", jsonFile.c_str());
        SetFileAttributesW(jsonFile.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(jsonFile.c_str());
        mj::Value fresh;
        if (url.empty() || !EnsureJsonFile(jsonFile, url, L"", -1) ||
            !mj::Parse(W2U8(ReadFileUtf8W(jsonFile)), fresh) || !VersionJsonUsable(fresh, id)) {
            SetLastErrorMsg(L"版本描述文件不完整，且无法重新下载: " + id);
            return false;
        }
        root = fresh;
    }

    // 1.6.2.6：先确保父版本 JSON 落盘，再递归合并。
    // 旧代码在合并循环里顺手补父 JSON；改成共享合并后不能丢掉这一步。
    std::wstring parentId;
    if (const mj::Value* in = root.find("inheritsFrom"))
        if (in->type == mj::Value::STRING) parentId = U82W(in->str);
    for (int depth = 0; depth < 12 && !parentId.empty(); ++depth) {
        std::wstring parentJson = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + parentId +
                                          L"\\" + parentId + L".json");
        if (!IsValidJsonFile(parentJson)) {
            std::wstring purl = Downloader_GetVersionUrl(parentId);
            if (purl.empty() || !EnsureJsonFile(parentJson, purl, L"", -1)) break;
        }
        mj::Value parentRoot;
        if (!mj::Parse(W2U8(ReadFileUtf8W(parentJson)), parentRoot)) break;
        parentId.clear();
        if (const mj::Value* in2 = parentRoot.find("inheritsFrom"))
            if (in2->type == mj::Value::STRING) parentId = U82W(in2->str);
    }
    if (!MergeVersionJson(root, id, 12, true)) {
        SetLastErrorMsg(L"父版本 JSON 缺失或继承链不完整: " + id);
        return false;
    }

    std::vector<DlTask> tasks;
    CollectVersionTasks(root, id, tasks);

    // 1.5.7.4：下载前把任务数写进日志。以前“依赖一个没下却显示完成”时，
    // 日志里连一行线索都没有，只能靠猜。
    LauncherLog_InfoM(L"ModDownload", L"版本 %ls：待下载文件 %d 个", id.c_str(), (int)tasks.size());
    if (tasks.empty())
        LauncherLog_WarnM(L"ModDownload", L"版本 %ls 没有产生任何下载任务，检查版本 JSON 是否完整", id.c_str());

    Progress_SetStage(libStage);
    Progress_SetTask(libStage == STAGE_GAME_LIBS ? L"下载游戏支持库文件..." : L"下载原版支持库文件...");
    int failed = RunParallelDownloads(tasks, 0, 100,
        libStage == STAGE_GAME_LIBS ? L"下载游戏支持库文件" : L"下载原版支持库文件");
    if (Progress_IsCancelled()) return false;
    if (failed > 0) {
        SetLastErrorMsg(Format(L"有 %d 个文件下载失败，请重试", failed));
        return false;
    }
    return true;
}


// ---------------------------------------------------------------------------
// 1.5.6: Full verification of an installed version
// ---------------------------------------------------------------------------
bool Downloader_VerifyInstalledVersion(const std::wstring& id, std::wstring& report) {
    SetCurrentDirectoryW(GetExeDir().c_str());
    report.clear();
    if (id.empty()) { report = L"版本 ID 为空"; return false; }
    LauncherLog_InfoM(L"ModDownload", L"开始校验版本：%ls", id.c_str());
    std::wstring verDir = std::wstring(FOLDER_VERSIONS) + L"\\" + id;
    std::wstring jsonFile = verDir + L"\\" + id + L".json";
    if (!FileExists(jsonFile)) { report = L"版本 JSON 不存在: " + jsonFile; return false; }

    mj::Value root;
    if (!LoadVersionJsonMerged(id, root)) {
        report = L"版本 JSON 解析失败: " + jsonFile;
        return false;
    }
    if (!VersionJsonUsable(root, id)) {
        report = L"版本 JSON 不完整（缺少 mainClass/libraries/inheritsFrom/arguments），请重新下载该版本";
        LauncherLog_Warn(L"版本校验 %ls: %ls", id.c_str(), report.c_str());
        return false;
    }
    if (!FileExists(verDir + L"\\" + id + L".jar")) {
        if (const mj::Value* in = root.find("inheritsFrom")) {
            if (in->type == mj::Value::STRING) {
                std::wstring pv = U82W(in->str);
                std::wstring pdir = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + pv);
                if (!IsValidJsonFile(pdir + L"\\" + pv + L".json") ||
                    !FileExists(pdir + L"\\" + pv + L".jar")) {
                    report = L"父版本 " + pv + L" 的 JSON 或 jar 缺失，请重新下载该版本";
                    return false;
                }
            }
        }
    }

    int total = 0, missing = 0, bad = 0;
    std::wstring details;

    // 整合版本（Forge/Fabric/OptiFine）本体没有 jar，实际用的是父版本的
    std::wstring clientJar = verDir + L"\\" + id + L".jar";
    if (!FileExists(clientJar)) {
        if (const mj::Value* jf = root.find("jar")) {
            if (jf->type == mj::Value::STRING) {
                std::wstring jv = U82W(jf->str);
                clientJar = std::wstring(FOLDER_VERSIONS) + L"\\" + jv + L"\\" + jv + L".jar";
            }
        }
    }
    if (!FileExists(clientJar)) {
        if (const mj::Value* in = root.find("inheritsFrom")) {
            if (in->type == mj::Value::STRING) {
                std::wstring pv = U82W(in->str);
                clientJar = std::wstring(FOLDER_VERSIONS) + L"\\" + pv + L"\\" + pv + L".jar";
            }
        }
    }

    if (const mj::Value* dl = root.find("downloads")) {
        if (const mj::Value* cl = dl->find("client")) {
            if (cl->find("url")) {
                std::wstring sha1;
                long long size = -1;
                if (const mj::Value* s = cl->find("sha1")) if (s->type == mj::Value::STRING) sha1 = U82W(s->str);
                if (const mj::Value* z = cl->find("size")) if (z->type == mj::Value::NUMBER) size = (long long)z->n;
                ++total;
                if (!FileExists(clientJar)) { ++missing; if (details.size() < 4000) details += L"[缺失] " + clientJar + L"\n"; }
                else if (!Downloader_VerifyFile(clientJar, sha1, size)) { ++bad; if (details.size() < 4000) details += L"[损坏] " + clientJar + L"\n"; }
            }
        }
    }

    if (const mj::Value* libs = root.find("libraries")) {
        if (libs->type == mj::Value::ARRAY) {
            for (size_t i = 0; i < libs->arr.size(); ++i) {
                const mj::Value& lib = libs->arr[i];
                if (!LibRulesAllow(lib)) continue;
                const mj::Value* d = lib.find("downloads");
                if (!d) {
                    std::wstring rel, u, sha; long long sz = -1;
                    if (MavenLibraryInfo(lib, rel, u, sha, sz)) {
                        std::wstring full = AbsPath(std::wstring(FOLDER_LIBRARIES) + L"\\" + rel);
                        ++total;
                        if (!FileExists(full)) { ++missing; if (details.size() < 4000) details += L"[缺失] " + full + L"\n"; }
                        else if (!Downloader_VerifyFile(full, sha, sz)) { ++bad; if (details.size() < 4000) details += L"[损坏] " + full + L"\n"; }
                    }
                    continue;
                }
                if (const mj::Value* art = d->find("artifact")) {
                    const mj::Value* path = art->find("path");
                    const mj::Value* s = art->find("sha1");
                    const mj::Value* z = art->find("size");
                    if (path && path->type == mj::Value::STRING) {
                        std::wstring p = U82W(path->str);
                        std::replace(p.begin(), p.end(), L'/', L'\\');
                        std::wstring full = std::wstring(FOLDER_LIBRARIES) + L"\\" + p;
                        std::wstring sha1;
                        long long size = -1;
                        if (s && s->type == mj::Value::STRING) sha1 = U82W(s->str);
                        if (z && z->type == mj::Value::NUMBER) size = (long long)z->n;
                        ++total;
                        if (!FileExists(full)) { ++missing; if (details.size() < 4000) details += L"[缺失] " + full + L"\n"; }
                        else if (!Downloader_VerifyFile(full, sha1, size)) { ++bad; if (details.size() < 4000) details += L"[损坏] " + full + L"\n"; }
                    }
                }
                if (const mj::Value* cls = d->find("classifiers")) {
                    if (cls->type == mj::Value::OBJECT) {
                        std::wstring key = NativesKey(lib, *cls);
                        if (!key.empty()) {
                            const mj::Value* c = cls->find(W2U8(key).c_str());
                            if (c) {
                                const mj::Value* path = c->find("path");
                                const mj::Value* s = c->find("sha1");
                                const mj::Value* z = c->find("size");
                                if (path && path->type == mj::Value::STRING) {
                                    std::wstring p = U82W(path->str);
                                    std::replace(p.begin(), p.end(), L'/', L'\\');
                                    std::wstring full = std::wstring(FOLDER_LIBRARIES) + L"\\" + p;
                                    std::wstring sha1;
                                    long long size = -1;
                                    if (s && s->type == mj::Value::STRING) sha1 = U82W(s->str);
                                    if (z && z->type == mj::Value::NUMBER) size = (long long)z->n;
                                    ++total;
                                    if (!FileExists(full)) { ++missing; if (details.size() < 4000) details += L"[缺失] " + full + L"\n"; }
                                    else if (!Downloader_VerifyFile(full, sha1, size)) { ++bad; if (details.size() < 4000) details += L"[损坏] " + full + L"\n"; }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (const mj::Value* ai = root.find("assetIndex")) {
        const mj::Value* idxId = ai->find("id");
        const mj::Value* idxSha = ai->find("sha1");
        const mj::Value* idxSize = ai->find("size");
        if (idxId && idxId->type == mj::Value::STRING) {
            std::wstring assetsId = U82W(idxId->str);
            std::wstring idxPath = std::wstring(FOLDER_ASSETS) + L"\\indexes\\" + assetsId + L".json";
            std::wstring idxSha1 = (idxSha && idxSha->type == mj::Value::STRING) ? U82W(idxSha->str) : L"";
            long long idxSz = (idxSize && idxSize->type == mj::Value::NUMBER) ? (long long)idxSize->n : -1;
            ++total;
            bool idxOk = false;
            if (!FileExists(idxPath)) { ++missing; if (details.size() < 4000) details += L"[缺失] " + idxPath + L"\n"; }
            else if (!Downloader_VerifyFile(idxPath, idxSha1, idxSz)) { ++bad; if (details.size() < 4000) details += L"[损坏] " + idxPath + L"\n"; }
            else idxOk = true;

            if (idxOk) {
                mj::Value idx;
                if (mj::Parse(W2U8(ReadFileUtf8W(idxPath)), idx)) {
                    if (const mj::Value* objs = idx.find("objects")) {
                        if (objs->type == mj::Value::OBJECT) {
                            for (size_t i = 0; i < objs->obj.size(); ++i) {
                                const mj::Value& o = objs->obj[i].second;
                                const mj::Value* hash = o.find("hash");
                                if (!hash || hash->type != mj::Value::STRING || hash->str.size() < 2) continue;
                                std::string h = hash->str;
                                std::wstring hashW = U82W(h);
                                std::wstring pfx = U82W(h.substr(0, 2));
                                std::wstring path = std::wstring(FOLDER_ASSETS) + L"\\objects\\" + pfx + L"\\" + hashW;
                                const mj::Value* sz = o.find("size");
                                long long size = (sz && sz->type == mj::Value::NUMBER) ? (long long)sz->n : -1;
                                ++total;
                                if (!FileExists(path)) { ++missing; if (details.size() < 4000) details += L"[缺失] " + path + L"\n"; }
                                else if (!Downloader_VerifyFile(path, hashW, size)) { ++bad; if (details.size() < 4000) details += L"[损坏] " + path + L"\n"; }
                            }
                        }
                    }
                }
            }
        }
    }

    WCHAR head[256];
    FormatBuf(head, 256, L"共校验 %d 个文件，缺失 %d，损坏 %d\n", total, missing, bad);
    report = std::wstring(head) + details;
    if (details.size() >= 4000) report += L"...（更多详见启动器日志）\n";
    LauncherLog_Info(L"版本校验 %ls: %ls", id.c_str(), report.c_str());
    return missing == 0 && bad == 0;
}
