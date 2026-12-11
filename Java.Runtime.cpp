// Java.Runtime.cpp
// SimpleCraft Launcher 1.6.0.0 - Java 版本需求 / JDK 下载与解压
#include "Launcher.Common.h"
#include "Java.Internal.h"
#include "Check.Json.h"
#include <cstdio>
#include <algorithm>
#include <vector>
static void ParseVersionNumbers(const std::wstring& v, int& a, int& b, int& c) {
    a = b = c = 0;
    size_t p = 0;
    while (p < v.size() && iswdigit(v[p])) { a = a * 10 + (v[p] - L'0'); ++p; }
    if (p >= v.size() || v[p] != L'.') return;
    ++p;
    while (p < v.size() && iswdigit(v[p])) { b = b * 10 + (v[p] - L'0'); ++p; }
    if (p >= v.size() || v[p] != L'.') return;
    ++p;
    while (p < v.size() && iswdigit(v[p])) { c = c * 10 + (v[p] - L'0'); ++p; }
}

// 1.5.7.4：Java 需求优先以版本 JSON 的 javaVersion.majorVersion 为准。
// 26.x 起官方改用「年.次」编号（26.4 / 26.4-pre-1），旧逻辑全靠 ID 猜，
// 26.x 会被猜成 Java 21，而 26.4 实际要 Java 25 —— 启动就是 UnsupportedClassVersionError。
static std::map<std::wstring, int> g_javaNeedCache;

static int ReadJsonJavaMajor(const std::wstring& mcVersion) {
    if (mcVersion.empty() || mcVersion.find(L"..") != std::wstring::npos ||
        mcVersion.find(L'\\') != std::wstring::npos || mcVersion.find(L'/') != std::wstring::npos)
        return 0;

    {
        JavaVerLock lk;
        std::map<std::wstring, int>::const_iterator it = g_javaNeedCache.find(mcVersion);
        if (it != g_javaNeedCache.end()) return it->second;
    }

    int need = 0;
    std::wstring id = mcVersion;
    for (int depth = 0; depth < 5 && need == 0 && !id.empty(); ++depth) {
        std::wstring path = std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json";
        if (!FileExists(path)) break;
        mj::Value root;
        if (!mj::Parse(W2U8(ReadFileUtf8W(path)), root)) break;
        if (const mj::Value* jv = root.find("javaVersion")) {
            if (const mj::Value* mv = jv->find("majorVersion")) {
                if (mv->type == mj::Value::NUMBER && mv->n >= 8 && mv->n < 100)
                    need = (int)mv->n;
            }
        }
        const mj::Value* in = root.find("inheritsFrom");
        if (!in || in->type != mj::Value::STRING) break;
        id = U82W(in->str);
    }

    if (need > 0) {
        // 只缓存查到的结果：负值会被缓存在“刚装好还没写盘”之类的时机上，
        // 导致后面一直走启发式判定
        JavaVerLock lk;
        g_javaNeedCache[mcVersion] = need;
    }
    return need;
}

int Java_RequiredMajor(const std::wstring& mcVersion) {
    int fromJson = ReadJsonJavaMajor(mcVersion);
    if (fromJson > 0) return fromJson;

    std::wstring v = ExtractMcVersion(mcVersion);
    if (!v.empty()) {
        int a = 0, b = 0, c = 0;
        ParseVersionNumbers(v, a, b, c);
        if (a == 1) {
            if (b <= 16) return 8;
            if (b <= 19) return 17;
            if (b == 20) return c >= 5 ? 21 : 17;
            return 21;
        }
        if (a >= 26) return 25;
        if (a >= 20) return 21;
        if (a >= 12) return 17;
    }

    {
        const wchar_t* p = mcVersion.c_str();
        while (*p && !iswdigit(*p)) ++p;
        if (iswdigit(*p)) {
            int a = 0, b = 0, c = 0;
            while (iswdigit(*p)) { a = a * 10 + (*p - L'0'); ++p; }
            bool hasB = false;
            if (*p == L'.') {
                ++p; hasB = true;
                while (iswdigit(*p)) { b = b * 10 + (*p - L'0'); ++p; }
                if (*p == L'.') {
                    ++p;
                    while (iswdigit(*p)) { c = c * 10 + (*p - L'0'); ++p; }
                }
            }
            if (hasB) {
                if (a == 1) {
                    if (b <= 16) return 8;
                    if (b <= 19) return 17;
                    if (b == 20) return c >= 5 ? 21 : 17;
                    return 21;
                }
                if (a >= 26) return 25;
                if (a >= 20) return 21;
                if (a >= 12) return 17;
            }
        }
    }

    if (mcVersion.size() >= 3 && iswdigit(mcVersion[0]) && iswdigit(mcVersion[1]) &&
        (mcVersion[2] == L'w' || mcVersion[2] == L'W')) {
        int year = (mcVersion[0] - L'0') * 10 + (mcVersion[1] - L'0');
        if (year >= 24) return 21;
        if (year >= 21) return 17;
        return 8;
    }

    if (mcVersion.size() >= 2) {
        WCHAR c0 = (WCHAR)towlower(mcVersion[0]);
        if ((c0 == L'c' || c0 == L'a' || c0 == L'b') && iswdigit(mcVersion[1])) {
            return 8;
        }
    }

    return 17;
}

