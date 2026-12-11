// Mod.Detail.cpp
// SimpleCraft Launcher 1.6.0.0 - Modrinth 项目详情
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "Mod.Internal.h"
#include <cstdio>
#include <algorithm>
#include <vector>

struct DetailFetchParam { std::wstring projectId, mcver; HWND hNotify; LONG session; };
static bool FillVersionInfoFromJson(const mj::Value& v, const std::wstring& loaderName, ModrinthVersionInfo& out) {
    const mj::Value* id = v.find("id");
    const mj::Value* vn = v.find("version_number");
    const mj::Value* gv = v.find("game_versions");
    const mj::Value* files = v.find("files");
    if (!files || files->type != mj::Value::ARRAY || files->arr.empty()) return false;

    const mj::Value* file = &files->arr[0];
    for (size_t k = 0; k < files->arr.size(); ++k) {
        const mj::Value* prim = files->arr[k].find("primary");
        if (prim && prim->type == mj::Value::BOOL && prim->b) { file = &files->arr[k]; break; }
    }
    const mj::Value* u = file->find("url");
    const mj::Value* fn = file->find("filename");
    const mj::Value* sz = file->find("size");
    const mj::Value* hashes = file->find("hashes");
    if (!u || u->type != mj::Value::STRING) return false;

    out = ModrinthVersionInfo{};
    if (id && id->type == mj::Value::STRING) out.id = U82W(id->str);
    if (vn && vn->type == mj::Value::STRING) out.versionNumber = U82W(vn->str);
    if (gv && gv->type == mj::Value::ARRAY) {
        for (size_t k = 0; k < gv->arr.size(); ++k) {
            if (gv->arr[k].type == mj::Value::STRING) {
                if (!out.gameVersions.empty()) out.gameVersions += L", ";
                out.gameVersions += U82W(gv->arr[k].str);
            }
        }
    }
    out.loaders = loaderName;
    out.downloadUrl = U82W(u->str);
    if (fn && fn->type == mj::Value::STRING) out.filename = U82W(fn->str);
    if (hashes) {
        const mj::Value* s = hashes->find("sha1");
        if (s && s->type == mj::Value::STRING) out.sha1 = U82W(s->str);
    }
    out.size = (sz && sz->type == mj::Value::NUMBER) ? (long long)sz->n : -1;
    return true;
}

static bool PickLatestForLoader(const mj::Value& versions, const std::wstring& loaderName, ModrinthVersionInfo& out) {
    if (versions.type != mj::Value::ARRAY) return false;
    for (size_t i = 0; i < versions.arr.size(); ++i) {
        const mj::Value& v = versions.arr[i];
        const mj::Value* loaders = v.find("loaders");
        if (!loaders || loaders->type != mj::Value::ARRAY) continue;
        bool match = false;
        for (size_t k = 0; k < loaders->arr.size(); ++k) {
            if (loaders->arr[k].type == mj::Value::STRING && U82W(loaders->arr[k].str) == loaderName) { match = true; break; }
        }
        if (!match) continue;
        if (FillVersionInfoFromJson(v, loaderName, out)) return true;
    }
    return false;
}

static bool PickFirstVersion(const mj::Value& versions, ModrinthVersionInfo& out) {
    if (versions.type != mj::Value::ARRAY) return false;
    for (size_t i = 0; i < versions.arr.size(); ++i) {
        if (FillVersionInfoFromJson(versions.arr[i], L"generic", out)) return true;
    }
    return false;
}

