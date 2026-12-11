// Download.Loader.cpp
// SimpleCraft Launcher 1.6.0.0 - Forge / Fabric / NeoForge / OptiFine 安装
#include "Launcher.Common.h"
#include "Download.Internal.h"
#include <cstdio>
#include <algorithm>
// ---------------------------------------------------------------------------
// Forge / Fabric / NeoForge / OptiFine
// ---------------------------------------------------------------------------
static std::vector<ForgeEntry>  g_ForgeList;
static std::vector<FabricEntry> g_FabricList;
static std::vector<NeoForgeEntry> g_NeoForgeList;
static std::vector<OptiFineEntry> g_OptiFineList;

static void DeleteDirRecursive(const std::wstring& dir);

// 1.6.4.0：安装器下载完后先解包看一眼，进度页的“分析支持库文件”不是空转。
static void AnalyzeLoaderInstaller(const std::wstring& jar, const std::wstring& tag) {
    std::wstring tmp = std::wstring(FOLDER_CACHE) + L"\\_analyze_" + tag;
    DeleteDirRecursive(tmp);
    EnsureFolder(tmp);
    if (!Zip_ExtractTo(jar, tmp, true)) {
        LauncherLog_WarnM(L"ModLoader", L"安装器分析解包失败：%ls", FileNameOf(jar).c_str());
    } else {
        bool hasProfile = FileExists(tmp + L"\\install_profile.json") || FileExists(tmp + L"\\version.json");
        LauncherLog_InfoM(L"ModLoader", L"安装器分析完成：%ls（%ls）",
                          FileNameOf(jar).c_str(), hasProfile ? L"找到安装描述" : L"未找到安装描述");
    }
    DeleteDirRecursive(tmp);
}

void Downloader_GetForgeListCopy(std::vector<ForgeEntry>& out) { DlLock lk; out = g_ForgeList; }
void Downloader_GetFabricListCopy(std::vector<FabricEntry>& out) { DlLock lk; out = g_FabricList; }
void Downloader_GetNeoForgeListCopy(std::vector<NeoForgeEntry>& out) { DlLock lk; out = g_NeoForgeList; }
void Downloader_GetOptiFineListCopy(std::vector<OptiFineEntry>& out) { DlLock lk; out = g_OptiFineList; }

static bool ForgeMcVersionNeedsSrg(const std::wstring& mcver) {
    size_t p = mcver.find(L"1.");
    if (p == std::wstring::npos) return false;
    p += 2;
    int minor = 0;
    while (p < mcver.size() && iswdigit(mcver[p])) { minor = minor * 10 + (mcver[p] - L'0'); ++p; }
    return minor >= 17;
}

static std::wstring ForgeFmlArg(const std::wstring& jsonFile, const WCHAR* name) {
    mj::Value root;
    if (!mj::Parse(W2U8(ReadFileUtf8W(jsonFile)), root)) return L"";
    const mj::Value* args = root.find("arguments");
    if (!args || args->type != mj::Value::OBJECT) return L"";
    const mj::Value* game = args->find("game");
    if (!game || game->type != mj::Value::ARRAY) return L"";
    for (size_t i = 0; i + 1 < game->arr.size(); ++i) {
        const mj::Value& k = game->arr[i];
        const mj::Value& v = game->arr[i + 1];
        if (k.type == mj::Value::STRING && v.type == mj::Value::STRING && U82W(k.str) == name)
            return U82W(v.str);
    }
    return L"";
}

bool Downloader_IsForgeInstalled(const std::wstring& mcver, const std::wstring& forgever) {
    if (forgever.empty()) return false;
    std::wstring id = mcver + L"-forge-" + forgever;
    std::wstring js = std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json";
    if (!FileExists(js)) return false;
    // 1.6.3.0：Forge 安装器先写 version.json，再放 universal；只看 JSON 会把
    // 半截安装当成成功，启动时才会在 Forge 引导阶段静默退出。
    std::wstring verName = mcver + L"-" + forgever;
    std::wstring forgeDir = std::wstring(FOLDER_LIBRARIES) + L"\\net\\minecraftforge\\forge\\" + verName;
    std::wstring univ = forgeDir + L"\\forge-" + verName + L"-universal.jar";
    if (!FileExists(univ) || FileSizeOf(univ) < 128 * 1024) return false;

    // 1.6.3.0：1.17+ 还要有安装器生成的 client-srg / client-extra / patched client。
    // 缺任何一个，Forge 都可能在加载界面直接结束进程（没有崩溃报告）。
    if (ForgeMcVersionNeedsSrg(mcver)) {
        std::wstring mcp = ForgeFmlArg(js, L"--fml.mcpVersion");
        if (mcp.empty()) return false;
        std::wstring clientDir = std::wstring(FOLDER_LIBRARIES) + L"\\net\\minecraft\\client\\" +
                                 mcver + L"-" + mcp;
        std::wstring srg = clientDir + L"\\client-" + mcver + L"-" + mcp + L"-srg.jar";
        std::wstring extra = clientDir + L"\\client-" + mcver + L"-" + mcp + L"-extra.jar";
        std::wstring patched = forgeDir + L"\\forge-" + verName + L"-client.jar";
        if (!FileExists(srg) || FileSizeOf(srg) < 1024 * 1024) return false;
        if (!FileExists(extra) || FileSizeOf(extra) < 1024 * 1024) return false;
        if (!FileExists(patched) || FileSizeOf(patched) < 1024 * 1024) return false;
    }
    return true;
}

