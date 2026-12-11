// Mod.CurseForge.cpp
// SimpleCraft Launcher 1.6.2.1 - CurseForge 支持（经 MCIM 镜像的官方 v1 接口）
//
// 官方 api.curseforge.com 需要 API Key，启动器不内置密钥；
// MCIM（mod.mcimirror.top）提供了同结构的只读代理，返回的就是官方 JSON。
// 简介正文官方接口在镜像里没有实现，这里用 cfwidget 尽力补一次，失败就用摘要。
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "Mod.Internal.h"
#include <cstdio>
#include <algorithm>
#include <vector>

#define CF_PAGE_SIZE      50
#define CF_MAX_RESULTS    10000   // 官方接口限制 index + pageSize <= 10000
#define CF_FETCH_THREADS  6
#define CF_CACHE_FRESH    600
#define CF_API_ROOT       L"https://mod.mcimirror.top/curseforge/v1"

static std::wstring CfUrl(const std::wstring& path) { return std::wstring(CF_API_ROOT) + path; }

bool CurseForge_HttpGet(const std::wstring& path, std::string& body) {
    body.clear();
    if (Downloader_HttpGet(CfUrl(path), body) && !body.empty()) return true;
    return false;
}

static const char* CfClassId(int kind) {
    switch (kind) {
        case MK_MOD:          return "6";
        case MK_MODPACK:      return "4471";
        case MK_DATAPACK:     return "6945";
        case MK_RESOURCEPACK: return "12";
        case MK_SHADER:       return "6552";
        default:              return "6";
    }
}

// CurseForge 的 modLoaderType：1=Forge 4=Fabric 6=NeoForge
static int CfLoaderType(const std::wstring& loader) {
    std::wstring l = StrLower(loader);
    if (l == L"forge")    return 1;
    if (l == L"fabric")   return 4;
    if (l == L"neoforge") return 6;
    return 0;
}

static const WCHAR* CfSiteType(int kind) {
    switch (kind) {
        case MK_MOD:          return L"mc-mods";
        case MK_MODPACK:      return L"modpacks";
        case MK_RESOURCEPACK: return L"texture-packs";
        case MK_SHADER:       return L"shaders";
        default:              return L"mc-mods";
    }
}

std::wstring CurseForge_CachePath(const std::wstring& query, const std::wstring& mcver, const std::wstring& loader, int kind) {
    std::wstring key = query + L"|" + mcver + L"|" + loader + L"|" + std::to_wstring(kind);
    unsigned int h = 2166136261u;
    for (size_t i = 0; i < key.size(); ++i) { h ^= (unsigned int)key[i]; h *= 16777619u; }
    WCHAR name[64]; FormatBuf(name, 64, L"curseforge_%d_%08x.json", kind, h);
    return std::wstring(FOLDER_CACHE) + L"\\" + name;
}

static std::wstring CfDetailCachePath(const std::wstring& modId) {
    return std::wstring(FOLDER_CACHE) + L"\\curseforge_proj_" + SanitizeFileName(modId) + L".json";
}

// ---------------------------------------------------------------------------
// 搜索参数拼装
// ---------------------------------------------------------------------------
static std::wstring CfBuildSearchPath(const std::wstring& query, const std::wstring& mcver,
                                      const std::wstring& loader, int kind, int index) {
    std::wstring path = L"/mods/search?gameId=432&classId=" + std::wstring(U82W(CfClassId(kind))) +
                        L"&index=" + std::to_wstring(index) + L"&pageSize=" + std::to_wstring(CF_PAGE_SIZE) +
                        L"&sortField=2&sortOrder=desc";
    if (!query.empty()) path += L"&searchFilter=" + UrlEncode(query);
    if (!mcver.empty()) path += L"&gameVersion=" + UrlEncode(mcver);
    if (LoaderRelevant(kind)) {
        int lt = CfLoaderType(loader);
        if (lt > 0) path += L"&modLoaderType=" + std::to_wstring(lt);
    }
    return path;
}