static DWORD WINAPI DetailFetchThread(LPVOID p) {
    DownloaderThreadScope scope;
    DetailFetchParam* param = (DetailFetchParam*)p;
    std::wstring projectId = param->projectId, mcver = param->mcver;
    HWND hNotify = param->hNotify;
    LONG mySession = param->session;
    delete param;

    ModrinthProjectDetail detail;
    detail.id = projectId;

    std::wstring projCache = DetailProjCachePath(projectId);
    std::wstring verCache = DetailVerCachePath(projectId, mcver);

    std::string projBody;
    bool projOk = ModrinthHttpGet(L"/v2/project/" + projectId, projBody);
    if (!projOk) {
        std::wstring w = ReadFileUtf8W(projCache);
        if (!w.empty()) { projBody = W2U8(w); projOk = true; SetModError(L"网络异常"); }
        else SetModError(L"获取项目详情失败：" + Downloader_LastError());
    } else {
        WriteFileAtomicMod(projCache, projBody);
    }

    if (projOk) {
        mj::Value root;
        if (mj::Parse(projBody, root)) {
            const mj::Value* slug = root.find("slug");
            const mj::Value* title = root.find("title");
            const mj::Value* desc = root.find("description");
            const mj::Value* body = root.find("body");
            const mj::Value* cats = root.find("categories");
            const mj::Value* type = root.find("project_type");
            const mj::Value* dl = root.find("downloads");
            const mj::Value* fl = root.find("followers");
            if (slug && slug->type == mj::Value::STRING) detail.slug = U82W(slug->str);
            if (title && title->type == mj::Value::STRING) detail.title = U82W(title->str);
            if (desc && desc->type == mj::Value::STRING) detail.description = U82W(desc->str);
            if (body && body->type == mj::Value::STRING) detail.body = StripMarkdown(U82W(body->str));
            if (cats) detail.categories = JoinCategories(*cats);
            if (type && type->type == mj::Value::STRING) detail.projectType = U82W(type->str);
            detail.downloads = (dl && dl->type == mj::Value::NUMBER) ? (int)dl->n : 0;
            detail.follows = (fl && fl->type == mj::Value::NUMBER) ? (int)fl->n : 0;
            // 1.6.2.1：详情页“在浏览器打开”用真实地址
            if (!detail.slug.empty()) {
                std::wstring typeStr = detail.projectType.empty() ? L"mod" : detail.projectType;
                detail.webUrl = std::wstring(L"https://modrinth.com/") + typeStr + L"/" + detail.slug;
            }
        }
    }

    std::wstring verPath = L"/v2/project/" + projectId + L"/version";
    if (!mcver.empty()) verPath += L"?game_versions=" + UrlEncode(L"[\"" + mcver + L"\"]");
    std::string verBody;
    bool verOk = ModrinthHttpGet(verPath, verBody);
    if (!verOk) {
        std::wstring w = ReadFileUtf8W(verCache);
        if (!w.empty()) { verBody = W2U8(w); verOk = true; }
    } else {
        WriteFileAtomicMod(verCache, verBody);
    }

    if (verOk) {
        mj::Value root;
        if (mj::Parse(verBody, root) && root.type == mj::Value::ARRAY) {
            detail.hasForge    = PickLatestForLoader(root, L"forge",    detail.forgeLatest);
            detail.hasFabric   = PickLatestForLoader(root, L"fabric",   detail.fabricLatest);
            detail.hasNeoForge = PickLatestForLoader(root, L"neoforge", detail.neoforgeLatest);
            detail.hasOptiFine = PickLatestForLoader(root, L"optifine", detail.optiFineLatest);

            if (!detail.hasForge && !detail.hasFabric && !detail.hasNeoForge && !detail.hasOptiFine) {
                if (PickFirstVersion(root, detail.forgeLatest)) { detail.hasForge = true; detail.genericMode = true; }
            }
        }
    }

    {
        DetailLock lk;
        if (g_DetailSession == mySession) g_ProjectDetail = detail;
    }
    if (hNotify && g_DetailSession == mySession) PostMessageW(hNotify, WM_APP_MOD_DETAIL_READY, 0, 0);
    return 0;
}

void Modrinth_FetchProjectDetailAsync(const std::wstring& projectId, const std::wstring& mcVersion, HWND hNotify, int source, int kind) {
    // 1.6.2.1：按来源分流
    if (source == 1) { CurseForge_FetchProjectDetailAsync(projectId, mcVersion, kind, hNotify); return; }
    LONG session = InterlockedIncrement(&g_DetailSession);
    {
        DetailLock lk;
        g_ProjectDetail = ModrinthProjectDetail{};
        g_ProjectDetail.id = projectId;
    }
    DetailFetchParam* p = new DetailFetchParam{ projectId, mcVersion, hNotify, session };
    HANDLE h = CreateThread(NULL, 0, DetailFetchThread, p, 0, NULL);
    if (h) CloseHandle(h); else delete p;
}

void Modrinth_GetProjectDetail(ModrinthProjectDetail& out) { DetailLock lk; out = g_ProjectDetail; }


