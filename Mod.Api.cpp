// Mod.Api.cpp
// SimpleCraft Launcher 1.6.0.0 - Modrinth 错误 / 锁 / 缓存 / HTTP
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "Mod.Internal.h"
#include <winhttp.h>
#include <cstdio>
#include <algorithm>
#include <vector>
std::vector<ModrinthProject> g_ModResults;
volatile LONG g_SearchSession = 0;

CRITICAL_SECTION g_modCs;
INIT_ONCE        g_modCsOnce = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK InitModCs(PINIT_ONCE, PVOID, PVOID*) { InitializeCriticalSection(&g_modCs); return TRUE; }
ModLock::ModLock() { InitOnceExecuteOnce(&g_modCsOnce, InitModCs, NULL, NULL); EnterCriticalSection(&g_modCs); }
ModLock::~ModLock() { LeaveCriticalSection(&g_modCs); }

static CRITICAL_SECTION g_modErrCs;
static INIT_ONCE        g_modErrCsOnce = INIT_ONCE_STATIC_INIT;
static std::wstring     g_modError;
static BOOL CALLBACK InitModErrCs(PINIT_ONCE, PVOID, PVOID*) { InitializeCriticalSection(&g_modErrCs); return TRUE; }
struct ModErrLock { ModErrLock() { InitOnceExecuteOnce(&g_modErrCsOnce, InitModErrCs, NULL, NULL); EnterCriticalSection(&g_modErrCs); } ~ModErrLock() { LeaveCriticalSection(&g_modErrCs); } };

void SetModError(const std::wstring& msg) { { ModErrLock lk; g_modError = msg; } LauncherLog_Error(L"%ls", msg.c_str()); }
std::wstring Modrinth_LastError() { ModErrLock lk; return g_modError; }

ModrinthProjectDetail g_ProjectDetail;
volatile LONG g_DetailSession = 0;
CRITICAL_SECTION g_detailCs;
INIT_ONCE        g_detailCsOnce = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK InitDetailCs(PINIT_ONCE, PVOID, PVOID*) { InitializeCriticalSection(&g_detailCs); return TRUE; }
DetailLock::DetailLock() { InitOnceExecuteOnce(&g_detailCsOnce, InitDetailCs, NULL, NULL); EnterCriticalSection(&g_detailCs); }
DetailLock::~DetailLock() { LeaveCriticalSection(&g_detailCs); }

const WCHAR* Modrinth_KindName(int kind) {
    switch (kind) {
        case MK_MOD:          return L"Mod";
        case MK_MODPACK:      return L"整合包";
        case MK_DATAPACK:     return L"数据包";
        case MK_RESOURCEPACK: return L"资源包";
        case MK_SHADER:       return L"光影包";
        default:              return L"内容";
    }
}

const char* KindSlug(int kind) {
    switch (kind) {
        case MK_MOD:          return "mod";
        case MK_MODPACK:      return "modpack";
        case MK_DATAPACK:     return "datapack";
        case MK_RESOURCEPACK: return "resourcepack";
        case MK_SHADER:       return "shader";
        default:              return "mod";
    }
}

bool LoaderRelevant(int kind) { return kind == MK_MOD || kind == MK_MODPACK; }

std::wstring SanitizeFileName(const std::wstring& name) {
    std::wstring out;
    for (size_t i = 0; i < name.size(); ++i) {
        WCHAR c = name[i];
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' || c == L'"' || c == L'<' || c == L'>' || c == L'|') continue;
        out += c;
    }
    while (!out.empty() && (out[0] == L'.' || out[0] == L' ')) out.erase(out.begin());
    return out;
}

static bool ContainsString(const mj::Value* arr, const std::wstring& value) {
    if (!arr || arr->type != mj::Value::ARRAY) return false;
    for (size_t i = 0; i < arr->arr.size(); ++i)
        if (arr->arr[i].type == mj::Value::STRING && U82W(arr->arr[i].str) == value) return true;
    return false;
}

std::wstring JoinCategories(const mj::Value& arr) {
    std::wstring out;
    if (arr.type != mj::Value::ARRAY) return out;
    for (size_t i = 0; i < arr.arr.size(); ++i) {
        if (arr.arr[i].type != mj::Value::STRING) continue;
        if (!out.empty()) out += L", ";
        out += U82W(arr.arr[i].str);
    }
    return out;
}