bool Downloader_IsFabricInstalled(const std::wstring& mcver, const std::wstring& loaderver) {
    if (loaderver.empty()) return false;
    std::wstring id = L"fabric-loader-" + loaderver + L"-" + mcver;
    std::wstring js = std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json";
    return FileExists(js);
}

bool Downloader_IsNeoForgeInstalled(const std::wstring& neover) {
    if (neover.empty()) return false;
    std::wstring id = L"neoforge-" + neover;
    std::wstring js = std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json";
    return FileExists(js);
}

bool Downloader_IsOptiFineInstalled(const std::wstring& mcver, const std::wstring& ofver) {
    if (ofver.empty()) return false;
    std::wstring id = mcver + L"-OptiFine_" + ofver;
    std::wstring js = std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json";
    return FileExists(js);
}

bool Downloader_HasForgeInstalled(const std::wstring& mcver) {
    std::wstring pat = std::wstring(FOLDER_VERSIONS) + L"\\" + mcver + L"-forge-*";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        std::wstring id = fd.cFileName;
        if (FileExists(std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json")) { found = true; break; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

bool Downloader_HasFabricInstalled(const std::wstring& mcver) {
    std::wstring pat = std::wstring(FOLDER_VERSIONS) + L"\\fabric-loader-*-" + mcver;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        std::wstring id = fd.cFileName;
        if (FileExists(std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json")) { found = true; break; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

bool Downloader_HasNeoForgeInstalled(const std::wstring& mcver) {
    std::wstring prefix;
    std::wstring v = ExtractMcVersion(mcver);
    if (!v.empty()) {
        int minor = 0, patch = 0;
        size_t p = v.find(L"1.");
        if (p != std::wstring::npos) {
            p += 2;
            while (p < v.size() && iswdigit(v[p])) { minor = minor * 10 + (v[p] - L'0'); ++p; }
            if (p < v.size() && v[p] == L'.') {
                ++p;
                while (p < v.size() && iswdigit(v[p])) { patch = patch * 10 + (v[p] - L'0'); ++p; }
            }
        }
        if (minor == 20 && patch == 1) prefix = L"47.";
        else if (minor == 20 && patch >= 2) prefix = L"20." + std::to_wstring(patch) + L".";
        else if (minor >= 21) prefix = std::to_wstring(minor) + L"." + std::to_wstring(patch) + L".";
    }
    if (prefix.empty()) return false;
    std::wstring pat = std::wstring(FOLDER_VERSIONS) + L"\\neoforge-" + prefix + L"*";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        std::wstring id = fd.cFileName;
        if (FileExists(std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json")) { found = true; break; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

bool Downloader_HasOptiFineInstalled(const std::wstring& mcver) {
    std::wstring pat = std::wstring(FOLDER_VERSIONS) + L"\\" + mcver + L"-OptiFine_*";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        std::wstring id = fd.cFileName;
        if (FileExists(std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json")) { found = true; break; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

bool Downloader_GetForgeRecommendation(const std::wstring& mcver, std::wstring& ver, std::wstring& type) {
    std::vector<ForgeEntry> list;
    Downloader_GetForgeListCopy(list);
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].mcid == mcver && list[i].type == L"recommended") {
            ver = list[i].forgever; type = list[i].type; return true;
        }
    }
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].mcid == mcver) { ver = list[i].forgever; type = list[i].type; return true; }
    }
    return false;
}

bool Downloader_GetFabricRecommendation(const std::wstring& mcver, std::wstring& ver) {
    std::vector<FabricEntry> list;
    Downloader_GetFabricListCopy(list);
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].mcid == mcver && list[i].stable) { ver = list[i].loaderver; return true; }
    }
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].mcid == mcver) { ver = list[i].loaderver; return true; }
    }
    return false;
}

bool Downloader_GetNeoForgeRecommendation(const std::wstring& mcver, std::wstring& ver) {
    std::vector<NeoForgeEntry> list;
    Downloader_GetNeoForgeListCopy(list);
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].mcid == mcver) { ver = list[i].neover; return true; }
    return false;
}

bool Downloader_GetOptiFineRecommendation(const std::wstring& mcver, std::wstring& ver) {
    std::vector<OptiFineEntry> list;
    Downloader_GetOptiFineListCopy(list);
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].mcid == mcver && list[i].type == L"release") { ver = list[i].ofver; return true; }
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].mcid == mcver) { ver = list[i].ofver; return true; }
    return false;
}

static bool NatLess(const std::wstring& a, const std::wstring& b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (iswdigit(a[i]) && iswdigit(b[j])) {
            unsigned long long na = 0, nb = 0;
            while (i < a.size() && iswdigit(a[i])) { na = na * 10 + (a[i] - L'0'); ++i; }
            while (j < b.size() && iswdigit(b[j])) { nb = nb * 10 + (b[j] - L'0'); ++j; }
            if (na != nb) return na < nb;
        } else {
            WCHAR ca = (WCHAR)towlower(a[i]), cb = (WCHAR)towlower(b[j]);
            if (ca != cb) return ca < cb;
            ++i; ++j;
        }
    }
    return a.size() < b.size();
}