static ModrinthProject CfParseHit(const mj::Value& it) {
    ModrinthProject p;
    p.source = 1;
    const mj::Value* v;
    if ((v = it.find("id")) && v->type == mj::Value::NUMBER)
        p.id = Format(L"%lld", (long long)v->n);
    if ((v = it.find("name")) && v->type == mj::Value::STRING) p.title = U82W(v->str);
    if ((v = it.find("slug")) && v->type == mj::Value::STRING) p.slug = U82W(v->str);
    if ((v = it.find("summary")) && v->type == mj::Value::STRING) p.description = U82W(v->str);
    if ((v = it.find("downloadCount")) && v->type == mj::Value::NUMBER) p.downloads = (int)v->n;
    if ((v = it.find("classId")) && v->type == mj::Value::NUMBER) p.projectType = Format(L"%d", (int)v->n);
    if ((v = it.find("logo"))) {
        const mj::Value* thumb = v->find("thumbnailUrl");
        if (thumb && thumb->type == mj::Value::STRING) p.iconUrl = U82W(thumb->str);
    }
    if ((v = it.find("authors")) && v->type == mj::Value::ARRAY && !v->arr.empty()) {
        const mj::Value* name = v->arr[0].find("name");
        if (name && name->type == mj::Value::STRING) p.author = U82W(name->str);
    }
    if ((v = it.find("categories"))) p.categories = JoinCategories(*v);
    return p;
}

static void CfAppendHits(const std::string& body, std::vector<ModrinthProject>& out, int limit) {
    mj::Value root;
    if (!mj::Parse(body, root)) return;
    const mj::Value* data = root.find("data");
    if (!data || data->type != mj::Value::ARRAY) return;
    for (size_t i = 0; i < data->arr.size(); ++i) {
        ModrinthProject prj = CfParseHit(data->arr[i]);
        if (prj.id.empty()) continue;
        out.push_back(prj);
        if ((int)out.size() >= limit) break;
    }
}

struct SearchBusyScope {
    explicit SearchBusyScope(const std::wstring& key) {
        { ModLock lk; g_SearchBusyKey = key; }
        InterlockedIncrement(&g_SearchBusy);
    }
    ~SearchBusyScope() { InterlockedDecrement(&g_SearchBusy); }
};

struct CfSearchParam { std::wstring query, mcver, loader; int kind; HWND hNotify; LONG session; std::wstring cachePath; bool force; };

