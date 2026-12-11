// Mod.Internal.h
// SimpleCraft Launcher 1.6.0.0 - Modrinth 模块内部共享声明
#pragma once
#include "Launcher.Common.h"
#include "Check.Json.h"

extern std::vector<ModrinthProject> g_ModResults;
extern volatile LONG g_SearchSession;
extern ModrinthProjectDetail g_ProjectDetail;
extern volatile LONG g_DetailSession;
extern CRITICAL_SECTION g_modCs;
extern INIT_ONCE        g_modCsOnce;
extern CRITICAL_SECTION g_detailCs;
extern INIT_ONCE        g_detailCsOnce;

struct ModLock { ModLock(); ~ModLock(); };
struct DetailLock { DetailLock(); ~DetailLock(); };

void SetModError(const std::wstring& msg);
const char* KindSlug(int kind);
bool LoaderRelevant(int kind);
std::wstring SanitizeFileName(const std::wstring& name);
std::wstring StripMarkdown(const std::wstring& s);
std::wstring JsonEscape(const std::wstring& s);
std::wstring JoinCategories(const mj::Value& arr);
std::wstring SearchCachePath(const std::wstring& query, const std::wstring& mcver, const std::wstring& loader, int kind);
std::wstring DetailProjCachePath(const std::wstring& projectId);
std::wstring DetailVerCachePath(const std::wstring& projectId, const std::wstring& mcver);
bool WriteFileAtomicMod(const std::wstring& path, const std::string& body);
bool WriteSearchCache(const std::wstring& path, const std::vector<ModrinthProject>& list);
bool ReadSearchCache(const std::wstring& path, std::vector<ModrinthProject>& out);
long long SearchCacheAgeSeconds(const std::wstring& path);
std::wstring SearchCachePathFor(int source, const std::wstring& query, const std::wstring& mcver, const std::wstring& loader, int kind);
std::wstring CurseForge_CachePath(const std::wstring& query, const std::wstring& mcver, const std::wstring& loader, int kind);
// 1.6.2.2：启动时后台预载社区列表（只预热默认分类）
void Mod_PreloadAsync();
extern volatile LONG g_PreloadState;   // 0=未开始 1=进行中 2=完成
extern volatile LONG g_QuietSearch;
extern volatile LONG g_SearchBusy;
extern std::wstring   g_SearchBusyKey;    // 预载期间不刷新状态栏/错误提示
ModrinthProject ParseSearchHit(const mj::Value& it);
std::wstring ModrinthApi(const std::wstring& path);
std::wstring ModrinthCdn(const std::wstring& url);
bool ModrinthHttpGet(const std::wstring& path, std::string& body);
// 1.6.2.1：并发抓取多页
void FetchPagesParallel(std::vector<std::wstring>& paths, int threads,
                        std::vector<std::string>& bodies, std::vector<char>& okFlags,
                        volatile LONG* session, LONG mySession);