struct ForgeFetchParam { std::wstring mcver; HWND hNotify; };
static DWORD WINAPI ForgeFetchThread(LPVOID p) {
    DownloaderThreadScope scope;
    ForgeFetchParam* param = (ForgeFetchParam*)p;
    std::wstring mcver = param->mcver;
    HWND hNotify = param->hNotify;
    delete param;

    std::string body;
    if (!Downloader_HttpGet(L"https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json", body)) {
        if (hNotify) PostMessageW(hNotify, WM_APP_FETCH_DONE, FETCH_FORGE, 0);
        return 0;
    }
    std::vector<ForgeEntry> list;
    mj::Value root;
    if (mj::Parse(body, root)) {
        const mj::Value* promos = root.find("promos");
        if (promos && promos->type == mj::Value::OBJECT) {
            for (size_t i = 0; i < promos->obj.size(); ++i) {
                const std::string& k = promos->obj[i].first;
                const mj::Value& v = promos->obj[i].second;
                if (v.type != mj::Value::STRING) continue;
                size_t dash = k.rfind('-');
                if (dash == std::string::npos) continue;
                std::wstring mcid = U82W(k.substr(0, dash));
                std::wstring type = U82W(k.substr(dash + 1));
                if (!mcver.empty() && mcid != mcver) continue;
                ForgeEntry e;
                e.mcid = mcid;
                e.forgever = U82W(v.str);
                e.type = type;
                list.push_back(e);
            }
        }
    }
    std::sort(list.begin(), list.end(), [](const ForgeEntry& a, const ForgeEntry& b) {
        if (a.mcid != b.mcid) return NatLess(b.mcid, a.mcid);
        if (a.type != b.type) return a.type == L"recommended";
        return a.forgever > b.forgever;
    });
    {
        DlLock lk;
        g_ForgeList = list;
    }
    if (hNotify) PostMessageW(hNotify, WM_APP_FETCH_DONE, FETCH_FORGE, 0);
    return 0;
}

void Downloader_FetchForgeListAsync(const std::wstring& mcver) {
    ForgeFetchParam* p = new ForgeFetchParam{ mcver, g_App.hMain };
    HANDLE h = CreateThread(NULL, 0, ForgeFetchThread, p, 0, NULL);
    if (h) CloseHandle(h); else delete p;
}

struct FabricFetchParam { std::wstring mcver; HWND hNotify; };
static DWORD WINAPI FabricFetchThread(LPVOID p) {
    DownloaderThreadScope scope;
    FabricFetchParam* param = (FabricFetchParam*)p;
    std::wstring mcver = param->mcver;
    HWND hNotify = param->hNotify;
    delete param;

    std::vector<FabricEntry> list;
    if (!mcver.empty()) {
        std::string body;
        std::wstring url;
        if (g_Settings.downloadSource == DSM_BMCLAPI) {
            url = L"https://bmclapi2.bangbang93.com/fabric-meta/v2/versions/loader/" + mcver;
        } else {
            url = L"https://meta.fabricmc.net/v2/versions/loader/" + mcver;
        }
        if (Downloader_HttpGet(url, body)) {
            mj::Value root;
            if (mj::Parse(body, root) && root.type == mj::Value::ARRAY) {
                for (size_t i = 0; i < root.arr.size(); ++i) {
                    const mj::Value* loader = root.arr[i].find("loader");
                    if (!loader) continue;
                    const mj::Value* ver = loader->find("version");
                    const mj::Value* stable = loader->find("stable");
                    if (!ver || ver->type != mj::Value::STRING) continue;
                    FabricEntry e;
                    e.mcid = mcver;
                    e.loaderver = U82W(ver->str);
                    e.stable = (stable && stable->type == mj::Value::BOOL && stable->b);
                    list.push_back(e);
                }
            }
        }
    }
    {
        DlLock lk;
        g_FabricList = list;
    }
    if (hNotify) PostMessageW(hNotify, WM_APP_FETCH_DONE, FETCH_FABRIC, 0);
    return 0;
}

void Downloader_FetchFabricListAsync(const std::wstring& mcver) {
    FabricFetchParam* p = new FabricFetchParam{ mcver, g_App.hMain };
    HANDLE h = CreateThread(NULL, 0, FabricFetchThread, p, 0, NULL);
    if (h) CloseHandle(h); else delete p;
}