std::wstring StripMarkdown(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        WCHAR c = s[i];
        if (c == L'<') {
            size_t j = i + 1;
            while (j < s.size() && s[j] != L'>') ++j;
            if (j < s.size()) {
                std::wstring tag = s.substr(i + 1, j - i - 1);
                std::wstring lowerTag = StrLower(tag);
                if (lowerTag == L"br" || lowerTag == L"br/" || lowerTag == L"/p" || lowerTag == L"p" || lowerTag == L"/div" || lowerTag == L"div") out += L'\n';
                i = j; continue;
            }
        }
        if (c == L'#' || c == L'*' || c == L'_' || c == L'`' || c == L'>') continue;
        if (c == L'[' || c == L']') continue;
        if (c == L'(' && i > 0 && s[i - 1] == L']') {
            int depth = 1; ++i;
            while (i < s.size() && depth > 0) { if (s[i] == L'(') ++depth; else if (s[i] == L')') --depth; ++i; }
            continue;
        }
        out += c;
    }
    // 1.6.2.1：CurseForge 的 HTML 简介里常见 &gt; &amp; 这类实体，统一还原
    {
        std::wstring dec;
        dec.reserve(out.size());
        for (size_t i = 0; i < out.size(); ++i) {
            if (out[i] == L'&') {
                size_t semi = out.find(L';', i);
                if (semi != std::wstring::npos && semi - i <= 8) {
                    std::wstring ent = StrLower(out.substr(i + 1, semi - i - 1));
                    WCHAR rep = 0;
                    if (ent == L"amp") rep = L'&';
                    else if (ent == L"lt") rep = L'<';
                    else if (ent == L"gt") rep = L'>';
                    else if (ent == L"quot") rep = L'"';
                    else if (ent == L"apos" || ent == L"#39") rep = L'\'';
                    else if (ent == L"nbsp") rep = L' ';
                    if (rep) { dec += rep; i = semi; continue; }
                    if (!ent.empty() && ent[0] == L'#') {
                        int code = _wtoi(ent.c_str() + 1);
                        if (code > 0 && code < 0x10000) { dec += (WCHAR)code; i = semi; continue; }
                    }
                }
            }
            dec += out[i];
        }
        out.swap(dec);
    }

    std::wstring res;
    bool lastWasNewline = false;
    for (WCHAR c : out) {
        if (c == L'\n') { if (!lastWasNewline) res += L'\n'; lastWasNewline = true; }
        else { if (c != L' ' || !lastWasNewline) res += c; lastWasNewline = false; }
    }
    return res;
}

std::wstring JsonEscape(const std::wstring& s) {
    std::wstring out;
    for (size_t i = 0; i < s.size(); ++i) {
        WCHAR c = s[i];
        switch (c) {
            case L'"':  out += L"\\\""; break;
            case L'\\': out += L"\\\\"; break;
            case L'\n': out += L"\\n"; break;
            case L'\r': out += L"\\r"; break;
            case L'\t': out += L"\\t"; break;
            default:
                if ((unsigned)c < 0x20) { WCHAR buf[8]; FormatBuf(buf, 8, L"\\u%04x", (unsigned)c); out += buf; }
                else out += c;
        }
    }
    return out;
}

std::wstring SearchCachePath(const std::wstring& query, const std::wstring& mcver, const std::wstring& loader, int kind) {
    std::wstring key = query + L"|" + mcver + L"|" + loader + L"|" + std::to_wstring(kind);
    unsigned int h = 2166136261u;
    for (size_t i = 0; i < key.size(); ++i) { h ^= (unsigned int)key[i]; h *= 16777619u; }
    WCHAR name[64]; FormatBuf(name, 64, L"modrinth_%d_%08x.json", kind, h);
    return std::wstring(FOLDER_CACHE) + L"\\" + name;
}

// 1.6.2.2：按来源取缓存路径
std::wstring SearchCachePathFor(int source, const std::wstring& query, const std::wstring& mcver, const std::wstring& loader, int kind) {
    if (source == 1) return CurseForge_CachePath(query, mcver, loader, kind);
    return SearchCachePath(query, mcver, loader, kind);
}

// 1.6.2.2：缓存文件年龄（秒），不存在返回 -1
long long SearchCacheAgeSeconds(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return -1;
    FILETIME nowFt; GetSystemTimeAsFileTime(&nowFt);
    ULARGE_INTEGER now; now.LowPart = nowFt.dwLowDateTime; now.HighPart = nowFt.dwHighDateTime;
    ULARGE_INTEGER wt; wt.LowPart = fad.ftLastWriteTime.dwLowDateTime; wt.HighPart = fad.ftLastWriteTime.dwHighDateTime;
    if (wt.QuadPart > now.QuadPart) return 0;
    return (long long)((now.QuadPart - wt.QuadPart) / 10000000ULL);
}

