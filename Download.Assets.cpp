// Download.Assets.cpp
// SimpleCraft Launcher 1.6.0.0 - 资源索引与资源对象补全
#include "Launcher.Common.h"
#include "Download.Internal.h"
#include "Version.Merge.h"
#include <cstdio>
#include <algorithm>
// ---------------------------------------------------------------------------
// Assets
// ---------------------------------------------------------------------------
static void CopyAssetTo(const std::wstring& src, const std::wstring& dst) {
    // 1.6.2.6：目标已存在但大小不同（例如资源包/语言文件更新）时必须覆盖，
    // 旧版只看“在不在”，虚拟资源永远停在第一次复制的那份。
    if (FileExists(dst) && FileSizeOf(dst) == FileSizeOf(src)) return;
    size_t pos = dst.find_last_of(L"\\/");
    if (pos != std::wstring::npos) EnsureFolder(dst.substr(0, pos));
    CopyFileW(src.c_str(), dst.c_str(), FALSE);
}

// 读取版本 JSON 并沿 inheritsFrom 链合并父版本。
// Forge / Fabric / NeoForge / OptiFine 的版本文件只有 inheritsFrom，
// assetIndex 等字段都在父版本里；只读本体就取不到资源索引，
// 结果这些整合版本的 assets/objects 永远不会被补全。
bool LoadVersionJsonMerged(const std::wstring& id, mj::Value& root) {
    std::wstring jsonFile = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json");
    if (!mj::Parse(W2U8(ReadFileUtf8W(jsonFile)), root)) return false;
    // 1.6.2.6：和 Game.Args/MergeInherits 共用同一套递归合并，
    // 不再各写一份、只补缺失 key、最多 5 层。
    MergeVersionJson(root, id, 12, false);
    return true;
}

// 1.5.7.4：轻量完整性判定（jar + 全部 libraries + 资源索引）。
// 旧逻辑只看“json + jar 在不在”，只要之前有一次下载中断留下了 jar，
// 之后每次都会被当成“已下载”直接跳过 STAGE_GAME —— 依赖项永远补不上，
// 启动必然 NoClassDefFoundError，再点“校验并补全”还是同一处卡住。
bool Downloader_IsVersionComplete(const std::wstring& id) {
    if (!Downloader_IsVersionDownloaded(id)) return false;

    mj::Value root;
    if (!LoadVersionJsonMerged(id, root)) return false;
    if (!VersionJsonUsable(root, id)) return false;

    std::wstring verDir = std::wstring(FOLDER_VERSIONS) + L"\\" + id;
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
    if (!FileExists(clientJar)) return false;

    const mj::Value* libs = root.find("libraries");
    if (libs && libs->type == mj::Value::ARRAY) {
        for (size_t i = 0; i < libs->arr.size(); ++i) {
            const mj::Value& lib = libs->arr[i];
            if (!LibRulesAllow(lib)) continue;
            const mj::Value* d = lib.find("downloads");
            if (!d) {
                // Fabric/Quilt 的 profile 只有 name+url，没有 downloads；
                // 旧版直接 continue，导致缺 8 个核心库也判定“已安装”。
                std::wstring rel, url, sha; long long sz = -1;
                if (MavenLibraryInfo(lib, rel, url, sha, sz)) {
                    if (!FileExists(AbsPath(std::wstring(FOLDER_LIBRARIES) + L"\\" + rel))) return false;
                }
                continue;
            }
            const mj::Value* art = d->find("artifact");
            if (art) {
                const mj::Value* path = art->find("path");
                if (path && path->type == mj::Value::STRING) {
                    std::wstring p = U82W(path->str);
                    std::replace(p.begin(), p.end(), L'/', L'\\');
                    if (!FileExists(AbsPath(std::wstring(FOLDER_LIBRARIES) + L"\\" + p))) return false;
                }
            }
            const mj::Value* cls = d->find("classifiers");
            if (cls && cls->type == mj::Value::OBJECT) {
                std::wstring key = NativesKey(lib, *cls);
                if (!key.empty()) {
                    const mj::Value* c = cls->find(W2U8(key).c_str());
                    if (c) {
                        const mj::Value* path = c->find("path");
                        if (path && path->type == mj::Value::STRING) {
                            std::wstring p = U82W(path->str);
                            std::replace(p.begin(), p.end(), L'/', L'\\');
                            if (!FileExists(AbsPath(std::wstring(FOLDER_LIBRARIES) + L"\\" + p))) return false;
                        }
                    }
                }
            }
        }
    }

    if (const mj::Value* ai = root.find("assetIndex")) {
        const mj::Value* i = ai->find("id");
        if (i && i->type == mj::Value::STRING) {
            std::wstring idx = std::wstring(FOLDER_ASSETS) + L"\\indexes\\" + U82W(i->str) + L".json";
            if (!FileExists(idx)) return false;
        }
    }
    return true;
}