struct NeoForgeFetchParam { std::wstring mcver; HWND hNotify; };
static DWORD WINAPI NeoForgeFetchThread(LPVOID p) {
    DownloaderThreadScope scope;
    NeoForgeFetchParam* param = (NeoForgeFetchParam*)p;
    std::wstring mcver = param->mcver;
    HWND hNotify = param->hNotify;
    delete param;

    std::string body;
    std::vector<NeoForgeEntry> list;
    std::vector<std::wstring> allVers;
    // 1.6.4.0：NeoForge 版本列表优先走 BMCLAPI 的 maven-metadata.xml。
    // 官方 API 在国内经常超时，而 BMCLAPI 的 /api/... 映射并不存在，不能直接套用。
    if (Downloader_HttpGet(L"https://bmclapi2.bangbang93.com/maven/net/neoforged/neoforge/maven-metadata.xml", body)) {
        const std::string openTag = "<version>", closeTag = "</version>";
        size_t p = 0;
        while ((p = body.find(openTag, p)) != std::string::npos) {
            p += openTag.size();
            size_t e = body.find(closeTag, p);
            if (e == std::string::npos) break;
            allVers.push_back(U82W(body.substr(p, e - p)));
            p = e + closeTag.size();
        }
    }
    if (allVers.empty() &&
        Downloader_HttpGet(L"https://maven.neoforged.net/api/maven/versions/releases/net/neoforged/neoforge", body)) {
        mj::Value root;
        if (mj::Parse(body, root)) {
            const mj::Value* vers = root.find("versions");
            if (vers && vers->type == mj::Value::ARRAY) {
                for (size_t i = 0; i < vers->arr.size(); ++i)
                    if (vers->arr[i].type == mj::Value::STRING)
                        allVers.push_back(U82W(vers->arr[i].str));
            }
        }
    }
    if (!allVers.empty()) {
        std::wstring prefix;
        bool supported = true;
        std::wstring v = ExtractMcVersion(mcver);
        if (!v.empty()) {
            int minor = 0, patch = 0;
            size_t p = v.find(L"1.");
            if (p != std::wstring::npos) {
                p += 2;
                while (p < v.size() && iswdigit(v[p])) { minor = minor * 10 + (v[p] - L'0'); ++p; }
                if (p < v.size() && v[p] == L'.') {
                    ++p;
                    while (p < v.size() && iswdigit(v[p])) { patch = patch * 10 + (v[p] - L'0'); ++p; }
                }
            }
            // NeoForge 从 Minecraft 1.20.1 才开始支持，旧版本不应把全部版本列出来。
            if (minor < 20 || (minor == 20 && patch < 1)) supported = false;
            if (minor == 20 && patch == 1) prefix = L"47.";
            else if (minor == 20 && patch >= 2) prefix = L"20." + std::to_wstring(patch) + L".";
            else if (minor >= 21) prefix = std::to_wstring(minor) + L"." + std::to_wstring(patch) + L".";
        }
        if (supported) {
            for (size_t i = 0; i < allVers.size(); ++i) {
                if (!prefix.empty() && allVers[i].compare(0, prefix.size(), prefix) != 0) continue;
                NeoForgeEntry e;
                e.mcid = mcver;
                e.neover = allVers[i];
                e.type = L"release";
                list.push_back(e);
            }
        }
    }
    std::sort(list.begin(), list.end(), [](const NeoForgeEntry& a, const NeoForgeEntry& b) {
        size_t pa = a.neover.rfind(L'.'), pb = b.neover.rfind(L'.');
        int na = (pa != std::wstring::npos) ? _wtoi(a.neover.c_str() + pa + 1) : 0;
        int nb = (pb != std::wstring::npos) ? _wtoi(b.neover.c_str() + pb + 1) : 0;
        return na > nb;
    });
    {
        DlLock lk;
        g_NeoForgeList = list;
    }
    if (hNotify) PostMessageW(hNotify, WM_APP_FETCH_DONE, FETCH_NEOFORGE, 0);
    return 0;
}

void Downloader_FetchNeoForgeListAsync(const std::wstring& mcver) {
    NeoForgeFetchParam* p = new NeoForgeFetchParam{ mcver, g_App.hMain };
    HANDLE h = CreateThread(NULL, 0, NeoForgeFetchThread, p, 0, NULL);
    if (h) CloseHandle(h); else delete p;
}

struct OptiFineFetchParam { std::wstring mcver; HWND hNotify; };
static DWORD WINAPI OptiFineFetchThread(LPVOID p) {
    DownloaderThreadScope scope;
    OptiFineFetchParam* param = (OptiFineFetchParam*)p;
    std::wstring mcver = param->mcver;
    HWND hNotify = param->hNotify;
    delete param;

    std::string body;
    std::vector<OptiFineEntry> list;
    std::wstring url = L"https://bmclapi2.bangbang93.com/optifine/" + mcver;
    if (Downloader_HttpGet(url, body)) {
        mj::Value root;
        if (mj::Parse(body, root) && root.type == mj::Value::ARRAY) {
            for (size_t i = 0; i < root.arr.size(); ++i) {
                const mj::Value& it = root.arr[i];
                OptiFineEntry e;
                const mj::Value* ed = it.find("edition");
                const mj::Value* ty = it.find("type");
                const mj::Value* fn = it.find("filename");
                const mj::Value* pt = it.find("patch");
                e.mcid = mcver;
                if (ed && ed->type == mj::Value::STRING) e.ofver = U82W(ed->str);
                if (ty && ty->type == mj::Value::STRING) e.type = U82W(ty->str);
                if (fn && fn->type == mj::Value::STRING) e.filename = U82W(fn->str);
                if (pt && pt->type == mj::Value::STRING) e.patch = U82W(pt->str);
                if (e.ofver.empty()) continue;
                list.push_back(e);
            }
        }
    }
    {
        DlLock lk;
        g_OptiFineList = list;
    }
    if (hNotify) PostMessageW(hNotify, WM_APP_FETCH_DONE, FETCH_OPTIFINE, 0);
    return 0;
}

void Downloader_FetchOptiFineListAsync(const std::wstring& mcver) {
    OptiFineFetchParam* p = new OptiFineFetchParam{ mcver, g_App.hMain };
    HANDLE h = CreateThread(NULL, 0, OptiFineFetchThread, p, 0, NULL);
    if (h) CloseHandle(h); else delete p;
}

static bool RunProcessToLog(const std::wstring& cmd, const std::wstring& workDir,
                            const std::wstring& logPath, DWORD timeoutMs, DWORD& exitCode) {
    EnsureFolder(FOLDER_LOG);
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE hLog = CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hLog == INVALID_HANDLE_VALUE) return false;

    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = hLog;
    si.hStdError = hLog;
    si.hStdInput = NULL;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    std::wstring tmp = cmd;
    BOOL ok = CreateProcessW(NULL, &tmp[0], NULL, NULL, TRUE, CREATE_NO_WINDOW,
                             NULL, workDir.empty() ? NULL : workDir.c_str(), &si, &pi);
    CloseHandle(hLog);
    if (!ok) return false;

    DWORD waited = 0;
    DWORD wait = WAIT_TIMEOUT;
    for (;;) {
        DWORD slice = (waited < timeoutMs) ? 500 : 0;
        if (slice == 0) break;
        wait = WaitForSingleObject(pi.hProcess, slice);
        if (wait == WAIT_OBJECT_0) break;
        waited += slice;
        if (Progress_IsCancelled()) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 3000);
            wait = WAIT_OBJECT_0;
            break;
        }
    }
    if (wait != WAIT_OBJECT_0) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 3000);
        LauncherLog_WarnM(L"ModLoader", L"安装进程超时，已终止: %ls", logPath.c_str());
    }
    exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return true;
}