// 1.5.6: 委托通用 ZIP 解压（Win7+ 兼容）
static bool ExtractZip(const std::wstring& zip, const std::wstring& dest) {
    return Zip_ExtractTo(zip, dest, true);
}

static std::wstring FindJavaExeIn(const std::wstring& dir, int depth) {
    if (depth < 0 || !DirExists(dir)) return std::wstring();
    std::wstring direct = dir + L"\\bin\\java.exe";
    if (FileExists(direct)) return direct;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return std::wstring();
    std::wstring result;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        result = FindJavaExeIn(dir + L"\\" + fd.cFileName, depth - 1);
        if (!result.empty()) break;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return result;
}

static void DeleteDirRecursive(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring p = dir + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) DeleteDirRecursive(p);
            else { SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(p.c_str()); }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}

static std::wstring DownloadJdk(int major) {
    std::wstring name = Format(L"jdk%d", major);
    std::wstring jdkDir = std::wstring(FOLDER_LIB) + L"\\" + name;
    std::wstring existJava = jdkDir + L"\\bin\\java.exe";
    if (FileExists(existJava) && Java_IsMajor(existJava, major)) return existJava;

    // 1.6.1.0：Adoptium 官方已不支持 Win7/8；旧系统不要白下载一个跑不起来的 JDK，
    // 直接提示用户安装 BellSoft Liberica（明确支持 Win7 SP1+）。
    if (!System_IsWin10OrGreater()) {
        std::wstring msg = Format(
            L"当前 Windows 版本不支持自动下载 Adoptium JDK。请手动安装 BellSoft Liberica JDK %d（支持 Win7 SP1+），"
            L"安装后回到“设置 -> 游戏 -> Java”点“重新扫描”。", major);
        LauncherLog_Error(L"%ls", msg.c_str());
        Progress_SetTask(msg.c_str());
        return std::wstring();
    }

    std::wstring zip = std::wstring(FOLDER_CACHE) + L"\\" + name + L".zip";
    std::wstring tmpExtract = std::wstring(FOLDER_LIB) + L"\\_jdk_tmp_" + name;
    EnsureFolder(FOLDER_LIB);
    EnsureFolder(FOLDER_CACHE);

    Progress_SetTask(Format(L"下载 Java %d Runtime...", major).c_str());
    Progress_SetPercent(0);

    std::wstring url = Format(
        L"https://api.adoptium.net/v3/binary/latest/%d/ga/windows/x64/jdk/hotspot/normal/eclipse", major);
    if (!Downloader_HttpGetToFileWithProgress(url, zip, 0, 85)) {
        LauncherLog_Error(L"Java %d 下载失败: %ls", major, Downloader_LastError().c_str());
        return std::wstring();
    }

    Progress_SetTask(L"解压 Java Runtime...");
    Progress_SetPercent(90);
    DeleteDirRecursive(tmpExtract);
    if (!ExtractZip(zip, tmpExtract)) {
        LauncherLog_Error(L"Java 解压失败，删除损坏的安装包");
        DeleteDirRecursive(tmpExtract);
        DeleteFileW(zip.c_str());
        return std::wstring();
    }

    std::wstring found = FindJavaExeIn(tmpExtract, 3);
    if (found.empty()) {
        LauncherLog_Error(L"解压后未找到 java.exe");
        DeleteDirRecursive(tmpExtract);
        return std::wstring();
    }
    size_t pos = found.find(L"\\bin\\java.exe");
    std::wstring jdkRoot = found.substr(0, pos);

    if (DirExists(jdkDir)) DeleteDirRecursive(jdkDir);
    if (!MoveFileExW(jdkRoot.c_str(), jdkDir.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        LauncherLog_Error(L"移动 Java 目录失败: %u", GetLastError());
        DeleteDirRecursive(tmpExtract);
        return std::wstring();
    }
    DeleteDirRecursive(tmpExtract);
    DeleteFileW(zip.c_str());
    {
        // 之前扫描时可能把“这个路径还没有 java”缓存成 0，
        // 不清掉就会在安装成功后仍然判定校验失败、把刚装好的 JDK 当成失败
        JavaVerLock lk;
        g_javaVerCache.erase(JavaKey(existJava));
    }
    Progress_SetPercent(100);

    if (!FileExists(existJava) || !Java_IsMajor(existJava, major)) {
        LauncherLog_Error(L"Java %d 安装校验失败", major);
        return std::wstring();
    }
    LauncherLog_Info(L"Java %d 已安装: %ls", major, existJava.c_str());
    return existJava;
}

static bool JavaMatches(int actual, int need) {
    if (actual <= 0) return false;
    if (need <= 8) return actual == 8;
    // 1.5.7.4：高版本 Java 可以跑低版本字节码（Java 25 跑 1.21 没问题），
    // 不再强行要求精确匹配，避免为了老版本再下一整套 JDK
    if (need >= 17) return actual >= need;
    return actual == need;
}

static std::wstring FindJavaFor(int need) {
    std::wstring configured;
    if (need == 8)       configured = g_Settings.java8Path;
    else if (need == 17) configured = g_Settings.java17Path;
    else                 configured = g_Settings.java21Path;

    if (!configured.empty() && JavaMatches(CheckJavaVersion(configured), need)) return configured;

    if (!g_Settings.javaPath.empty() && JavaMatches(CheckJavaVersion(g_Settings.javaPath), need))
        return g_Settings.javaPath;

    std::wstring builtin = std::wstring(FOLDER_LIB) + L"\\jdk" + Format(L"%d", need) + L"\\bin\\java.exe";
    if (FileExists(builtin) && JavaMatches(CheckJavaVersion(builtin), need)) return builtin;

    Progress_SetTask(Format(L"扫描系统中的 Java %d...", need).c_str());
    Progress_SetPercent(10);
    std::vector<std::wstring> cands = Java_FindAll();
    for (size_t i = 0; i < cands.size(); ++i) {
        if (Progress_IsCancelled()) return std::wstring();
        Progress_SetTask(Format(L"检测 Java: %ls", cands[i].c_str()).c_str());
        Progress_SetPercent(10 + (int)(80 * (i + 1) / (cands.size() ? cands.size() : 1)));
        if (JavaMatches(CheckJavaVersion(cands[i]), need)) {
            Progress_SetPercent(100);
            LauncherLog_Info(L"使用系统 Java %d: %ls", need, cands[i].c_str());
            return cands[i];
        }
    }
    return std::wstring();
}

std::wstring Java_GetOrDownload(const std::wstring& mcVersion) {
    int need = Java_RequiredMajor(mcVersion);
    if (need <= 0) need = 17;

    std::wstring java = FindJavaFor(need);
    if (!java.empty()) return java;

    java = DownloadJdk(need);
    if (!java.empty()) return java;

    if (need == 21) {
        LauncherLog_Warn(L"Java 21 获取失败，尝试使用 Java 17 启动版本 %ls", mcVersion.c_str());
        Progress_SetTask(L"Java 21 获取失败，尝试使用 Java 17...");
        java = FindJavaFor(17);
        if (!java.empty()) return java;
        java = DownloadJdk(17);
        if (!java.empty()) return java;
    }

    return std::wstring();
}