static DWORD WINAPI CfSearchThread(LPVOID lp) {
    DownloaderThreadScope scope;
    CfSearchParam* param = (CfSearchParam*)lp;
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
    int totalHits = -1;

    std::string firstBody;
    if (!CurseForge_HttpGet(CfBuildSearchPath(query, mcver, loader, kind, 0), firstBody)) {
        networkFail = true;
        if (!quiet) SetModError(L"加载失败");
    } else {
        mj::Value root;
        if (!mj::Parse(firstBody, root)) {
            networkFail = true;
            if (!quiet) SetModError(L"加载失败");
        } else {
            const mj::Value* pg = root.find("pagination");
            if (pg) {
                const mj::Value* tc = pg->find("totalCount");
                if (tc && tc->type == mj::Value::NUMBER) totalHits = (int)tc->n;
            }
            CfAppendHits(firstBody, allResults, CF_MAX_RESULTS);
        }
    }

    if (!networkFail && !allResults.empty() && g_SearchSession == mySession) {
        { ModLock lk; g_ModResults = allResults; }
        if (hNotify) PostMessageW(hNotify, WM_APP_SEARCH_PARTIAL, (WPARAM)kind, 0);
    }

    if (!networkFail && g_SearchSession == mySession) {
        int pages = 1;
        if (totalHits > 0) pages = (totalHits + CF_PAGE_SIZE - 1) / CF_PAGE_SIZE;
        int capPages = (CF_MAX_RESULTS + CF_PAGE_SIZE - 1) / CF_PAGE_SIZE;
        if (pages > capPages) pages = capPages;

        if (pages > 1) {
            if (!quiet) UI_SetStatus(L"正在加载…");
            std::vector<std::wstring> paths;
            paths.reserve(pages - 1);
            for (int pi = 1; pi < pages; ++pi)
                paths.push_back(CfUrl(CfBuildSearchPath(query, mcver, loader, kind, pi * CF_PAGE_SIZE)));

            std::vector<std::string> bodies;
            std::vector<char> okFlags;
            FetchPagesParallel(paths, CF_FETCH_THREADS, bodies, okFlags, &g_SearchSession, mySession);

            int okPages = 0;
            for (int pi = 1; pi < pages; ++pi) {
                if (g_SearchSession != mySession) return 0;
                if (okFlags[(size_t)(pi - 1)]) { CfAppendHits(bodies[(size_t)(pi - 1)], allResults, CF_MAX_RESULTS); ++okPages; }
                if ((int)allResults.size() >= CF_MAX_RESULTS) break;
            }
            LauncherLog_Info(L"CurseForge 并发翻页完成：成功 %d/%d 页", okPages, pages - 1);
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
        LauncherLog_Info(L"CurseForge 搜索成功，共 %d 条，已缓存", (int)allResults.size());
    }

    { ModLock lk; g_ModResults = allResults; }
    if (hNotify) PostMessageW(hNotify, WM_APP_SEARCH_DONE, (WPARAM)kind, 0);
    return 0;
}

void CurseForge_SearchAsync(const std::wstring& query, const std::wstring& mcVersion, int kind, const std::wstring& loader, HWND hNotify, bool force) {
    LONG session = InterlockedIncrement(&g_SearchSession);
    std::wstring cachePath = CurseForge_CachePath(query, mcVersion, loader, kind);
    CfSearchParam* p = new CfSearchParam{ query, mcVersion, loader, kind, hNotify, session, cachePath, force };
    HANDLE h = CreateThread(NULL, 0, CfSearchThread, p, 0, NULL);
    if (h) CloseHandle(h); else delete p;
}

// ---------------------------------------------------------------------------
// 详情
// ---------------------------------------------------------------------------
static bool CfIsGameVersionString(const std::wstring& s) {
    if (s.empty()) return false;
    if (s[0] < L'0' || s[0] > L'9') return false;
    return true;
}

static bool CfFillVersionFromFile(const mj::Value& f, const std::wstring& loaderName, const std::wstring& mcver, ModrinthVersionInfo& out) {
    const mj::Value* url = f.find("downloadUrl");
    const mj::Value* fn = f.find("fileName");
    const mj::Value* id = f.find("id");
    const mj::Value* dn = f.find("displayName");
    if (!fn || fn->type != mj::Value::STRING) return false;

    out = ModrinthVersionInfo{};
    out.filename = U82W(fn->str);
    out.downloadUrl.clear();
    if (url && url->type == mj::Value::STRING) out.downloadUrl = U82W(url->str);

    long long fileId = (id && id->type == mj::Value::NUMBER) ? (long long)id->n : 0;
    if (out.downloadUrl.empty() && fileId > 0) {
        // 作者关闭第三方下载时官方接口不返回 URL，CDN 地址本身是可以拼出来的
        WCHAR buf[128];
        FormatBuf(buf, 128, L"https://edge.forgecdn.net/files/%lld/%03lld/", fileId / 1000, fileId % 1000);
        out.downloadUrl = std::wstring(buf) + UrlEncode(out.filename);
    }
    if (out.downloadUrl.empty()) return false;

    if (dn && dn->type == mj::Value::STRING) out.versionNumber = U82W(dn->str);
    if (out.versionNumber.empty()) out.versionNumber = out.filename;
    // CurseForge 的 displayName 往往已经带上了游戏版本（如“15.75.0.244 for Forge 1.20.1”），
    // 右边还会单独显示 gameVersions，这里把重复的尾部去掉
    if (!mcver.empty()) {
        std::wstring tail = L" " + mcver;
        if (out.versionNumber.size() > tail.size() &&
            out.versionNumber.compare(out.versionNumber.size() - tail.size(), tail.size(), tail) == 0) {
            out.versionNumber.erase(out.versionNumber.size() - tail.size());
            while (!out.versionNumber.empty() && (out.versionNumber.back() == L' ' || out.versionNumber.back() == L'-'))
                out.versionNumber.pop_back();
        }
    }

    const mj::Value* gv = f.find("gameVersions");
    if (gv && gv->type == mj::Value::ARRAY) {
        std::vector<std::wstring> seen;
        for (size_t k = 0; k < gv->arr.size(); ++k) {
            if (gv->arr[k].type != mj::Value::STRING) continue;
            std::wstring g = U82W(gv->arr[k].str);
            if (!CfIsGameVersionString(g)) continue;
            bool dup = false;
            for (size_t m = 0; m < seen.size(); ++m) if (seen[m] == g) { dup = true; break; }
            if (dup) continue;
            seen.push_back(g);
            if (!out.gameVersions.empty()) out.gameVersions += L", ";
            out.gameVersions += g;
        }
    }
    out.loaders = loaderName;

    const mj::Value* hashes = f.find("hashes");
    if (hashes && hashes->type == mj::Value::ARRAY) {
        for (size_t k = 0; k < hashes->arr.size(); ++k) {
            const mj::Value* algo = hashes->arr[k].find("algo");
            const mj::Value* val  = hashes->arr[k].find("value");
            if (algo && algo->type == mj::Value::NUMBER && (int)algo->n == 1 &&
                val && val->type == mj::Value::STRING) {
                out.sha1 = U82W(val->str);
                break;
            }
        }
    }
    const mj::Value* len = f.find("fileLength");
    out.size = (len && len->type == mj::Value::NUMBER) ? (long long)len->n : -1;
    out.id = Format(L"%lld", fileId);
    return true;
}

static bool CfFileHasLoader(const mj::Value& f, const WCHAR* loaderName) {
    const mj::Value* gv = f.find("gameVersions");
    if (!gv || gv->type != mj::Value::ARRAY) return false;
    for (size_t k = 0; k < gv->arr.size(); ++k)
        if (gv->arr[k].type == mj::Value::STRING && U82W(gv->arr[k].str) == loaderName) return true;
    return false;
}

// 尽力抓 cfwidget 的 HTML 简介（官方镜像不返回 description）
static std::wstring CfFetchDescription(int kind, const std::wstring& slug) {
    if (slug.empty()) return L"";
    std::wstring url = std::wstring(L"https://api.cfwidget.com/minecraft/") + CfSiteType(kind) + L"/" + slug;
    std::string body;
    if (!Downloader_HttpGet(url, body) || body.empty()) return L"";
    mj::Value root;
    if (!mj::Parse(body, root)) return L"";
    const mj::Value* d = root.find("description");
    if (!d || d->type != mj::Value::STRING) return L"";
    return StripMarkdown(U82W(d->str));
}

struct CfDetailParam { std::wstring modId, mcver; int kind; HWND hNotify; LONG session; };

static DWORD WINAPI CfDetailThread(LPVOID lp) {
    DownloaderThreadScope scope;
    CfDetailParam* param = (CfDetailParam*)lp;
    std::wstring modId = param->modId, mcver = param->mcver;
    int kind = param->kind;
    HWND hNotify = param->hNotify;
    LONG mySession = param->session;
    delete param;

    ModrinthProjectDetail detail;
    detail.id = modId;
    detail.source = 1;

    std::wstring projCache = CfDetailCachePath(modId);
    std::string projBody;
    bool projOk = CurseForge_HttpGet(L"/mods/" + modId, projBody);
    if (!projOk) {
        std::wstring w = ReadFileUtf8W(projCache);
        if (!w.empty()) { projBody = W2U8(w); projOk = true; SetModError(L"网络异常"); }
        else SetModError(L"获取 CurseForge 项目详情失败：" + Downloader_LastError());
    } else {
        WriteFileAtomicMod(projCache, projBody);
    }

    if (projOk) {
        mj::Value root;
        if (mj::Parse(projBody, root)) {
            const mj::Value* data = root.find("data");
            const mj::Value& m = (data && data->type == mj::Value::OBJECT) ? *data : root;
            const mj::Value* v;
            if ((v = m.find("name")) && v->type == mj::Value::STRING) detail.title = U82W(v->str);
            if ((v = m.find("slug")) && v->type == mj::Value::STRING) detail.slug = U82W(v->str);
            if ((v = m.find("summary")) && v->type == mj::Value::STRING) detail.description = U82W(v->str);
            if ((v = m.find("downloadCount")) && v->type == mj::Value::NUMBER) detail.downloads = (int)v->n;
            if ((v = m.find("thumbsUpCount")) && v->type == mj::Value::NUMBER) detail.follows = (int)v->n;
            if ((v = m.find("categories"))) detail.categories = JoinCategories(*v);
            if ((v = m.find("links"))) {
                const mj::Value* w = v->find("websiteUrl");
                if (w && w->type == mj::Value::STRING) detail.webUrl = U82W(w->str);
            }
            if (detail.webUrl.empty() && !detail.slug.empty())
                detail.webUrl = std::wstring(L"https://www.curseforge.com/minecraft/") + CfSiteType(kind) + L"/" + detail.slug;
        }
    }

    // 文件列表：取最新一页，按加载器各挑一个
    std::wstring filesPath = L"/mods/" + modId + L"/files?pageSize=" + std::to_wstring(CF_PAGE_SIZE);
    if (!mcver.empty()) filesPath += L"&gameVersion=" + UrlEncode(mcver);
    std::string filesBody;
    if (CurseForge_HttpGet(filesPath, filesBody)) {
        mj::Value root;
        if (mj::Parse(filesBody, root)) {
            const mj::Value* data = root.find("data");
            if (data && data->type == mj::Value::ARRAY) {
                for (size_t i = 0; i < data->arr.size(); ++i) {
                    const mj::Value& f = data->arr[i];
                    const mj::Value* av = f.find("isAvailable");
                    if (av && av->type == mj::Value::BOOL && !av->b) continue;
                    if (!mcver.empty()) {
                        const mj::Value* gv = f.find("gameVersions");
                        bool hitVer = false;
                        if (gv && gv->type == mj::Value::ARRAY)
                            for (size_t k = 0; k < gv->arr.size(); ++k)
                                if (gv->arr[k].type == mj::Value::STRING && U82W(gv->arr[k].str) == mcver) { hitVer = true; break; }
                        if (!hitVer) continue;
                    }
                    if (!detail.hasForge && CfFileHasLoader(f, L"Forge")) {
                        detail.hasForge = CfFillVersionFromFile(f, L"forge", mcver, detail.forgeLatest);
                    }
                    if (!detail.hasFabric && CfFileHasLoader(f, L"Fabric")) {
                        detail.hasFabric = CfFillVersionFromFile(f, L"fabric", mcver, detail.fabricLatest);
                    }
                    if (!detail.hasNeoForge && CfFileHasLoader(f, L"NeoForge")) {
                        detail.hasNeoForge = CfFillVersionFromFile(f, L"neoforge", mcver, detail.neoforgeLatest);
                    }
                    if (detail.hasForge && detail.hasFabric && detail.hasNeoForge) break;
                }
                if (!detail.hasForge && !detail.hasFabric && !detail.hasNeoForge) {
                    for (size_t i = 0; i < data->arr.size(); ++i) {
                        if (CfFillVersionFromFile(data->arr[i], L"generic", mcver, detail.forgeLatest)) {
                            detail.hasForge = true; detail.genericMode = true; break;
                        }
                    }
                }
            }
        }
    }

    // 简介正文（可选，失败不影响详情）
    if (detail.body.empty()) {
        std::wstring desc = CfFetchDescription(kind, detail.slug);
        if (!desc.empty()) detail.body = desc;
    }

    {
        DetailLock lk;
        if (g_DetailSession == mySession) g_ProjectDetail = detail;
    }
    if (hNotify && g_DetailSession == mySession) PostMessageW(hNotify, WM_APP_MOD_DETAIL_READY, 0, 0);
    return 0;
}

void CurseForge_FetchProjectDetailAsync(const std::wstring& modId, const std::wstring& mcVersion, int kind, HWND hNotify) {
    LONG session = InterlockedIncrement(&g_DetailSession);
    {
        DetailLock lk;
        g_ProjectDetail = ModrinthProjectDetail{};
        g_ProjectDetail.id = modId;
        g_ProjectDetail.source = 1;
    }
    CfDetailParam* p = new CfDetailParam{ modId, mcVersion, kind, hNotify, session };
    HANDLE h = CreateThread(NULL, 0, CfDetailThread, p, 0, NULL);
    if (h) CloseHandle(h); else delete p;
}