bool Downloader_InstallForge(const std::wstring& mcver, const std::wstring& forgever) {
    std::wstring ver = forgever;
    if (ver.empty()) {
        std::wstring type;
        if (!Downloader_GetForgeRecommendation(mcver, ver, type)) {
            SetLastErrorMsg(L"未找到适用于 " + mcver + L" 的 Forge 版本");
            return false;
        }
    }
    if (!Downloader_IsVersionDownloaded(mcver)) {
        SetLastErrorMsg(L"请先下载原版 " + mcver + L" 再安装 Forge");
        return false;
    }

    EnsureLauncherProfiles(mcver);

    std::wstring fileName = L"forge-" + mcver + L"-" + ver + L"-installer.jar";
    std::wstring url;
    if (g_Settings.downloadSource == DSM_BMCLAPI) {
        url = L"https://bmclapi2.bangbang93.com/maven/net/minecraftforge/forge/" +
              mcver + L"-" + ver + L"/" + fileName;
    } else {
        url = L"https://maven.minecraftforge.net/net/minecraftforge/forge/" +
              mcver + L"-" + ver + L"/" + fileName;
    }
    std::wstring dest = std::wstring(FOLDER_CACHE) + L"\\" + fileName;

    LauncherLog_InfoM(L"ModLoader", L"开始安装 Forge %ls（Minecraft %ls）", ver.c_str(), mcver.c_str());
    Progress_SetStage(STAGE_LOADER_MAIN);
    Progress_SetTask(L"下载 Forge 主文件...");
    if (!DownloadWithRetry(url, dest, 0, 100, L"", -1)) {
        if (Downloader_LastError().empty()) SetLastErrorMsg(L"Forge 安装器下载失败");
        return false;
    }
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_LOADER_ANALYZE);
    Progress_SetTask(L"分析 Forge 支持库文件...");
    Progress_SetPercent(40);
    AnalyzeLoaderInstaller(dest, L"forge_" + mcver + L"_" + ver);
    Progress_SetPercent(100);

    std::wstring java = Java_GetOrDownload(mcver);
    if (java.empty()) { SetLastErrorMsg(L"未找到可用的 Java，无法运行 Forge 安装器"); return false; }

    Progress_SetStage(STAGE_LOADER_LIBS);
    Progress_SetTask(L"下载 Forge 支持库文件...");
    Progress_SetPercent(10);

    std::wstring mcDir = AbsPath(FOLDER_MINECRAFT);
    std::wstring logPath = std::wstring(FOLDER_LOG) + L"\\Forge-" + mcver + L"-" + ver + L".log";
    std::wstring cmd = QuoteArg(java) + L" -jar " + QuoteArg(dest) +
                       L" --installClient " + QuoteArg(mcDir);
    LauncherLog_InfoM(L"ModLoader", L"Forge 安装命令：%ls", cmd.c_str());

    DWORD code = 1;
    if (!RunProcessToLog(cmd, GetExeDir(), logPath, 15 * 60 * 1000, code)) {
        SetLastErrorMsg(L"无法启动 Forge 安装器，详见日志: " + logPath);
        return false;
    }
    if (Progress_IsCancelled()) return false;
    if (code != 0) {
        SetLastErrorMsg(Format(L"Forge 安装器返回错误代码 %u，详见日志: %ls", code, logPath.c_str()));
        return false;
    }

    Progress_SetStage(STAGE_LOADER_INSTALL);
    Progress_SetTask(L"安装 Forge...");
    Progress_SetPercent(80);
    if (!Downloader_IsForgeInstalled(mcver, ver)) {
        SetLastErrorMsg(L"Forge 安装器未生成版本文件，详见日志: " + logPath);
        return false;
    }
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_GAME_INSTALL);
    Progress_SetTask(L"安装游戏...");
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_GAME_LIBS);
    Progress_SetTask(L"下载游戏支持库文件...");
    std::wstring forgeId = mcver + L"-forge-" + ver;
    if (!Downloader_EnsureVersionFilesSync(forgeId, L"", STAGE_GAME_LIBS, false)) {
        LauncherLog_WarnM(L"ModLoader", L"Forge 版本支持库补全失败，安装器已生成的文件仍可启动：%ls", forgeId.c_str());
    }
    Progress_SetPercent(100);
    LauncherLog_InfoM(L"ModLoader", L"Forge %ls 安装完成（%ls）", ver.c_str(), mcver.c_str());
    return true;
}

