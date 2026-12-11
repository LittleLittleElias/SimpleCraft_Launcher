// Modpack.Install.cpp
// SimpleCraft Launcher 1.6.2.6 - .mrpack 整合包安装
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "Mod.Internal.h"
#include "Download.Internal.h"
#include "Game.Internal.h"
#include "Modpack.Install.h"
#include <cstdio>
#include <algorithm>
#include <vector>
#include <string>

static std::wstring g_LastModpackVersion;

std::wstring Modpack_LastInstalledVersion() { return g_LastModpackVersion; }

static bool CopyTree(const std::wstring& src, const std::wstring& dst) {
    if (!DirExists(src)) return true;
    EnsureFolder(dst);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((src + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return true;
    bool ok = true;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring sp = src + L"\\" + fd.cFileName;
        std::wstring dp = dst + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!CopyTree(sp, dp)) ok = false;
        } else {
            EnsureFolder(dst);
            SetFileAttributesW(dp.c_str(), FILE_ATTRIBUTE_NORMAL);
            if (!CopyFileW(sp.c_str(), dp.c_str(), FALSE)) ok = false;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

static bool SafeRelPath(const std::wstring& in, std::wstring& out) {
    if (in.empty() || in[0] == L'\\' || in[0] == L'/' ||
        (in.size() >= 2 && in[1] == L':')) return false;
    std::wstring p = in;
    std::replace(p.begin(), p.end(), L'/', L'\\');
    if (p.find(L"..") != std::wstring::npos) return false;
    out = p;
    return true;
}

static bool WriteJsonWithId(const std::wstring& src, const std::wstring& dst,
                            const std::wstring& newId, bool addInherits,
                            const std::wstring& parentId) {
    std::string body = W2U8(ReadFileUtf8W(src));
    if (body.empty()) return false;

    // 替换顶层 "id" 的字符串值（loader profile 的 id 是旧版本 id）。
    size_t idPos = body.find("\"id\"");
    if (idPos != std::string::npos) {
        size_t q1 = body.find('"', idPos + 4);
        size_t q2 = (q1 == std::string::npos) ? std::string::npos : body.find('"', q1 + 1);
        if (q1 != std::string::npos && q2 != std::string::npos) {
            body = body.substr(0, q1 + 1) + W2U8(newId) + body.substr(q2);
        }
    }
    if (addInherits && body.find("\"inheritsFrom\"") == std::string::npos) {
        size_t end = body.find_last_of('}');
        if (end != std::string::npos) {
            std::string ins = ",\"inheritsFrom\":\"" + W2U8(parentId) + "\"";
            body.insert(end, ins);
        }
    }
    return WriteTextFileAtomic(dst, body);
}

static std::wstring FetchVanillaUrl(const std::wstring& mcver) {
    std::wstring url = Downloader_GetVersionUrl(mcver);
    if (!url.empty()) return url;
    std::string body;
    if (!Downloader_HttpGet(L"https://launchermeta.mojang.com/mc/game/version_manifest_v2.json", body)) return L"";
    mj::Value root;
    if (!mj::Parse(body, root)) return L"";
    const mj::Value* versions = root.find("versions");
    if (!versions || versions->type != mj::Value::ARRAY) return L"";
    for (size_t i = 0; i < versions->arr.size(); ++i) {
        const mj::Value* id = versions->arr[i].find("id");
        const mj::Value* u = versions->arr[i].find("url");
        if (id && u && id->type == mj::Value::STRING && u->type == mj::Value::STRING &&
            U82W(id->str) == mcver) return U82W(u->str);
    }
    return L"";
}

bool Modpack_InstallFile(const std::wstring& mrpack, std::wstring& outVersionId, std::wstring& err) {
    outVersionId.clear(); err.clear();
    g_LastModpackVersion.clear();
    SetCurrentDirectoryW(GetExeDir().c_str());

    std::wstring tmp = std::wstring(FOLDER_CACHE) + L"\\_mrpack_" + std::to_wstring(GetTickCount64());
    DeleteDirRecursive(tmp);
    EnsureFolder(tmp);
    Progress_SetTask(L"解压整合包...");
    if (!Zip_ExtractTo(mrpack, tmp, true)) {
        err = L"整合包解压失败";
        DeleteDirRecursive(tmp);
        return false;
    }

    std::wstring indexFile = tmp + L"\\modrinth.index.json";
    mj::Value idx;
    if (!mj::Parse(W2U8(ReadFileUtf8W(indexFile)), idx) || idx.type != mj::Value::OBJECT) {
        err = L"整合包缺少 modrinth.index.json";
        DeleteDirRecursive(tmp);
        return false;
    }
    const mj::Value* deps = idx.find("dependencies");
    if (!deps || deps->type != mj::Value::OBJECT) { err = L"整合包依赖信息缺失"; DeleteDirRecursive(tmp); return false; }

    std::wstring mcver, fabric, forge, neo, quilt;
    if (const mj::Value* v = deps->find("minecraft")) if (v->type == mj::Value::STRING) mcver = U82W(v->str);
    if (const mj::Value* v = deps->find("fabric-loader")) if (v->type == mj::Value::STRING) fabric = U82W(v->str);
    if (const mj::Value* v = deps->find("forge")) if (v->type == mj::Value::STRING) forge = U82W(v->str);
    if (const mj::Value* v = deps->find("neoforge")) if (v->type == mj::Value::STRING) neo = U82W(v->str);
    if (const mj::Value* v = deps->find("quilt-loader")) if (v->type == mj::Value::STRING) quilt = U82W(v->str);
    if (mcver.empty()) { err = L"整合包没有指定 Minecraft 版本"; DeleteDirRecursive(tmp); return false; }
    if (!quilt.empty()) { err = L"暂不支持 Quilt 整合包"; DeleteDirRecursive(tmp); return false; }

    // 1) 原版
    std::wstring mcUrl = FetchVanillaUrl(mcver);
    if (mcUrl.empty()) { err = L"找不到 Minecraft " + mcver + L" 的下载地址"; DeleteDirRecursive(tmp); return false; }
    if (!Downloader_IsVersionComplete(mcver)) {
        Progress_SetTask((L"补全原版 " + mcver + L"...").c_str());
        if (!Downloader_EnsureVersionFilesSync(mcver, mcUrl, STAGE_GAME_LIBS, false)) {
            err = L"原版 " + mcver + L" 下载失败：" + Downloader_LastError();
            DeleteDirRecursive(tmp); return false;
        }
    }

    // 2) 加载器
    std::wstring loaderId;
    bool needLoaderJson = false;
    if (!fabric.empty()) {
        Progress_SetTask((L"安装 Fabric " + fabric + L"...").c_str());
        if (!Downloader_InstallFabric(mcver, fabric)) { err = L"Fabric 安装失败：" + Downloader_LastError(); DeleteDirRecursive(tmp); return false; }
        loaderId = L"fabric-loader-" + fabric + L"-" + mcver;
        needLoaderJson = true;
    } else if (!forge.empty()) {
        Progress_SetTask((L"安装 Forge " + forge + L"...").c_str());
        if (!Downloader_InstallForge(mcver, forge)) { err = L"Forge 安装失败：" + Downloader_LastError(); DeleteDirRecursive(tmp); return false; }
        loaderId = mcver + L"-forge-" + forge;
        needLoaderJson = true;
    } else if (!neo.empty()) {
        Progress_SetTask((L"安装 NeoForge " + neo + L"...").c_str());
        if (!Downloader_InstallNeoForge(mcver, neo)) { err = L"NeoForge 安装失败：" + Downloader_LastError(); DeleteDirRecursive(tmp); return false; }
        loaderId = L"neoforge-" + neo;
        needLoaderJson = true;
    }

    std::wstring baseName = U82W(idx.find("name") && idx.find("name")->type == mj::Value::STRING
                                 ? idx.find("name")->str : "Modpack");
    if (baseName.empty()) baseName = L"Modpack";
    std::wstring packId = L"modpack-" + mcver + L"-" + SanitizeFileName(baseName);
    if (packId.size() > 80) packId = packId.substr(0, 80);
    for (size_t i = 0; i < packId.size(); ++i)
        if (packId[i] == L' ') packId[i] = L'_';
    if (packId == L"modpack-") packId = L"modpack-installed";

    std::wstring verDir = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + packId);
    EnsureFolder(verDir);
    std::wstring dstJson = verDir + L"\\" + packId + L".json";

    // 3) 生成整合包版本：复制加载器 profile，改成自己的 id；loader 的 inheritsFrom 原样保留。
    if (needLoaderJson) {
        std::wstring srcJson = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + loaderId + L"\\" + loaderId + L".json");
        if (!FileExists(srcJson) || !WriteJsonWithId(srcJson, dstJson, packId, false, L"")) {
            err = L"生成整合包版本文件失败：" + srcJson;
            DeleteDirRecursive(tmp); return false;
        }
    } else {
        std::wstring srcJson = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + mcver + L"\\" + mcver + L".json");
        if (!FileExists(srcJson) || !WriteJsonWithId(srcJson, dstJson, packId, true, mcver)) {
            err = L"生成整合包版本文件失败";
            DeleteDirRecursive(tmp); return false;
        }
    }

    // 3.5) 先把加载器/原版依赖补全，整合包算“装好”而不是等第一次启动才下库。
    Progress_SetTask(L"补全整合包依赖...");
    if (!Downloader_EnsureVersionFilesSync(packId, L"", STAGE_GAME_LIBS, false)) {
        err = L"整合包依赖下载失败：" + Downloader_LastError();
        DeleteDirRecursive(tmp); return false;
    }

    // 4) 下载 index 里的文件到隔离版本目录
    const mj::Value* files = idx.find("files");
    std::vector<DlTask> jobs;
    if (files && files->type == mj::Value::ARRAY) {
        for (size_t i = 0; i < files->arr.size(); ++i) {
            const mj::Value& f = files->arr[i];
            const mj::Value* env = f.find("env");
            if (env && env->type == mj::Value::OBJECT) {
                const mj::Value* client = env->find("client");
                if (client && client->type == mj::Value::STRING && client->str == "unsupported") continue;
            }
            const mj::Value* path = f.find("path");
            const mj::Value* downloads = f.find("downloads");
            if (!path || path->type != mj::Value::STRING || !downloads ||
                downloads->type != mj::Value::ARRAY || downloads->arr.empty()) continue;
            if (downloads->arr[0].type != mj::Value::STRING) continue;
            std::wstring rel;
            if (!SafeRelPath(U82W(path->str), rel)) {
                LauncherLog_Warn(L"整合包文件路径不安全，已跳过: %ls", U82W(path->str).c_str());
                continue;
            }
            std::wstring sha;
            long long size = -1;
            if (const mj::Value* hs = f.find("hashes")) {
                if (const mj::Value* s = hs->find("sha1")) if (s->type == mj::Value::STRING) sha = U82W(s->str);
            }
            if (const mj::Value* z = f.find("fileSize")) if (z->type == mj::Value::NUMBER) size = (long long)z->n;
            DlTask t;
            t.url = U82W(downloads->arr[0].str);
            t.path = verDir + L"\\" + rel;
            t.sha1 = sha;
            t.size = size;
            jobs.push_back(t);
        }
    }
    if (!jobs.empty()) {
        Progress_SetTask(L"下载整合包文件...");
        int failed = RunParallelDownloads(jobs, 0, 80, L"下载整合包文件");
        if (Progress_IsCancelled()) { DeleteDirRecursive(tmp); return false; }
        if (failed > 0) { err = Format(L"有 %d 个整合包文件下载失败", failed); DeleteDirRecursive(tmp); return false; }
    }

    // 5) overrides（后覆盖，优先于 index 文件）
    Progress_SetTask(L"应用整合包配置...");
    Progress_SetPercent(88);
    CopyTree(tmp + L"\\overrides", verDir);
    CopyTree(tmp + L"\\client-overrides", verDir);

    DeleteDirRecursive(tmp);
    Progress_SetPercent(100);
    g_LastModpackVersion = packId;
    outVersionId = packId;
    LauncherLog_Info(L"整合包安装完成: %ls -> %ls", mrpack.c_str(), packId.c_str());
    return true;
}