std::wstring DetailProjCachePath(const std::wstring& projectId) {
    return std::wstring(FOLDER_CACHE) + L"\\modrinth_proj_" + SanitizeFileName(projectId) + L".json";
}
std::wstring DetailVerCachePath(const std::wstring& projectId, const std::wstring& mcver) {
    return std::wstring(FOLDER_CACHE) + L"\\modrinth_ver_" + SanitizeFileName(projectId) + L"_" + SanitizeFileName(mcver) + L".json";
}

// 1.5.6: 原子写辅助
bool WriteFileAtomicMod(const std::wstring& path, const std::string& body) {
    EnsureFolder(FOLDER_CACHE);
    std::wstring tmp = path + L".part";
    FILE* fp = _wfopen(tmp.c_str(), L"wb");
    if (!fp) return false;
    size_t w = body.empty() ? 0 : fwrite(body.data(), 1, body.size(), fp);
    fclose(fp);
    if (w != body.size()) { DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); return false; }
    return true;
}

// 1.6.2.2：搜索缓存永久保留，只在总量过大时按最旧优先清理（默认列表最近用过，不会被删）
static void PruneSearchCacheIfNeeded() {
    const WCHAR* patterns[] = { L"modrinth_*.json", L"curseforge_*.json" };
    unsigned long long total = 0;
    struct Item { std::wstring path; unsigned long long size; unsigned long long ft; };
    std::vector<Item> items;
    for (size_t p = 0; p < sizeof(patterns) / sizeof(patterns[0]); ++p) {
        std::wstring pat = std::wstring(FOLDER_CACHE) + L"\\" + patterns[p];
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pat.c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::wstring name = fd.cFileName;
            // 只清理搜索缓存，详情缓存（modrinth_proj_/ver_、curseforge_proj_）不动
            if (name.find(L"_proj_") != std::wstring::npos || name.find(L"_ver_") != std::wstring::npos) continue;
            ULARGE_INTEGER sz; sz.LowPart = fd.nFileSizeLow; sz.HighPart = fd.nFileSizeHigh;
            ULARGE_INTEGER ft; ft.LowPart = fd.ftLastWriteTime.dwLowDateTime; ft.HighPart = fd.ftLastWriteTime.dwHighDateTime;
            Item it; it.path = std::wstring(FOLDER_CACHE) + L"\\" + name; it.size = sz.QuadPart; it.ft = ft.QuadPart;
            total += it.size;
            items.push_back(it);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    const unsigned long long LIMIT = 400ULL * 1024 * 1024;
    if (total <= LIMIT) return;
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.ft < b.ft; });
    for (size_t i = 0; i < items.size() && total > LIMIT - 100ULL * 1024 * 1024; ++i) {
        SetFileAttributesW(items[i].path.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (DeleteFileW(items[i].path.c_str())) total -= items[i].size;
    }
}

bool WriteSearchCache(const std::wstring& path, const std::vector<ModrinthProject>& list) {
    EnsureFolder(FOLDER_CACHE);
    std::wstring w = L"{\"items\":[";
    for (size_t i = 0; i < list.size(); ++i) {
        if (i) w += L",";
        w += L"{\"id\":\"" + JsonEscape(list[i].id) + L"\"";
        w += L",\"slug\":\"" + JsonEscape(list[i].slug) + L"\"";
        w += L",\"title\":\"" + JsonEscape(list[i].title) + L"\"";
        w += L",\"description\":\"" + JsonEscape(list[i].description) + L"\"";
        w += L",\"author\":\"" + JsonEscape(list[i].author) + L"\"";
        w += L",\"iconUrl\":\"" + JsonEscape(list[i].iconUrl) + L"\"";
        w += L",\"projectType\":\"" + JsonEscape(list[i].projectType) + L"\"";
        w += L",\"categories\":\"" + JsonEscape(list[i].categories) + L"\"";
        w += L",\"downloads\":" + std::to_wstring(list[i].downloads);
        w += L",\"follows\":" + std::to_wstring(list[i].follows) + L"}";
    }
    w += L"]}";
    std::string u = W2U8(w);
    std::wstring tmp = path + L".part";
    FILE* fp = _wfopen(tmp.c_str(), L"wb");
    if (!fp) return false;
    size_t written = fwrite(u.data(), 1, u.size(), fp);
    fclose(fp);
    if (written != u.size()) { DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); return false; }
    PruneSearchCacheIfNeeded();
    return true;
}

