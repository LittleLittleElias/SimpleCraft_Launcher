// Java.Find.cpp
// SimpleCraft Launcher 1.6.0.0 - Java 检测 / 扫描
#include "Launcher.Common.h"
#include "Java.Internal.h"
#include <cstdio>
#include <algorithm>
#include <vector>
CRITICAL_SECTION g_javaVerCs;
INIT_ONCE        g_javaVerCsOnce = INIT_ONCE_STATIC_INIT;
std::map<std::wstring, int> g_javaVerCache;

static BOOL CALLBACK InitJavaVerCsOnce(PINIT_ONCE, PVOID, PVOID*) {
    InitializeCriticalSection(&g_javaVerCs);
    return TRUE;
}
JavaVerLock::JavaVerLock() { InitOnceExecuteOnce(&g_javaVerCsOnce, InitJavaVerCsOnce, NULL, NULL); EnterCriticalSection(&g_javaVerCs); }
JavaVerLock::~JavaVerLock() { LeaveCriticalSection(&g_javaVerCs); }

static std::wstring QuoteArg(const std::wstring& s) {
    if (s.empty()) return L"\"\"";
    if (s.find_first_of(L" \t\"") == std::wstring::npos) return s;
    std::wstring out = L"\"";
    int backslashes = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        WCHAR c = s[i];
        if (c == L'\\') { ++backslashes; continue; }
        if (c == L'"') {
            out.append((size_t)backslashes * 2 + 1, L'\\');
            out += L'"';
        } else {
            out.append((size_t)backslashes, L'\\');
            out += c;
        }
        backslashes = 0;
    }
    out.append((size_t)backslashes * 2, L'\\');
    out += L'"';
    return out;
}

std::wstring JavaKey(const std::wstring& exe) {
    std::vector<WCHAR> full(32768, 0);
    DWORD n = GetFullPathNameW(exe.c_str(), (DWORD)full.size(), &full[0], NULL);
    std::wstring s = (n > 0 && n < full.size()) ? std::wstring(&full[0], n) : exe;
    return StrLower(s);
}

int CheckJavaVersion(const std::wstring& exe) {
    if (exe.empty() || !FileExists(exe)) return 0;
    std::wstring key = JavaKey(exe);
    {
        JavaVerLock lk;
        std::map<std::wstring, int>::const_iterator it = g_javaVerCache.find(key);
        if (it != g_javaVerCache.end()) return it->second;
    }

    std::wstring cmd = QuoteArg(exe) + L" -version";
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE hRead = NULL, hWrite = NULL;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) return 0;
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    std::wstring tmp = cmd;
    BOOL ok = CreateProcessW(NULL, &tmp[0], NULL, NULL, TRUE, CREATE_NO_WINDOW,
                             NULL, NULL, &si, &pi);
    CloseHandle(hWrite);
    if (!ok) { CloseHandle(hRead); return 0; }

    DWORD wait = WaitForSingleObject(pi.hProcess, 12000);
    if (wait == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 3000);
    }

    std::string out;
    char buf[1024];
    for (;;) {
        DWORD rd = 0;
        if (!ReadFile(hRead, buf, sizeof(buf), &rd, NULL) || rd == 0) break;
        out.append(buf, rd);
        if (out.size() > 65536) break;
    }
    CloseHandle(hRead);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    int major = 0;
    size_t p = out.find("version \"");
    if (p != std::string::npos) {
        p += 9;
        if (p + 2 <= out.size() && out[p] == '1' && out[p + 1] == '.') {
            major = atoi(out.c_str() + p + 2);
            if (major < 2) major = 8;
        } else {
            major = atoi(out.c_str() + p);
        }
    }
    {
        JavaVerLock lk;
        g_javaVerCache[key] = major;
    }
    return major;
}

BOOL Java_IsMajor(const std::wstring& exe, int major) {
    return CheckJavaVersion(exe) == major ? TRUE : FALSE;
}
BOOL Java_IsAtLeast(const std::wstring& exe, int minMajor) {
    int m = CheckJavaVersion(exe);
    return (m > 0 && m >= minMajor) ? TRUE : FALSE;
}