bool Downloader_InstallFabric(const std::wstring& mcver, const std::wstring& loaderver) {
    std::wstring lv = loaderver;
    if (lv.empty()) {
        std::string body;
        std::wstring url;
        if (g_Settings.downloadSource == DSM_BMCLAPI) {
            url = L"https://bmclapi2.bangbang93.com/fabric-meta/v2/versions/loader/" + mcver;
        } else {
            url = L"https://meta.fabricmc.net/v2/versions/loader/" + mcver;
        }
        if (!Downloader_HttpGet(url, body)) return false;
        mj::Value root;
        if (!mj::Parse(body, root) || root.type != mj::Value::ARRAY || root.arr.empty()) {
            SetLastErrorMsg(L"Fabric 加载器列表解析失败");
            return false;
        }
        const mj::Value* loader = root.arr[0].find("loader");
        const mj::Value* ver = loader ? loader->find("version") : nullptr;
        if (!ver || ver->type != mj::Value::STRING) {
            SetLastErrorMsg(L"Fabric 加载器版本解析失败");
            return false;
        }
        lv = U82W(ver->str);
    }
    if (!Downloader_IsVersionDownloaded(mcver)) {
        SetLastErrorMsg(L"请先下载原版 " + mcver + L" 再安装 Fabric");
        return false;
    }

    LauncherLog_InfoM(L"ModLoader", L"开始安装 Fabric %ls（Minecraft %ls）", lv.c_str(), mcver.c_str());
    Progress_SetStage(STAGE_LOADER_MAIN);
    Progress_SetTask(L"下载 Fabric 主文件...");
    std::wstring profileUrl;
    if (g_Settings.downloadSource == DSM_BMCLAPI) {
        profileUrl = L"https://bmclapi2.bangbang93.com/fabric-meta/v2/versions/loader/" + mcver +
                     L"/" + lv + L"/profile/json";
    } else {
        profileUrl = L"https://meta.fabricmc.net/v2/versions/loader/" + mcver +
                     L"/" + lv + L"/profile/json";
    }
    std::string body;
    if (!Downloader_HttpGet(profileUrl, body) || body.empty()) {
        if (Downloader_LastError().empty()) SetLastErrorMsg(L"获取 Fabric 配置失败: " + profileUrl);
        return false;
    }
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_LOADER_ANALYZE);
    Progress_SetTask(L"分析 Fabric 支持库文件...");
    Progress_SetPercent(40);
    if (!IsValidJsonContent(body)) {
        SetLastErrorMsg(L"Fabric 配置不是有效 JSON");
        return false;
    }
    Progress_SetPercent(100);

    std::wstring id = L"fabric-loader-" + lv + L"-" + mcver;
    std::wstring dir = std::wstring(FOLDER_VERSIONS) + L"\\" + id;
    EnsureFolder(dir);
    std::wstring path = dir + L"\\" + id + L".json";
    if (!WriteTextFileAtomic(path, body)) {
        SetLastErrorMsg(L"写入 Fabric 版本文件失败: " + path);
        return false;
    }

    Progress_SetStage(STAGE_LOADER_LIBS);
    Progress_SetTask(L"下载 Fabric 支持库文件...");
    if (!Downloader_EnsureVersionFilesSync(id, L"", STAGE_LOADER_LIBS, false)) {
        SetLastErrorMsg(L"Fabric 支持库下载失败");
        return false;
    }
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_LOADER_INSTALL);
    Progress_SetTask(L"安装 Fabric...");
    Progress_SetPercent(100);
    Progress_SetStage(STAGE_GAME_INSTALL);
    Progress_SetTask(L"安装游戏...");
    Progress_SetPercent(100);
    Progress_SetStage(STAGE_GAME_LIBS);
    Progress_SetTask(L"下载游戏支持库文件...");
    Progress_SetPercent(100);
    LauncherLog_InfoM(L"ModLoader", L"Fabric %ls 安装完成（%ls）", lv.c_str(), mcver.c_str());
    return true;
}

