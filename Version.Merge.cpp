// Version.Merge.cpp
// SimpleCraft Launcher 1.6.2.6 - 正确合并 inheritsFrom 的 arguments / libraries
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "Version.Merge.h"
#include <algorithm>
#include <set>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// 小工具
// ---------------------------------------------------------------------------
static void EraseKey(mj::Value& obj, const char* key) {
    if (obj.type != mj::Value::OBJECT) return;
    for (std::vector<std::pair<std::string, mj::Value>>::iterator it = obj.obj.begin();
         it != obj.obj.end(); ++it) {
        if (it->first == key) { obj.obj.erase(it); return; }
    }
}

static void SetObjectKey(mj::Value& obj, const char* key, mj::Value value) {
    if (obj.type != mj::Value::OBJECT) { obj.type = mj::Value::OBJECT; obj.obj.clear(); }
    for (size_t i = 0; i < obj.obj.size(); ++i) {
        if (obj.obj[i].first == key) { obj.obj[i].second = std::move(value); return; }
    }
    obj.obj.push_back(std::make_pair(std::string(key), std::move(value)));
}

static mj::Value& EnsureArray(mj::Value& obj, const char* key) {
    mj::Value* v = obj.find(key);
    if (!v || v->type != mj::Value::ARRAY) {
        mj::Value arr;
        arr.type = mj::Value::ARRAY;
        SetObjectKey(obj, key, std::move(arr));
        v = obj.find(key);
    }
    return *v;
}

static void AppendArgs(mj::Value& dst, const mj::Value& src, bool prepend) {
    if (src.type != mj::Value::ARRAY) return;
    if (dst.type != mj::Value::ARRAY) { dst.type = mj::Value::ARRAY; dst.arr.clear(); }
    if (prepend) {
        dst.arr.insert(dst.arr.begin(), src.arr.begin(), src.arr.end());
    } else {
        dst.arr.insert(dst.arr.end(), src.arr.begin(), src.arr.end());
    }
}

// 把老式 minecraftArguments 拆成 arguments.game 的字符串数组。
// 只需要处理空格和双引号；${...} 原样保留，启动前再统一替换。
static void AppendMinecraftArguments(mj::Value& gameArray, const std::string& text, bool prepend) {
    std::vector<mj::Value> parts;
    std::string cur;
    bool inQuote = false, has = false;
    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (c == '"') { inQuote = !inQuote; has = true; continue; }
        if (!inQuote && (c == ' ' || c == '\t')) {
            if (has || !cur.empty()) {
                mj::Value v; v.type = mj::Value::STRING; v.str = cur;
                parts.push_back(v);
                cur.clear(); has = false;
            }
        } else {
            cur += c; has = true;
        }
    }
    if (has || !cur.empty()) {
        mj::Value v; v.type = mj::Value::STRING; v.str = cur;
        parts.push_back(v);
    }
    if (parts.empty()) return;
    if (gameArray.type != mj::Value::ARRAY) { gameArray.type = mj::Value::ARRAY; gameArray.arr.clear(); }
    if (prepend) gameArray.arr.insert(gameArray.arr.begin(), parts.begin(), parts.end());
    else gameArray.arr.insert(gameArray.arr.end(), parts.begin(), parts.end());
}