static void PushIfExists(std::vector<std::wstring>& out, const std::wstring& path) {
    if (FileExists(path)) out.push_back(path);
}

static void ScanDeep(const std::wstring& dir, std::vector<std::wstring>& out, int depth) {
    if (depth < 0 || !DirExists(dir)) return;
    PushIfExists(out, dir + L"\\bin\\java.exe");
    if (depth == 0) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        ScanDeep(dir + L"\\" + fd.cFileName, out, depth - 1);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

std::vector<std::wstring> Java_FindAll() {
    std::vector<std::wstring> cand;
    WCHAR buf[32768];

    if (GetEnvironmentVariableW(L"JAVA_HOME", buf, 32768) > 0) {
        std::wstring jh = buf;
        PushIfExists(cand, jh + L"\\bin\\java.exe");
        if (!jh.empty() && jh.back() == L'\\') jh.pop_back();
        PushIfExists(cand, jh + L"\\java.exe");
    }

    std::vector<std::wstring> roots;
    const WCHAR* baseDirs[] = { L"ProgramFiles", L"ProgramFiles(x86)", L"LOCALAPPDATA" };
    for (size_t i = 0; i < 3; ++i) {
        if (GetEnvironmentVariableW(baseDirs[i], buf, 32768) > 0) roots.push_back(buf);
    }
    const WCHAR* vendors[] = {
        L"Java", L"Eclipse Adoptium", L"Eclipse Foundation", L"Microsoft",
        L"Zulu", L"BellSoft", L"Amazon Corretto", L"Semeru", L"GraalVM",
        L"Temurin", L"OpenJDK", L"Programs\\Eclipse Adoptium"
    };
    for (size_t i = 0; i < roots.size(); ++i) {
        for (size_t j = 0; j < sizeof(vendors) / sizeof(vendors[0]); ++j) {
            ScanDeep(roots[i] + L"\\" + vendors[j], cand, 3);
        }
    }

    if (GetEnvironmentVariableW(L"APPDATA", buf, 32768) > 0)
        ScanDeep(std::wstring(buf) + L"\\.minecraft\\runtime", cand, 4);
    if (GetEnvironmentVariableW(L"USERPROFILE", buf, 32768) > 0)
        ScanDeep(std::wstring(buf) + L"\\.jdks", cand, 2);

    ScanDeep(std::wstring(FOLDER_LIB) + L"\\jdk8",  cand, 2);
    ScanDeep(std::wstring(FOLDER_LIB) + L"\\jdk17", cand, 2);
    ScanDeep(std::wstring(FOLDER_LIB) + L"\\jdk21", cand, 2);
    ScanDeep(std::wstring(FOLDER_LIB) + L"\\jdk25", cand, 2);

    if (GetEnvironmentVariableW(L"PATH", buf, 32768) > 0) {
        std::wstring path = buf;
        size_t start = 0;
        while (start <= path.size()) {
            size_t sep = path.find(L';', start);
            std::wstring part = path.substr(start, sep == std::wstring::npos ? std::wstring::npos : sep - start);
            if (!part.empty()) PushIfExists(cand, PathJoin(part, L"java.exe"));
            if (sep == std::wstring::npos) break;
            start = sep + 1;
        }
    }

    std::vector<std::wstring> uniq, keys;
    for (size_t i = 0; i < cand.size(); ++i) {
        std::wstring k = JavaKey(cand[i]);
        if (std::find(keys.begin(), keys.end(), k) != keys.end()) continue;
        keys.push_back(k);
        uniq.push_back(cand[i]);
    }
    return uniq;
}

// ===========================================================================
// 1.6.0.1：Java 位数判断 + 后台扫描列表
// ===========================================================================
bool Java_Is32Bit(const std::wstring& exe) {
    FILE* fp = _wfopen(exe.c_str(), L"rb");
    if (!fp) return false;
    unsigned char dos[64] = { 0 };
    bool ok = false;
    if (fread(dos, 1, sizeof(dos), fp) == sizeof(dos) && dos[0] == 'M' && dos[1] == 'Z') {
        long peOff = (long)dos[0x3C] | ((long)dos[0x3D] << 8) | ((long)dos[0x3E] << 16) | ((long)dos[0x3F] << 24);
        if (peOff > 0 && fseek(fp, peOff, SEEK_SET) == 0) {
            unsigned char pe[6] = { 0 };
            if (fread(pe, 1, sizeof(pe), fp) == sizeof(pe) &&
                pe[0] == 'P' && pe[1] == 'E' && pe[2] == 0 && pe[3] == 0) {
                unsigned short machine = (unsigned short)(pe[4] | (pe[5] << 8));
                ok = (machine == 0x014C);   // IMAGE_FILE_MACHINE_I386
            }
        }
    }
    fclose(fp);
    return ok;
}

static CRITICAL_SECTION g_javaListCs;
static INIT_ONCE        g_javaListCsOnce = INIT_ONCE_STATIC_INIT;
static std::vector<JavaInfo> g_javaInfos;
static volatile LONG    g_javaScanning = 0;

static BOOL CALLBACK InitJavaListCsOnce(PINIT_ONCE, PVOID, PVOID*) {
    InitializeCriticalSection(&g_javaListCs);
    return TRUE;
}

struct JavaScanCtx { HWND notify; };

static DWORD WINAPI JavaScanThread(LPVOID p) {
    JavaScanCtx* ctx = (JavaScanCtx*)p;
    HWND notify = ctx ? ctx->notify : NULL;
    delete ctx;

    LauncherLog_InfoM(L"ModJava", L"开始扫描本机 Java");
    std::vector<std::wstring> all = Java_FindAll();
    std::vector<JavaInfo> list;
    for (size_t i = 0; i < all.size(); ++i) {
        JavaInfo ji;
        ji.path = all[i];
        ji.major = CheckJavaVersion(all[i]);
        list.push_back(ji);
    }
    std::sort(list.begin(), list.end(), [](const JavaInfo& a, const JavaInfo& b) {
        if (a.major != b.major) return a.major > b.major;
        return _wcsicmp(a.path.c_str(), b.path.c_str()) < 0;
    });

    InitOnceExecuteOnce(&g_javaListCsOnce, InitJavaListCsOnce, NULL, NULL);
    EnterCriticalSection(&g_javaListCs);
    g_javaInfos.swap(list);
    LeaveCriticalSection(&g_javaListCs);

    LauncherLog_InfoM(L"ModJava", L"Java 扫描完成：找到 %d 个", (int)list.size());
    for (size_t i = 0; i < list.size() && i < 12; ++i)
        LauncherLog_InfoM(L"ModJava", L"Java %d：版本 %d，位数 %ls，路径 %ls",
                          (int)i + 1, list[i].major, Java_Is32Bit(list[i].path) ? L"32 位" : L"64 位",
                          list[i].path.c_str());
    InterlockedExchange(&g_javaScanning, 0);
    if (notify && IsWindow(notify)) PostMessageW(notify, WM_APP_JAVA_SCAN_DONE, 0, 0);
    return 0;
}

void Java_ScanAsync(HWND notify) {
    if (InterlockedCompareExchange(&g_javaScanning, 1, 0) != 0) return;
    JavaScanCtx* ctx = new JavaScanCtx();
    ctx->notify = notify;
    HANDLE h = CreateThread(NULL, 0, JavaScanThread, ctx, 0, NULL);
    if (h) CloseHandle(h);
    else { delete ctx; InterlockedExchange(&g_javaScanning, 0); }
}

void Java_GetCachedInfos(std::vector<JavaInfo>& out) {
    InitOnceExecuteOnce(&g_javaListCsOnce, InitJavaListCsOnce, NULL, NULL);
    EnterCriticalSection(&g_javaListCs);
    out = g_javaInfos;
    LeaveCriticalSection(&g_javaListCs);
}

bool Java_IsScanning() {
    return InterlockedCompareExchange(&g_javaScanning, 0, 0) != 0;
}