bool ReadSearchCache(const std::wstring& path, std::vector<ModrinthProject>& out) {
    out.clear();
    if (!FileExists(path)) return false;
    std::wstring w = ReadFileUtf8W(path);
    if (w.empty()) return false;
    mj::Value root;
    if (!mj::Parse(W2U8(w), root)) return false;
    const mj::Value* items = root.find("items");
    if (!items || items->type != mj::Value::ARRAY) return false;
    out.reserve(items->arr.size());
    for (size_t i = 0; i < items->arr.size(); ++i) {
        const mj::Value& it = items->arr[i]; ModrinthProject p; const mj::Value* v;
        if ((v = it.find("id")) && v->type == mj::Value::STRING) p.id = U82W(v->str);
        if ((v = it.find("slug")) && v->type == mj::Value::STRING) p.slug = U82W(v->str);
        if ((v = it.find("title")) && v->type == mj::Value::STRING) p.title = U82W(v->str);
        if ((v = it.find("description")) && v->type == mj::Value::STRING) p.description = U82W(v->str);
        if ((v = it.find("author")) && v->type == mj::Value::STRING) p.author = U82W(v->str);
        if ((v = it.find("iconUrl")) && v->type == mj::Value::STRING) p.iconUrl = U82W(v->str);
        if ((v = it.find("projectType")) && v->type == mj::Value::STRING) p.projectType = U82W(v->str);
        if ((v = it.find("categories")) && v->type == mj::Value::STRING) p.categories = U82W(v->str);
        if ((v = it.find("downloads")) && v->type == mj::Value::NUMBER) p.downloads = (int)v->n;
        if ((v = it.find("follows")) && v->type == mj::Value::NUMBER) p.follows = (int)v->n;
        if (p.id.empty()) continue;
        out.push_back(p);
    }
    return !out.empty();
}