// ---------------------------------------------------------------------------
// arguments 合并
// ---------------------------------------------------------------------------
static void MergeArguments(mj::Value& root, const mj::Value& parent) {
    const mj::Value* childArgs = root.find("arguments");
    const mj::Value* childMc   = root.find("minecraftArguments");
    const mj::Value* parentArgs = parent.find("arguments");
    const mj::Value* parentMc   = parent.find("minecraftArguments");

    bool childHasArgs = childArgs && childArgs->type == mj::Value::OBJECT;
    bool parentHasArgs = parentArgs && parentArgs->type == mj::Value::OBJECT;

    // 子版本完全没有参数描述：直接继承父版本。
    if (!childHasArgs && !childMc) {
        if (parentHasArgs) {
            root.obj.push_back(std::make_pair(std::string("arguments"), *parentArgs));
        } else if (parentMc && parentMc->type == mj::Value::STRING) {
            root.obj.push_back(std::make_pair(std::string("minecraftArguments"), *parentMc));
        }
        return;
    }

    // 子版本是 1.12.2 那种完整 minecraftArguments，父版本是 arguments：
    // 转成 arguments.game，保证启动器统一走 arguments 分支，同时保留父版本基础参数。
    if (!childHasArgs && childMc && childMc->type == mj::Value::STRING) {
        if (!parentHasArgs) return;   // 父版本也是 minecraftArguments，子版本通常已完整
        mj::Value args; args.type = mj::Value::OBJECT;
        mj::Value game; game.type = mj::Value::ARRAY;
        AppendMinecraftArguments(game, childMc->str, false);
        mj::Value jvm; jvm.type = mj::Value::ARRAY;
        args.obj.push_back(std::make_pair(std::string("game"), std::move(game)));
        args.obj.push_back(std::make_pair(std::string("jvm"), std::move(jvm)));
        if (const mj::Value* pg = parentArgs->find("game")) {
            AppendArgs(*args.find("game"), *pg, true);
        }
        if (const mj::Value* pj = parentArgs->find("jvm")) {
            AppendArgs(*args.find("jvm"), *pj, true);
        }
        EraseKey(root, "minecraftArguments");
        SetObjectKey(root, "arguments", std::move(args));
        return;
    }

    // 子版本有 arguments。
    mj::Value* args = root.find("arguments");
    if (!args || args->type != mj::Value::OBJECT) {
        mj::Value empty; empty.type = mj::Value::OBJECT;
        SetObjectKey(root, "arguments", std::move(empty));
        args = root.find("arguments");
    }
    mj::Value& game = EnsureArray(*args, "game");
    mj::Value& jvm  = EnsureArray(*args, "jvm");

    // 少数版本同时写了 minecraftArguments 和 arguments，把老式参数并进 game。
    if (childMc && childMc->type == mj::Value::STRING) {
        AppendMinecraftArguments(game, childMc->str, false);
        EraseKey(root, "minecraftArguments");
    }

    if (parentHasArgs) {
        if (const mj::Value* pg = parentArgs->find("game")) AppendArgs(game, *pg, true);
        if (const mj::Value* pj = parentArgs->find("jvm"))  AppendArgs(jvm, *pj, true);
    } else if (parentMc && parentMc->type == mj::Value::STRING) {
        AppendMinecraftArguments(game, parentMc->str, true);
    }
}

// ---------------------------------------------------------------------------
// libraries 合并
// ---------------------------------------------------------------------------
static void MergeLibraries(mj::Value& root, const mj::Value* parentLibs) {
    if (!parentLibs || parentLibs->type != mj::Value::ARRAY) return;
    mj::Value* childLibs = root.find("libraries");
    if (!childLibs || childLibs->type != mj::Value::ARRAY) {
        root.obj.push_back(std::make_pair(std::string("libraries"), *parentLibs));
        return;
    }
    std::set<std::string> names;
    for (size_t i = 0; i < childLibs->arr.size(); ++i) {
        const mj::Value* n = childLibs->arr[i].find("name");
        if (n && n->type == mj::Value::STRING) names.insert(n->str);
    }
    for (size_t i = 0; i < parentLibs->arr.size(); ++i) {
        const mj::Value* n = parentLibs->arr[i].find("name");
        if (n && n->type == mj::Value::STRING && names.count(n->str)) continue;
        childLibs->arr.push_back(parentLibs->arr[i]);
        if (n && n->type == mj::Value::STRING) names.insert(n->str);
    }
}

// ---------------------------------------------------------------------------
// 顶层递归
// ---------------------------------------------------------------------------
static void MergeParentShallow(mj::Value& root, const mj::Value& parent) {
    const char* keys[] = { "mainClass", "assets", "assetIndex", "jar", "downloads", "logging" };
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k) {
        if (!root.find(keys[k])) {
            if (const mj::Value* v = parent.find(keys[k]))
                root.obj.push_back(std::make_pair(std::string(keys[k]), *v));
        }
    }
    // 部分加载器自己写了 downloads（通常只有 server），但不能因此丢掉父版本的 client。
    if (const mj::Value* pd = parent.find("downloads")) {
        mj::Value* cd = root.find("downloads");
        if (cd && cd->type == mj::Value::OBJECT && pd->type == mj::Value::OBJECT) {
            const char* dk[] = { "client", "server", "server_mappings" };
            for (size_t i = 0; i < sizeof(dk) / sizeof(dk[0]); ++i) {
                if (!cd->find(dk[i])) {
                    if (const mj::Value* v = pd->find(dk[i]))
                        cd->obj.push_back(std::make_pair(std::string(dk[i]), *v));
                }
            }
        }
    }
    MergeLibraries(root, parent.find("libraries"));
    MergeArguments(root, parent);
}

