// Mod.Search.cpp
// SimpleCraft Launcher 1.6.2.1 - 社区内容搜索（Modrinth 全量 + CurseForge 分流）
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "Mod.Internal.h"
#include "UI.Internal.h"
#include <cstdio>
#include <algorithm>
#include <vector>

#define SEARCH_PAGE_SIZE      100
#define SEARCH_MAX_RESULTS    100000  // 安全上限（Modrinth 现有 mod 约 8 万条，等于全量）
#define SEARCH_FETCH_THREADS  6
#define SEARCH_CACHE_FRESH    600     // 10 分钟内重复进入同一分类直接用缓存

volatile LONG g_SearchBusy = 0;
std::wstring   g_SearchBusyKey;

struct SearchBusyScope {
    explicit SearchBusyScope(const std::wstring& key) {
        { ModLock lk; g_SearchBusyKey = key; }
        InterlockedIncrement(&g_SearchBusy);
    }
    ~SearchBusyScope() { InterlockedDecrement(&g_SearchBusy); }
};

struct SearchParam { std::wstring query, mcver, loader; int kind; HWND hNotify; LONG session; std::wstring cachePath; bool force; };

static std::wstring BuildSearchPath(const std::wstring& query, const std::wstring& mcver,
                                    const std::wstring& loader, int kind, int offset) {
    std::wstring path = L"/v2/search?limit=" + std::to_wstring(SEARCH_PAGE_SIZE) +
                        L"&offset=" + std::to_wstring(offset) + L"&index=relevance";
    if (!query.empty()) path += L"&query=" + UrlEncode(query);

    // facets 必须是「一层外层数组 + 每项一个内层数组」，旧写法会 HTTP 400
    std::wstring facets = L"[[\"project_type:" + U82W(KindSlug(kind)) + L"\"]";
    if (!mcver.empty()) facets += L",[\"versions:" + mcver + L"\"]";
    if (!loader.empty() && LoaderRelevant(kind)) facets += L",[\"categories:" + loader + L"\"]";
    facets += L"]";
    path += L"&facets=" + UrlEncode(facets);
    return path;
}

static void AppendHits(const std::string& body, std::vector<ModrinthProject>& out, int limit) {
    mj::Value root;
    if (!mj::Parse(body, root)) return;
    const mj::Value* hits = root.find("hits");
    if (!hits || hits->type != mj::Value::ARRAY) return;
    for (size_t i = 0; i < hits->arr.size(); ++i) {
        ModrinthProject prj = ParseSearchHit(hits->arr[i]);
        if (prj.id.empty()) continue;
        prj.source = 0;
        out.push_back(prj);
        if ((int)out.size() >= limit) break;
    }
}