void Modrinth_ClearCache() {
    // 1.5.6: 只清搜索缓存 modrinth_<kind>_<hash>.json，保留详情缓存
    const WCHAR* patterns[] = {
        L"modrinth_0_*.json", L"modrinth_1_*.json", L"modrinth_2_*.json",
        L"modrinth_3_*.json", L"modrinth_4_*.json"
    };
    int n = 0;
    for (size_t p = 0; p < sizeof(patterns) / sizeof(patterns[0]); ++p) {
        std::wstring pat = std::wstring(FOLDER_CACHE) + L"\\" + patterns[p];
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pat.c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::wstring path = std::wstring(FOLDER_CACHE) + L"\\" + fd.cFileName;
            SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
            if (DeleteFileW(path.c_str())) ++n;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (n > 0) LauncherLog_Info(L"已清理 %d 个 Modrinth 搜索缓存文件", n);
}

ModrinthProject ParseSearchHit(const mj::Value& it) {
    ModrinthProject prj;
    const mj::Value* id = it.find("project_id");
    const mj::Value* slug = it.find("slug");
    const mj::Value* title = it.find("title");
    const mj::Value* desc = it.find("description");
    const mj::Value* author = it.find("author");
    const mj::Value* dl = it.find("downloads");
    const mj::Value* fl = it.find("follows");
    const mj::Value* icon = it.find("icon_url");
    const mj::Value* type = it.find("project_type");
    const mj::Value* cats = it.find("categories");
    if (id && id->type == mj::Value::STRING) prj.id = U82W(id->str);
    if (slug && slug->type == mj::Value::STRING) prj.slug = U82W(slug->str);
    if (title && title->type == mj::Value::STRING) prj.title = U82W(title->str);
    if (desc && desc->type == mj::Value::STRING) prj.description = U82W(desc->str);
    if (author && author->type == mj::Value::STRING) prj.author = U82W(author->str);
    if (icon && icon->type == mj::Value::STRING) prj.iconUrl = U82W(icon->str);
    if (type && type->type == mj::Value::STRING) prj.projectType = U82W(type->str);
    if (cats) prj.categories = JoinCategories(*cats);
    prj.downloads = (dl && dl->type == mj::Value::NUMBER) ? (int)dl->n : 0;
    prj.follows = (fl && fl->type == mj::Value::NUMBER) ? (int)fl->n : 0;
    return prj;
}

std::wstring ModrinthApi(const std::wstring& path) {
    if (g_Settings.communitySource == DSM_BMCLAPI)
        return L"https://mod.mcimirror.top/modrinth" + path;
    return L"https://api.modrinth.com" + path;
}
std::wstring ModrinthCdn(const std::wstring& url) {
    if (g_Settings.communitySource == DSM_BMCLAPI) {
        std::wstring u = url;
        size_t p = u.find(L"cdn.modrinth.com");
        if (p != std::wstring::npos) u.replace(p, 16, L"mod.mcimirror.top");  // "cdn.modrinth.com" 共 16 个字符
        return u;
    }
    return url;
}

// 1.5.7.3：社区接口先走设置里选的源；镜像失败自动回落官方 API。
// 之前只要镜像域名解析不了/502，整个社区页就报“获取失败”，而此时浏览器打开官方接口是正常的。
// ---------------------------------------------------------------------------
// 1.6.2.1：并发抓取多页（列表全量加载用）
// 多个 worker 线程从计数器里领任务；任一页失败不影响其它页。
// ---------------------------------------------------------------------------
struct PageTask { std::wstring path; std::string body; bool ok; };

struct PageWorkerCtx {
    std::vector<PageTask>* tasks;
    volatile LONG* next;
    volatile LONG* session;
    LONG mySession;
};

static DWORD WINAPI PageWorker(LPVOID p) {
    DownloaderThreadScope scope;
    PageWorkerCtx* ctx = (PageWorkerCtx*)p;
    for (;;) {
        LONG i = InterlockedIncrement(ctx->next) - 1;
        if (i >= (LONG)ctx->tasks->size()) break;
        if (*ctx->session != ctx->mySession) break;
        PageTask& t = (*ctx->tasks)[(size_t)i];
        t.ok = Downloader_HttpGet(t.path, t.body) && !t.body.empty();
    }
    return 0;
}

void FetchPagesParallel(std::vector<std::wstring>& paths, int threads,
                        std::vector<std::string>& bodies, std::vector<char>& okFlags,
                        volatile LONG* session, LONG mySession) {
    bodies.assign(paths.size(), std::string());
    okFlags.assign(paths.size(), 0);
    if (paths.empty()) return;

    std::vector<PageTask> tasks(paths.size());
    for (size_t i = 0; i < paths.size(); ++i) { tasks[i].path = paths[i]; tasks[i].ok = false; }

    if (threads < 1) threads = 1;
    if (threads > 8) threads = 8;
    if ((int)paths.size() < threads) threads = (int)paths.size();

    volatile LONG next = 0;
    PageWorkerCtx ctx;
    ctx.tasks = &tasks; ctx.next = &next; ctx.session = session; ctx.mySession = mySession;

    std::vector<HANDLE> hs;
    for (int i = 0; i < threads; ++i) {
        HANDLE h = CreateThread(NULL, 0, PageWorker, &ctx, 0, NULL);
        if (h) hs.push_back(h);
    }
    if (hs.empty()) {   // 线程创建失败就退化成串行
        for (size_t i = 0; i < tasks.size(); ++i)
            tasks[i].ok = Downloader_HttpGet(tasks[i].path, tasks[i].body) && !tasks[i].body.empty();
    } else {
        WaitForMultipleObjects((DWORD)hs.size(), hs.data(), TRUE, INFINITE);
        for (size_t i = 0; i < hs.size(); ++i) CloseHandle(hs[i]);
    }
    for (size_t i = 0; i < tasks.size(); ++i) {
        bodies[i].swap(tasks[i].body);
        okFlags[i] = tasks[i].ok ? 1 : 0;
    }
}

bool ModrinthHttpGet(const std::wstring& path, std::string& body) {
    body.clear();
    if (g_Settings.communitySource == DSM_BMCLAPI) {
        if (Downloader_HttpGet(ModrinthApi(path), body) && !body.empty()) return true;
        LauncherLog_Warn(L"社区镜像请求失败(%ls)，改用官方 API 重试", Downloader_LastError().c_str());
        body.clear();
        if (Downloader_HttpGet(L"https://api.modrinth.com" + path, body) && !body.empty()) {
            LauncherLog_Info(L"官方 API 请求成功，已自动绕过镜像");
            return true;
        }
        return false;
    }
    return Downloader_HttpGet(L"https://api.modrinth.com" + path, body) && !body.empty();
}