static bool MergeVersionJsonRec(mj::Value& root, int depth, bool failOnMissingParent) {
    const mj::Value* in = root.find("inheritsFrom");
    if (!in || in->type != mj::Value::STRING || in->str.empty()) return true;
    if (depth <= 0) {
        LauncherLog_Warn(L"版本继承链超过最大深度，停止合并");
        return !failOnMissingParent;
    }
    std::wstring parentId = U82W(in->str);
    std::wstring parentJson = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + parentId +
                                      L"\\" + parentId + L".json");
    mj::Value parent;
    if (!mj::Parse(W2U8(ReadFileUtf8W(parentJson)), parent)) {
        LauncherLog_Warn(L"父版本 JSON 读取失败: %ls", parentJson.c_str());
        return !failOnMissingParent;
    }
    // 先把父版本自己的 inheritsFrom 链展开，再把完整父版本合进来。
    if (!MergeVersionJsonRec(parent, depth - 1, failOnMissingParent)) {
        if (failOnMissingParent) return false;
    }
    MergeParentShallow(root, parent);
    return true;
}

bool MergeVersionJson(mj::Value& root, const std::wstring& versionId,
                      int maxDepth, bool failOnMissingParent) {
    (void)versionId;
    if (root.type != mj::Value::OBJECT) return false;
    if (maxDepth <= 0) maxDepth = 12;
    return MergeVersionJsonRec(root, maxDepth, failOnMissingParent);
}

// ---------------------------------------------------------------------------
// Maven-only 库
// ---------------------------------------------------------------------------
static std::wstring TrimUrlBase(const std::wstring& s) {
    if (s.empty()) return L"https://libraries.minecraft.net/";
    if (s.back() == L'/') return s;
    return s + L"/";
}

bool MavenLibraryInfo(const mj::Value& lib, std::wstring& relPath,
                      std::wstring& url, std::wstring& sha1, long long& size) {
    relPath.clear(); url.clear(); sha1.clear(); size = -1;

    const mj::Value* nameV = lib.find("name");
    if (!nameV || nameV->type != mj::Value::STRING || nameV->str.empty()) return false;

    std::string name = nameV->str;
    std::string ext = "jar";
    size_t at = name.find('@');
    if (at != std::string::npos) {
        ext = name.substr(at + 1);
        name = name.substr(0, at);
    }

    // group:artifact:version[:classifier]
    std::vector<std::string> parts;
    size_t start = 0;
    for (;;) {
        size_t p = name.find(':', start);
        if (p == std::string::npos) { parts.push_back(name.substr(start)); break; }
        parts.push_back(name.substr(start, p - start));
        start = p + 1;
    }
    if (parts.size() < 3 || parts[0].empty() || parts[1].empty() || parts[2].empty()) return false;

    std::string group = parts[0], artifact = parts[1], version = parts[2];
    std::string classifier;
    if (parts.size() >= 4) classifier = parts[3];
    std::string groupPath = group;
    std::replace(groupPath.begin(), groupPath.end(), '.', '/');

    std::string fileName = artifact + "-" + version;
    if (!classifier.empty()) fileName += "-" + classifier;
    fileName += "." + ext;

    std::string rel = groupPath + "/" + artifact + "/" + version + "/" + fileName;
    relPath = U82W(rel);
    std::replace(relPath.begin(), relPath.end(), L'/', L'\\');

    const mj::Value* urlV = lib.find("url");
    std::wstring base = (urlV && urlV->type == mj::Value::STRING) ? U82W(urlV->str) : L"";
    url = TrimUrlBase(base) + U82W(rel);

    if (const mj::Value* s = lib.find("sha1"))
        if (s->type == mj::Value::STRING) sha1 = U82W(s->str);
    if (const mj::Value* z = lib.find("size"))
        if (z->type == mj::Value::NUMBER) size = (long long)z->n;
    return true;
}