bool Downloader_InstallNeoForge(const std::wstring& mcver, const std::wstring& neover) {
    std::wstring ver = neover;
    if (ver.empty()) {
        if (!Downloader_GetNeoForgeRecommendation(mcver, ver)) {
            SetLastErrorMsg(L"未找到适用于 " + mcver + L" 的 NeoForge 版本");
            return false;
        }
    }
    if (!Downloader_IsVersionDownloaded(mcver)) {
        SetLastErrorMsg(L"请先下载原版 " + mcver + L" 再安装 NeoForge");
        return false;
    }

    EnsureLauncherProfiles(mcver);

    std::wstring fileName = L"neoforge-" + ver + L"-installer.jar";
    std::wstring url;
    if (g_Settings.downloadSource == DSM_BMCLAPI) {
        url = L"https://bmclapi2.bangbang93.com/maven/net/neoforged/neoforge/" +
              ver + L"/" + fileName;
    } else {
        url = L"https://maven.neoforged.net/releases/net/neoforged/neoforge/" +
              ver + L"/" + fileName;
    }
    std::wstring dest = std::wstring(FOLDER_CACHE) + L"\\" + fileName;

    LauncherLog_InfoM(L"ModLoader", L"开始安装 NeoForge %ls（Minecraft %ls）", ver.c_str(), mcver.c_str());
    Progress_SetStage(STAGE_LOADER_MAIN);
    Progress_SetTask(L"下载 NeoForge 主文件...");
    if (!DownloadWithRetry(url, dest, 0, 100, L"", -1)) {
        if (Downloader_LastError().empty()) SetLastErrorMsg(L"NeoForge 安装器下载失败");
        return false;
    }
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_LOADER_ANALYZE);
    Progress_SetTask(L"分析 NeoForge 支持库文件...");
    Progress_SetPercent(40);
    AnalyzeLoaderInstaller(dest, L"neoforge_" + mcver + L"_" + ver);
    Progress_SetPercent(100);

    std::wstring java = Java_GetOrDownload(mcver);
    if (java.empty()) { SetLastErrorMsg(L"未找到可用的 Java，无法运行 NeoForge 安装器"); return false; }

    Progress_SetStage(STAGE_LOADER_LIBS);
    Progress_SetTask(L"下载 NeoForge 支持库文件...");
    Progress_SetPercent(10);

    std::wstring mcDir = AbsPath(FOLDER_MINECRAFT);
    std::wstring logPath = std::wstring(FOLDER_LOG) + L"\\NeoForge-" + ver + L".log";
    std::wstring cmd = QuoteArg(java) + L" -jar " + QuoteArg(dest) +
                       L" --installClient " + QuoteArg(mcDir);
    LauncherLog_InfoM(L"ModLoader", L"NeoForge 安装命令：%ls", cmd.c_str());

    DWORD code = 1;
    if (!RunProcessToLog(cmd, GetExeDir(), logPath, 15 * 60 * 1000, code)) {
        SetLastErrorMsg(L"无法启动 NeoForge 安装器，详见日志: " + logPath);
        return false;
    }
    if (Progress_IsCancelled()) return false;
    if (code != 0) {
        SetLastErrorMsg(Format(L"NeoForge 安装器返回错误代码 %u，详见日志: %ls", code, logPath.c_str()));
        return false;
    }

    Progress_SetStage(STAGE_LOADER_INSTALL);
    Progress_SetTask(L"安装 NeoForge...");
    Progress_SetPercent(80);
    if (!Downloader_IsNeoForgeInstalled(ver)) {
        SetLastErrorMsg(L"NeoForge 安装器未生成版本文件，详见日志: " + logPath);
        return false;
    }
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_GAME_INSTALL);
    Progress_SetTask(L"安装游戏...");
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_GAME_LIBS);
    Progress_SetTask(L"下载游戏支持库文件...");
    std::wstring neoId = L"neoforge-" + ver;
    if (!Downloader_EnsureVersionFilesSync(neoId, L"", STAGE_GAME_LIBS, false)) {
        LauncherLog_WarnM(L"ModLoader", L"NeoForge 版本支持库补全失败，安装器已生成的文件仍可启动：%ls", neoId.c_str());
    }
    Progress_SetPercent(100);
    LauncherLog_InfoM(L"ModLoader", L"NeoForge %ls 安装完成（%ls）", ver.c_str(), mcver.c_str());
    return true;
}

static void CopyDirContents(const std::wstring& src, const std::wstring& dst) {
    if (!DirExists(src)) return;
    EnsureFolder(dst);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((src + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring sp = src + L"\\" + fd.cFileName;
        std::wstring dp = dst + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) CopyDirContents(sp, dp);
        else {
            size_t pos = dp.find_last_of(L"\\/");
            if (pos != std::wstring::npos) EnsureFolder(dp.substr(0, pos));
            CopyFileW(sp.c_str(), dp.c_str(), FALSE);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static std::wstring FindVersionJson(const std::wstring& dir, int depth) {
    if (depth < 0 || !DirExists(dir)) return std::wstring();
    std::wstring direct = dir + L"\\version.json";
    if (FileExists(direct)) return direct;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return std::wstring();
    std::wstring result;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        result = FindVersionJson(dir + L"\\" + fd.cFileName, depth - 1);
        if (!result.empty()) break;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return result;
}

static void DeleteDirRecursive(const std::wstring& dir);   // 定义见本文件末尾

bool Downloader_InstallOptiFine(const std::wstring& mcver, const std::wstring& ofver) {
    if (ofver.empty()) { SetLastErrorMsg(L"OptiFine 版本为空"); return false; }

    EnsureLauncherProfiles(mcver);

    std::vector<OptiFineEntry> list;
    Downloader_GetOptiFineListCopy(list);
    std::wstring patch, type, fileName;
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].mcid == mcver && list[i].ofver == ofver) {
            patch = list[i].patch;
            type = list[i].type;
            fileName = list[i].filename;
            break;
        }
    }
    if (patch.empty() || type.empty()) {
        SetLastErrorMsg(L"未在列表中找到 OptiFine " + mcver + L" " + ofver);
        return false;
    }
    if (fileName.empty())
        fileName = L"OptiFine_" + mcver + L"_" + ofver + L".jar";

    if (!Downloader_IsVersionDownloaded(mcver)) {
        SetLastErrorMsg(L"请先下载原版 " + mcver + L" 再安装 OptiFine");
        return false;
    }

    std::wstring url = L"https://bmclapi2.bangbang93.com/optifine/" + mcver +
                       L"/" + type + L"/" + patch;
    std::wstring dest = std::wstring(FOLDER_CACHE) + L"\\" + fileName;
    LauncherLog_InfoM(L"ModLoader", L"开始安装 OptiFine %ls（Minecraft %ls）", ofver.c_str(), mcver.c_str());
    Progress_SetStage(STAGE_LOADER_MAIN);
    Progress_SetTask(L"下载 OptiFine 主文件...");
    if (!DownloadWithRetry(url, dest, 0, 100, L"", -1)) {
        if (Downloader_LastError().empty()) SetLastErrorMsg(L"OptiFine 下载失败");
        return false;
    }
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_LOADER_ANALYZE);
    Progress_SetTask(L"分析 OptiFine 支持库文件...");
    Progress_SetPercent(40);
    std::wstring tmpDir = std::wstring(FOLDER_CACHE) + L"\\_optifine_" + mcver + L"_" + ofver;
    DeleteDirRecursive(tmpDir);
    EnsureFolder(tmpDir);
    if (!Zip_ExtractTo(dest, tmpDir, true)) {
        // 1.6.2.6：解压失败时删掉坏包，下一次不会继续复用同一个错误页面。
        SetLastErrorMsg(L"OptiFine 安装包解压失败，已删除损坏的缓存");
        DeleteDirRecursive(tmpDir);
        SetFileAttributesW(dest.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(dest.c_str());
        return false;
    }

    std::wstring versionJson = FindVersionJson(tmpDir, 3);
    if (versionJson.empty()) {
        SetLastErrorMsg(L"OptiFine 安装包中没有 version.json（安装包可能不完整）");
        DeleteDirRecursive(tmpDir);
        SetFileAttributesW(dest.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(dest.c_str());
        return false;
    }

    mj::Value root;
    if (!mj::Parse(W2U8(ReadFileUtf8W(versionJson)), root)) {
        SetLastErrorMsg(L"OptiFine version.json 解析失败");
        return false;
    }
    std::wstring id = mcver + L"-OptiFine_" + ofver;
    const mj::Value* idv = root.find("id");
    if (idv && idv->type == mj::Value::STRING) id = U82W(idv->str);

    std::wstring libsSrc = tmpDir + L"\\libraries";
    Progress_SetStage(STAGE_LOADER_LIBS);
    Progress_SetTask(L"安装 OptiFine 支持库文件...");
    Progress_SetPercent(50);
    if (DirExists(libsSrc)) CopyDirContents(libsSrc, std::wstring(FOLDER_LIBRARIES));
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_LOADER_INSTALL);
    Progress_SetTask(L"安装 OptiFine...");
    std::wstring verDir = std::wstring(FOLDER_VERSIONS) + L"\\" + id;
    EnsureFolder(verDir);
    std::wstring targetJson = verDir + L"\\" + id + L".json";
    CopyFileW(versionJson.c_str(), targetJson.c_str(), FALSE);
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_GAME_INSTALL);
    Progress_SetTask(L"安装游戏...");
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_GAME_LIBS);
    Progress_SetTask(L"下载游戏支持库文件...");
    if (!Downloader_EnsureVersionFilesSync(id, L"", STAGE_GAME_LIBS, false))
        LauncherLog_WarnM(L"ModLoader", L"OptiFine 版本支持库补全失败，安装包自带文件仍可启动：%ls", id.c_str());
    Progress_SetPercent(100);
    LauncherLog_InfoM(L"ModLoader", L"OptiFine %ls 安装完成（%ls）", ofver.c_str(), mcver.c_str());

    // 清理临时目录（rd 是 cmd 内建命令，CreateProcessW 找不到 rd.exe，必然失败）
    DeleteDirRecursive(tmpDir);
    return true;
}