DWORD WINAPI SearchThread(LPVOID p) {
    DownloaderThreadScope scope;
    SearchParam* param = (SearchParam*)p;
    std::wstring query = param->query, mcver = param->mcver, loader = param->loader;
    int kind = param->kind;
    HWND hNotify = param->hNotify;
    LONG mySession = param->session;
    std::wstring cachePath = param->cachePath;
    bool force = param->force;
    delete param;
    bool quiet = (hNotify == NULL) || (g_QuietSearch != 0);
    SearchBusyScope busyScope(cachePath);

    if (!LoaderRelevant(kind)) loader.clear();

    // 1.6.2.2：缓存永久有效，有缓存就先上榜
    if (!force) {
        std::vector<ModrinthProject> cached;
        if (ReadSearchCache(cachePath, cached) && !cached.empty()) {
            { ModLock lk; g_ModResults = cached; }
            if (!quiet) UI_SetStatus(L"共 %d 个结果", (int)cached.size());
            if (hNotify) PostMessageW(hNotify, WM_APP_SEARCH_DONE, (WPARAM)kind, 0);
            return 0;
        }
    }

    if (!quiet) UI_SetStatus(L"正在加载…");

    std::vector<ModrinthProject> allResults;
    bool networkFail = false;

    // 第一页单独取，顺便拿到 total_hits
    std::string firstBody;
    int totalHits = -1;
    if (!ModrinthHttpGet(BuildSearchPath(query, mcver, loader, kind, 0), firstBody)) {
        networkFail = true;
        if (!quiet) SetModError(L"加载失败");
    } else {
        mj::Value root;
        if (!mj::Parse(firstBody, root)) {
            networkFail = true;
            if (!quiet) SetModError(L"加载失败");
        } else {
            const mj::Value* total = root.find("total_hits");
            if (total && total->type == mj::Value::NUMBER) totalHits = (int)total->n;
            AppendHits(firstBody, allResults, SEARCH_MAX_RESULTS);
        }
    }

    // 第一页先上榜，后续分页在后台继续拉，界面不会一直空着
    if (!networkFail && !allResults.empty() && g_SearchSession == mySession) {
        { ModLock lk; g_ModResults = allResults; }
        if (hNotify) PostMessageW(hNotify, WM_APP_SEARCH_PARTIAL, (WPARAM)kind, 0);
    }

    if (!networkFail && g_SearchSession == mySession) {
        int pages = 1;
        if (totalHits > 0) pages = (totalHits + SEARCH_PAGE_SIZE - 1) / SEARCH_PAGE_SIZE;
        int capPages = (SEARCH_MAX_RESULTS + SEARCH_PAGE_SIZE - 1) / SEARCH_PAGE_SIZE;
        if (pages > capPages) pages = capPages;

        if (pages > 1) {
            if (!quiet) UI_SetStatus(L"正在加载…");
            std::vector<std::wstring> paths;
            paths.reserve(pages - 1);
            for (int pi = 1; pi < pages; ++pi)
                paths.push_back(ModrinthApi(BuildSearchPath(query, mcver, loader, kind, pi * SEARCH_PAGE_SIZE)));

            std::vector<std::string> bodies;
            std::vector<char> okFlags;
            FetchPagesParallel(paths, SEARCH_FETCH_THREADS, bodies, okFlags, &g_SearchSession, mySession);

            // 镜像整体不可用时，用官方地址再并发拉一遍
            int okFirst = 0;
            for (size_t i = 0; i < okFlags.size(); ++i) if (okFlags[i]) ++okFirst;
            if (okFirst == 0 && g_SearchSession == mySession) {
                std::vector<std::wstring> official;
                official.reserve(paths.size());
                for (int pi = 1; pi < pages; ++pi)
                    official.push_back(L"https://api.modrinth.com" + BuildSearchPath(query, mcver, loader, kind, pi * SEARCH_PAGE_SIZE));
                FetchPagesParallel(official, SEARCH_FETCH_THREADS, bodies, okFlags, &g_SearchSession, mySession);
            }

            int okPages = 0;
            for (int pi = 1; pi < pages; ++pi) {
                if (g_SearchSession != mySession) return 0;
                if (okFlags[(size_t)(pi - 1)]) { AppendHits(bodies[(size_t)(pi - 1)], allResults, SEARCH_MAX_RESULTS); ++okPages; }
                if ((int)allResults.size() >= SEARCH_MAX_RESULTS) break;
            }
            if (okPages == 0 && allResults.empty()) {
                networkFail = true;
                if (!quiet) SetModError(L"加载失败");
            }
            LauncherLog_Info(L"Modrinth 并发翻页完成：成功 %d/%d 页", okPages, pages - 1);
        }
    }

    if (g_SearchSession != mySession) return 0;

    if (networkFail || allResults.empty()) {
        std::vector<ModrinthProject> cached;
        if (ReadSearchCache(cachePath, cached)) {
            if (!quiet) SetModError(L"加载失败");
            { ModLock lk; g_ModResults = cached; }
            if (hNotify) PostMessageW(hNotify, WM_APP_SEARCH_DONE, (WPARAM)kind, 0);
            return 0;
        }
    } else {
        WriteSearchCache(cachePath, allResults);
        LauncherLog_Info(L"Modrinth 搜索成功，共 %d 条，已缓存", (int)allResults.size());
    }

    { ModLock lk; g_ModResults = allResults; }
    if (hNotify) PostMessageW(hNotify, WM_APP_SEARCH_DONE, (WPARAM)kind, 0);
    return 0;
}

void Modrinth_SearchAsync(const std::wstring& query, const std::wstring& mcVersion, int kind, const std::wstring& loader, HWND hNotify, bool force) {
    // 1.6.2.1：按设置分流到 CurseForge
    if (g_Settings.modSource == 1) { CurseForge_SearchAsync(query, mcVersion, kind, loader, hNotify, force); return; }

    LONG session = InterlockedIncrement(&g_SearchSession);
    std::wstring cachePath = SearchCachePath(query, mcVersion, loader, kind);
    SearchParam* p = new SearchParam{ query, mcVersion, loader, kind, hNotify, session, cachePath, force };
    HANDLE h = CreateThread(NULL, 0, SearchThread, p, 0, NULL);
    if (h) CloseHandle(h); else delete p;
}

void Modrinth_GetSearchResults(std::vector<ModrinthProject>& out) {
    ModLock lk; out = g_ModResults;
}

// ---------------------------------------------------------------------------
// 1.6.2.2：启动时后台预载默认分类（Mod），缓存永久保存
// ---------------------------------------------------------------------------
volatile LONG g_PreloadState = 0;
volatile LONG g_QuietSearch = 0;

static DWORD WINAPI PreloadThread(LPVOID) {
    Sleep(1500);
    if (g_Settings.selectedVersion.empty()) { InterlockedExchange(&g_PreloadState, 2); return 0; }
    std::wstring mcver = SelectedMcVersion();
    std::wstring loader = DetectLoaderUI();
    std::wstring path = SearchCachePathFor(g_Settings.modSource, L"", mcver, loader, 0);
    long long age = SearchCacheAgeSeconds(path);
    if (age < 0 || age >= 43200) {
        if (g_Settings.modSource == 1)
            CurseForge_SearchAsync(L"", mcver, 0, loader, g_App.hMain, true);
        else
            Modrinth_SearchAsync(L"", mcver, 0, loader, g_App.hMain, true);
    }
    InterlockedExchange(&g_PreloadState, 2);
    return 0;
}

void Mod_PreloadAsync() {
    if (InterlockedCompareExchange(&g_PreloadState, 1, 0) != 0) return;
    HANDLE h = CreateThread(NULL, 0, PreloadThread, NULL, 0, NULL);
    if (h) CloseHandle(h); else InterlockedExchange(&g_PreloadState, 0);
}