bool Downloader_EnsureAssetsSync(const std::wstring& id, bool verify) {
    SetCurrentDirectoryW(GetExeDir().c_str());
    if (Progress_IsCancelled()) return false;
    mj::Value root;
    if (!LoadVersionJsonMerged(id, root)) {
        SetLastErrorMsg(L"无法读取版本 JSON: " + std::wstring(FOLDER_VERSIONS) + L"\\" + id + L"\\" + id + L".json");
        return false;
    }

    std::wstring assetsId, assetsUrl, assetsSha;
    long long assetsSize = -1;
    if (const mj::Value* ai = root.find("assetIndex")) {
        const mj::Value* i = ai->find("id");
        const mj::Value* u = ai->find("url");
        const mj::Value* s = ai->find("sha1");
        const mj::Value* z = ai->find("size");
        if (i && i->type == mj::Value::STRING) assetsId = U82W(i->str);
        if (u && u->type == mj::Value::STRING) assetsUrl = U82W(u->str);
        if (s && s->type == mj::Value::STRING) assetsSha = U82W(s->str);
        if (z && z->type == mj::Value::NUMBER) assetsSize = (long long)z->n;
    }
    if (assetsId.empty() || assetsUrl.empty()) return true;

    std::wstring idxPath = std::wstring(FOLDER_ASSETS) + L"\\indexes\\" + assetsId + L".json";
    if (!EnsureJsonFile(idxPath, assetsUrl, assetsSha, assetsSize)) return false;

    mj::Value idx;
    if (!mj::Parse(W2U8(ReadFileUtf8W(idxPath)), idx)) {
        SetLastErrorMsg(L"资源索引解析失败: " + idxPath);
        return false;
    }
    const mj::Value* objs = idx.find("objects");
    if (!objs || objs->type != mj::Value::OBJECT) return true;

    std::vector<DlTask> jobs;
    jobs.reserve(objs->obj.size());
    for (size_t i = 0; i < objs->obj.size(); ++i) {
        const mj::Value& obj = objs->obj[i].second;
        const mj::Value* hash = obj.find("hash");
        if (!hash || hash->type != mj::Value::STRING || hash->str.size() < 2) continue;
        std::string h = hash->str;
        std::wstring prefix = U82W(h.substr(0, 2));
        std::wstring hashW = U82W(h);
        std::wstring path = std::wstring(FOLDER_ASSETS) + L"\\objects\\" + prefix + L"\\" + hashW;
        const mj::Value* sz = obj.find("size");
        long long size = (sz && sz->type == mj::Value::NUMBER) ? (long long)sz->n : -1;

        // 启动时也做一次大小校验（只 stat，不算 SHA，开销很小），
        // 这样被截断/0 字节的对象会被重新下载，而不是“文件在就算好”。
        bool present = FileExists(path);
        if (present && size >= 0 && FileSizeOf(path) != size) present = false;
        if (present && verify) present = Downloader_VerifyFile(path, hashW, size);
        if (present) continue;

        DlTask t;
        t.url = UrlToAssetSource(L"https://resources.download.minecraft.net/" + prefix + L"/" + hashW);
        t.path = path;
        t.sha1 = hashW;
        t.size = size;
        jobs.push_back(t);
    }

    LauncherLog_InfoM(L"ModDownload", L"资源检查：%ls，待补全 %d 个对象", id.c_str(), (int)jobs.size());
    if (!jobs.empty()) {
        Progress_SetTask(L"补全资源文件...");
        int failed = RunParallelDownloads(jobs, 0, 100, L"补全资源文件");
        if (Progress_IsCancelled()) return false;
        if (failed > 0) {
            SetLastErrorMsg(Format(L"有 %d 个资源文件下载失败", failed));
            return false;
        }
    } else {
        Progress_SetPercent(100);
    }

    bool virtualAssets = idx.find("virtual") && idx.find("virtual")->boolOr(false);
    bool mapToResources = idx.find("map_to_resources") && idx.find("map_to_resources")->boolOr(false);
    if (virtualAssets || mapToResources) {
        for (size_t i = 0; i < objs->obj.size(); ++i) {
            const std::string& name = objs->obj[i].first;
            const mj::Value& obj = objs->obj[i].second;
            const mj::Value* hash = obj.find("hash");
            if (!hash || hash->type != mj::Value::STRING || hash->str.size() < 2) continue;
            std::wstring hashW = U82W(hash->str);
            std::wstring src = std::wstring(FOLDER_ASSETS) + L"\\objects\\" +
                               U82W(hash->str.substr(0, 2)) + L"\\" + hashW;
            std::wstring logical = U82W(name);
            std::replace(logical.begin(), logical.end(), L'/', L'\\');
            if (virtualAssets) {
                CopyAssetTo(src, std::wstring(FOLDER_ASSETS) + L"\\virtual\\" + assetsId + L"\\" + logical);
            }
            if (mapToResources) {
                CopyAssetTo(src, std::wstring(FOLDER_RESOURCES) + L"\\" + logical);
            }
        }
    }
    return true;
}