// ---------------------------------------------------------------------------
// Delete
// ---------------------------------------------------------------------------
static void DeleteDirRecursive(const std::wstring& dir) {
    std::wstring pat = dir + L"\\*";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring p = dir + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                DeleteDirRecursive(p);
            } else {
                SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(p.c_str());
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}

bool Downloader_DeleteVersion(const std::wstring& id) {
    if (id.empty() || id.find(L"..") != std::wstring::npos ||
        id.find(L'\\') != std::wstring::npos || id.find(L'/') != std::wstring::npos) return false;
    SetCurrentDirectoryW(GetExeDir().c_str());
    std::wstring verDir = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + id);

    // 1.6.2.6：版本隔离时存档/Mod/配置就在版本目录里，旧版直接递归删除会全丢。
    // 删除前把玩家数据移动到 Minecraft\backup\<版本>_<时间>\，再删版本文件。
    const wchar_t* keep[] = {
        L"saves", L"mods", L"resourcepacks", L"shaderpacks", L"screenshots",
        L"config", L"defaultconfigs", L"kubejs", L"scripts", L"logs",
        L"options.txt", L"optionsof.txt", L"servers.dat"
    };
    bool hasUserData = false;
    for (size_t i = 0; i < sizeof(keep) / sizeof(keep[0]); ++i) {
        std::wstring src = verDir + L"\\" + keep[i];
        if (FileExists(src) || DirExists(src)) { hasUserData = true; break; }
    }
    if (hasUserData) {
        SYSTEMTIME st; GetLocalTime(&st);
        wchar_t stamp[32];
        swprintf(stamp, 32, L"%04d%02d%02d_%02d%02d%02d",
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        std::wstring backup = AbsPath(std::wstring(FOLDER_MINECRAFT) + L"\\backup\\" + id + L"_" + stamp);
        EnsureFolder(backup);
        for (size_t i = 0; i < sizeof(keep) / sizeof(keep[0]); ++i) {
            std::wstring src = verDir + L"\\" + keep[i];
            if (!FileExists(src) && !DirExists(src)) continue;
            std::wstring dst = backup + L"\\" + keep[i];
            if (!MoveFileExW(src.c_str(), dst.c_str(), 0)) {
                LauncherLog_Error(L"备份玩家数据失败，已取消删除版本 %ls: %ls", id.c_str(), src.c_str());
                return false;
            }
        }
        LauncherLog_Info(L"玩家数据已备份到 %ls", backup.c_str());
    }

    DeleteDirRecursive(verDir);
    if (DirExists(verDir)) {
        SetLastErrorMsg(L"版本目录仍被占用，未能完全删除: " + id);
        LauncherLog_Error(L"版本目录仍存在，删除未完成: %ls", verDir.c_str());
        return false;
    }
    LauncherLog_Info(L"已删除版本 %ls", id.c_str());
    return true;
}

bool Downloader_Init() { return true; }
