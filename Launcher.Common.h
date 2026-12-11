// Launcher.Common.h
// SimpleCraft Launcher 1.6.1.0 - common definitions
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include <map>

#define MAIN_CLASS_NAME    L"SimpleCraftMainWindow"
#define MAIN_WIDTH     960
#define MAIN_HEIGHT    680

#define LAUNCHER_NAME      L"SimpleCraft Launcher"
#define LAUNCHER_VERSION   L"1.6.4.1"
#define LAUNCHER_AUTHOR    L"©伊利亚斯小盆友 2026"

#define FOLDER_LAUNCHER      L"Launcher"
#define FOLDER_LOG           L"Launcher\\log"
#define FOLDER_LIB           L"Launcher\\lib"
#define FOLDER_CACHE         L"Launcher\\cache"
#define FOLDER_MINECRAFT     L"Minecraft"
#define FOLDER_VERSIONS      L"Minecraft\\versions"
#define FOLDER_LIBRARIES     L"Minecraft\\libraries"
#define FOLDER_ASSETS        L"Minecraft\\assets"
#define FOLDER_MODS          L"Minecraft\\mods"
#define FOLDER_MODPACKS      L"Minecraft\\modpacks"
#define FOLDER_RESOURCEPACKS L"Minecraft\\resourcepacks"
#define FOLDER_SHADERPACKS   L"Minecraft\\shaderpacks"
#define FOLDER_SAVES         L"Minecraft\\saves"
#define FOLDER_CRASH_REPORTS L"Minecraft\\crash-reports"
#define FOLDER_RESOURCES     L"Minecraft\\resources"
#define FOLDER_SKINS         L"Launcher\\skins"
#define FILE_SETTINGS        L"Launcher\\Settings.ini"
#define FILE_LATEST_LAUNCH   L"Launcher\\LatestLaunch.bat"
#define FILE_MINECRAFT_LOG   L"Minecraft\\logs\\latest.log"

#define STATUS_MAX_LEN 256
#define TOAST_MAX_LEN  512
#define NAVBAR_HEIGHT  50

#define DOWNLOAD_THREADS_DEFAULT 64
#define DOWNLOAD_THREADS_MAX     256

#define WM_APP_INIT_DONE         (WM_APP + 100)
#define WM_APP_VERSIONS_READY    (WM_APP + 101)
#define WM_APP_PROGRESS_UPDATE   (WM_APP + 102)
#define WM_APP_PROGRESS_FINISH   (WM_APP + 103)
#define WM_APP_GAME_LAUNCHED     (WM_APP + 104)
#define WM_APP_GAME_CRASHED      (WM_APP + 105)
#define WM_APP_LAUNCH_FAILED     (WM_APP + 106)
#define WM_APP_SEARCH_DONE       (WM_APP + 107)
#define WM_APP_SEARCH_PARTIAL    (WM_APP + 157)   // 1.6.2.1：首页结果先上榜，后续分页继续并发加载
#define WM_APP_INSTALL_DONE      (WM_APP + 108)
#define WM_APP_STATUS            (WM_APP + 109)
#define WM_APP_FETCH_DONE        (WM_APP + 110)
#define WM_APP_GAME_WINDOW_READY (WM_APP + 111)
#define WM_APP_GAME_NO_WINDOW    (WM_APP + 112)
#define WM_APP_SEARCH_PAGE       (WM_APP + 113)
#define WM_APP_MOD_DETAIL_READY  (WM_APP + 114)
#define WM_APP_VERIFY_DONE       (WM_APP + 115)
#define WM_APP_NEWS_READY        (WM_APP + 116)   // 1.5.8.0：主页资讯加载完成
#define WM_APP_JAVA_SCAN_DONE    (WM_APP + 117)   // 1.6.0.1：Java 扫描完成
#define WM_APP_AUTH_DONE         (WM_APP + 119)   // 1.6.0.1：微软登录结束
#define WM_APP_AUTH_RESTORED     (WM_APP + 120)   // 1.6.0.1：启动时恢复正版登录

#define FETCH_FORGE     1
#define FETCH_FABRIC    2
#define FETCH_NEOFORGE  3
#define FETCH_OPTIFINE  4

#define INSTALL_MSG_FAIL          0
#define INSTALL_MSG_OK            1
#define INSTALL_MSG_MOD_OK        0x100
#define INSTALL_MSG_MOD_FAIL      0x200

#define PAGE_LAUNCH            0
#define PAGE_DOWNLOAD          1
#define PAGE_OPTIONS           2
#define PAGE_PROGRESS          3
#define PAGE_DETAIL            4
#define PAGE_VERSION_SELECT    5
#define PAGE_VERSION_SETTINGS  6
#define PAGE_MOD_DETAIL        7
#define PAGE_MORE              8   // 1.5.8.0：更多（帮助 / 关于）

#define DL_TAB_VANILLA  0
#define DL_TAB_MOD      1
#define DL_TAB_MODPACK  2
#define DL_TAB_DATA     3
#define DL_TAB_RES      4
#define DL_TAB_SHADER   5
#define DL_TAB_COUNT    6

#define MORE_TAB_HELP   0
#define MORE_TAB_ABOUT  1
#define MORE_TAB_COUNT  2
#define HOME_HELP_COUNT 6

enum VersionCategory { VC_VANILLA = 0, VC_FORGE, VC_FABRIC, VC_NEOFORGE, VC_OPTIFINE, VC_COUNT };
enum ModrinthKind { MK_MOD = 0, MK_MODPACK, MK_DATAPACK, MK_RESOURCEPACK, MK_SHADER, MK_COUNT };

#define PL_NONE      0
#define PL_FORGE     1
#define PL_FABRIC    2
#define PL_NEOFORGE  3
#define PL_OPTIFINE  4

struct AppContext {
    HINSTANCE        hInstance;
    HWND             hMain;
    BOOL             bInitSuccess;
    CRITICAL_SECTION cs;
    WCHAR            szStatus[STATUS_MAX_LEN];
    WCHAR            szToast[TOAST_MAX_LEN];
};
extern AppContext g_App;

enum VersionIsolationMode   { VIM_ALL = 0, VIM_NONE = 1 };
enum LauncherVisibilityMode { LVM_MINIMIZE = 0, LVM_CLOSE = 1, LVM_UNCHANGED = 2 };
enum DownloadSourceMode     { DSM_AUTO = 0, DSM_OFFICIAL = 1, DSM_BMCLAPI = 2 };
enum JavaPriority           { JP_LOW = 0, JP_BELOW = 1, JP_NORMAL = 2, JP_ABOVE = 3, JP_HIGH = 4 };

struct LauncherSettings {
    std::wstring playerName;
    std::wstring javaPath;
    std::wstring java8Path;
    std::wstring java17Path;
    std::wstring java21Path;
    int          memoryMB;
    int          versionIsolation;
    int          launcherVisibility;
    std::wstring jvmArgs;
    int          javaPriority;
    int          downloadSource;
    int          communitySource;
    std::wstring selectedVersion;
    int          downloadThreads;
    int          homeNewsMode;      // 1.5.8.0：主页右侧 0=空白 1=资讯
    // 1.6.2.0：皮肤与显示
    int          skinMode;          // 0=默认皮肤 1=自定义皮肤
    std::wstring skinName;          // 当前自定义皮肤名（不含扩展名）
    std::vector<std::wstring> skinList;   // launcher\skins 下的皮肤
    int          gameWidth;         // 游戏窗口宽度
    int          gameHeight;        // 游戏窗口高度
    int          gameFullscreen;    // 0=窗口化 1=全屏
    // 1.6.2.1：社区内容来源 0=Modrinth 1=CurseForge
    int          modSource;
    // 1.6.4.0：启动器左下角自定义信息
    std::wstring customInfo;
};
extern LauncherSettings g_Settings;
extern std::wstring g_LastLaunchedVersion;

void         Settings_Load();
void         Settings_Save();
void         Settings_ResetDefaults();
void         Settings_EnsureUnicode();
// 1.6.2.0：皮肤文件管理与游戏内皮肤资源包
std::wstring Skin_PathOf(const std::wstring& name);
bool         Skin_ScanList(std::vector<std::wstring>& out);
bool         Skin_Import(const std::wstring& srcFile, std::wstring& outName, std::wstring& err);
bool         Skin_ApplyToGame(const std::wstring& gameDir, const std::wstring& mcVersion, const std::wstring& clientJar, std::wstring& info);
// 1.6.2.5：1.6 以前版本的皮肤覆盖 jar，Game.Launch 需要把它排在 client.jar 之前
extern std::wstring g_SkinExtraJar;
// 1.6.2.6：当前实际使用的 Java 是否为 32 位（影响 natives 选择）
extern bool g_Java32;
std::wstring UrlToSource(const std::wstring& url);
std::wstring UrlToMirror(const std::wstring& url);
std::wstring UrlToFallback(const std::wstring& url);
std::wstring UrlToAssetSource(const std::wstring& url);
bool         IsValidPlayerName(const std::wstring& name);

struct McVersion { std::wstring id, type, url, releaseTime; bool downloaded; };
struct ForgeEntry { std::wstring mcid, forgever, type; };
struct FabricEntry { std::wstring mcid, loaderver; bool stable; };
struct NeoForgeEntry { std::wstring mcid, neover, type; };
struct OptiFineEntry { std::wstring mcid, ofver, type, filename, patch; };

int          VersionCategoryOf(const std::wstring& id);
const WCHAR* VersionCategoryName(int cat);
void         CollectVersionsByCategory(int cat, const std::vector<std::wstring>& all, std::vector<std::wstring>& out);

enum ProgressMode { PM_DOWNLOAD = 0, PM_LAUNCH = 1, PM_INSTALL = 2, PM_MOD_DOWNLOAD = 3 };
// 1.6.4.0：进度页由固定 5 阶段改为按实际流程展开。
// 原版：json -> 支持库 -> 资源 -> 安装游戏
// 加载器：原版三阶段 -> 主文件 -> 分析支持库 -> 下载支持库 -> 安装加载器 -> 安装游戏 -> 游戏支持库
// 整合包 / Mod / 资源包：下载文件 -> 准备安装
enum ProgressStage {
    STAGE_JAVA = 0,
    STAGE_VERSION_JSON,
    STAGE_VERSION_LIBS,
    STAGE_ASSETS,
    STAGE_LOADER_MAIN,
    STAGE_LOADER_ANALYZE,
    STAGE_LOADER_LIBS,
    STAGE_LOADER_INSTALL,
    STAGE_GAME_INSTALL,
    STAGE_GAME_LIBS,
    STAGE_LAUNCH,
    STAGE_MOD_FILE,
    STAGE_MOD_PREPARE,
    STAGE_COUNT
};
#define MAX_PROGRESS_ROWS 12
enum StageStatus { SS_PENDING = 0, SS_RUNNING, SS_DONE, SS_FAILED, SS_SKIPPED };

struct ProgressContext {
    CRITICAL_SECTION cs;
    BOOL active, finished, result, cancelRequested;
    int  mode, curStage, percent;
    int  stageStatus[STAGE_COUNT];
    WCHAR taskText[512];
};
extern ProgressContext g_Progress;

struct ProgressSnapshot {
    BOOL active, finished, result, cancelRequested;
    int  mode, curStage, percent;
    int  stageStatus[STAGE_COUNT];
    WCHAR taskText[512];
};
void         Progress_GetSnapshot(ProgressSnapshot& out);
void         Progress_Begin(int mode);
void         Progress_SetStage(int stage);
void         Progress_SkipStage(int stage);
void         Progress_SetPercent(int percent);
void         Progress_SetTask(const WCHAR* text);
void         Progress_Finish(BOOL success);
void         Progress_NotifyUI();
BOOL         Progress_IsActive();
void         Progress_RequestCancel();
BOOL         Progress_IsCancelled();

bool LauncherLog_Init();
void LauncherLog_Close();
void LauncherLog_Info (const WCHAR* fmt, ...);
void LauncherLog_Warn (const WCHAR* fmt, ...);
void LauncherLog_Error(const WCHAR* fmt, ...);
// 1.6.3.0：仿照 PCL 日志，按模块记录；模块名会出现在每行 [模块] 中。
void LauncherLog_InfoM (const WCHAR* module, const WCHAR* fmt, ...);
void LauncherLog_WarnM (const WCHAR* module, const WCHAR* fmt, ...);
void LauncherLog_ErrorM(const WCHAR* module, const WCHAR* fmt, ...);
std::wstring LauncherLog_GetPath();
std::wstring LauncherLog_GetGameConsolePath();
void LauncherLog_ShowError(const WCHAR* title, const WCHAR* msg);
void MinecraftLog_ShowCrashWindow(DWORD exitCode);
// 1.6.2.1：是否有真实崩溃证据（崩溃报告/日志崩溃头），用于区分“玩家关窗”和“真崩溃”
bool MinecraftLog_HasCrashEvidence(DWORD withinSeconds);
void MinecraftLog_ShowLaunchError(DWORD errCode, const std::wstring& detail);

bool         EnsureFolder(const std::wstring& path);
bool         EnsureFile(const std::wstring& path, const std::wstring& content);
bool         InitLauncherEnvironment();
bool         CheckLauncherFiles();
bool         CheckMinecraftFiles();
void         EnsureLauncherProfiles(const std::wstring& mcver);
std::wstring GetExeDir();
std::wstring AbsPath(const std::wstring& path);
void         System_MigrateLegacyFolders();
std::wstring PathJoin(const std::wstring& a, const std::wstring& b);
std::wstring FileNameOf(const std::wstring& path);
std::wstring StrLower(const std::wstring& s);
std::wstring Format(const WCHAR* fmt, ...);
void         FormatBuf(WCHAR* buf, size_t cch, const WCHAR* fmt, ...);
std::wstring UrlEncode(const std::wstring& text);
std::wstring ExtractMcVersion(const std::wstring& id);
bool         FileExists(const std::wstring& path);
bool         DirExists(const std::wstring& path);
long long    FileSizeOf(const std::wstring& path);
std::wstring FormatSize(long long bytes);
void         ScanInstalledVersions(std::vector<std::wstring>& out);
void         ScanWorlds(std::vector<std::wstring>& out);

bool Zip_ExtractTo(const std::wstring& zipPath, const std::wstring& destDir, bool overwrite);
bool System_IsWin7OrGreater();
bool System_IsWin10OrGreater();
bool System_IsWin7();
bool System_Is64BitOS();
bool System_CanWriteExeDir();

bool Downloader_Init();
bool Downloader_HttpGet(const std::wstring& url, std::string& out);
bool Downloader_HttpGetToFile(const std::wstring& url, const std::wstring& file, const std::wstring& sha1 = L"", long long size = -1);
bool Downloader_HttpGetToFileWithProgress(const std::wstring& url, const std::wstring& file, int pctStart, int pctEnd, const std::wstring& sha1 = L"", long long size = -1);

// 1.5.7.2 并发下载能力检测与分片下载
struct DownloadCapability {
    int        logicalCpus;      // 逻辑处理器数
    int        physicalCpus;     // 物理核心数
    long long  availMemMB;       // 可用物理内存（MB），-1 表示取不到
    int        suggestedThreads; // 建议线程数（1 表示只能单线程）
    BOOL       multiSupported;   // 系统是否支持多线程下载
    std::wstring reason;         // 判定说明，可直接写日志
};
DownloadCapability Downloader_GetCapability();
int  Downloader_GetDownloadThreads();
bool Downloader_HttpGetToFileMulti(const std::wstring& url, const std::wstring& file, int pctStart, int pctEnd, const std::wstring& sha1 = L"", long long size = -1);
bool Downloader_VerifyFile(const std::wstring& path, const std::wstring& sha1, long long size);
std::wstring Downloader_LastError();
void Downloader_CleanupThread();
// 1.6.4.0：WaitForMultipleObjects 单次最多 64 个句柄；线程上限提升到 256 后必须分批等待。
void Downloader_WaitAllHandles(const std::vector<HANDLE>& handles);

struct DownloaderThreadScope { ~DownloaderThreadScope() { Downloader_CleanupThread(); } };

void Downloader_FetchVersionManifestAsync();
void Downloader_GetVersionsCopy(std::vector<McVersion>& out);
std::wstring Downloader_GetVersionUrl(const std::wstring& id);
bool Downloader_DeleteVersion(const std::wstring& id);
bool Downloader_IsVersionDownloaded(const std::wstring& id);
bool Downloader_IsVersionComplete(const std::wstring& id);
bool Downloader_EnsureVersionFilesSync(const std::wstring& id, const std::wstring& fallbackUrl,
                                       int libStage = STAGE_VERSION_LIBS, bool showJsonStage = true);
bool Downloader_EnsureAssetsSync(const std::wstring& id, bool verify);
bool Downloader_VerifyInstalledVersion(const std::wstring& id, std::wstring& report);

void Downloader_FetchForgeListAsync(const std::wstring& mcver);
void Downloader_GetForgeListCopy(std::vector<ForgeEntry>& out);
bool Downloader_GetForgeRecommendation(const std::wstring& mcver, std::wstring& ver, std::wstring& type);
bool Downloader_IsForgeInstalled(const std::wstring& mcver, const std::wstring& forgever);
bool Downloader_HasForgeInstalled(const std::wstring& mcver);
bool Downloader_InstallForge(const std::wstring& mcver, const std::wstring& forgever);

void Downloader_FetchFabricListAsync(const std::wstring& mcver);
void Downloader_GetFabricListCopy(std::vector<FabricEntry>& out);
bool Downloader_GetFabricRecommendation(const std::wstring& mcver, std::wstring& ver);
bool Downloader_IsFabricInstalled(const std::wstring& mcver, const std::wstring& loaderver);
bool Downloader_HasFabricInstalled(const std::wstring& mcver);
bool Downloader_InstallFabric(const std::wstring& mcver, const std::wstring& loaderver);

void Downloader_FetchNeoForgeListAsync(const std::wstring& mcver);
void Downloader_GetNeoForgeListCopy(std::vector<NeoForgeEntry>& out);
bool Downloader_GetNeoForgeRecommendation(const std::wstring& mcver, std::wstring& ver);
bool Downloader_IsNeoForgeInstalled(const std::wstring& neover);
bool Downloader_HasNeoForgeInstalled(const std::wstring& mcver);
bool Downloader_InstallNeoForge(const std::wstring& mcver, const std::wstring& neover);

void Downloader_FetchOptiFineListAsync(const std::wstring& mcver);
void Downloader_GetOptiFineListCopy(std::vector<OptiFineEntry>& out);
bool Downloader_GetOptiFineRecommendation(const std::wstring& mcver, std::wstring& ver);
bool Downloader_IsOptiFineInstalled(const std::wstring& mcver, const std::wstring& ofver);
bool Downloader_HasOptiFineInstalled(const std::wstring& mcver);
bool Downloader_InstallOptiFine(const std::wstring& mcver, const std::wstring& ofver);

std::wstring Java_GetOrDownload(const std::wstring& mcVersion);
std::vector<std::wstring> Java_FindAll();
int          Java_RequiredMajor(const std::wstring& mcVersion);
BOOL         Java_IsMajor(const std::wstring& exe, int major);
BOOL         Java_IsAtLeast(const std::wstring& exe, int minMajor);
bool         Java_Is32Bit(const std::wstring& exe);   // 1.6.0.1：PE 头判断 32/64 位

// 1.6.0.1：Java 列表（后台扫描，供设置页折叠列表使用）
struct JavaInfo { std::wstring path; int major; };
void         Java_ScanAsync(HWND notify);
void         Java_GetCachedInfos(std::vector<JavaInfo>& out);
bool         Java_IsScanning();


bool Game_PrepareAndLaunch(const std::wstring& id, const std::wstring& url, bool isLaunchMode);
bool Game_ExportLaunchScript(const std::wstring& versionId, const std::wstring& javaExe);
bool Game_LaunchWithJava(const std::wstring& versionId, const std::wstring& javaExe);

struct ModrinthProject {
    std::wstring id, slug, title, description, author, iconUrl, projectType;
    std::wstring categories;
    int downloads;
    int follows;
    int source = 0;      // 1.6.2.1：0=Modrinth 1=CurseForge
};

struct ModrinthVersionInfo {
    std::wstring id, versionNumber, gameVersions, loaders;
    std::wstring downloadUrl, filename, sha1;
    long long    size = -1;
};

struct ModrinthProjectDetail {
    std::wstring id, slug, title, description, body;
    std::wstring categories, projectType;
    int downloads = 0;
    int follows = 0;
    ModrinthVersionInfo forgeLatest, fabricLatest, neoforgeLatest, optiFineLatest;
    bool hasForge = false, hasFabric = false, hasNeoForge = false, hasOptiFine = false;
    bool genericMode = false;
    int  source = 0;     // 1.6.2.1：0=Modrinth 1=CurseForge
    std::wstring webUrl; // 详情页“在浏览器打开”的地址
};

void Modrinth_SearchAsync(const std::wstring& query, const std::wstring& mcVersion, int kind, const std::wstring& loader, HWND hNotify, bool force = false);
// 1.6.2.1：CurseForge（经 MCIM 镜像的官方 v1 接口）
bool CurseForge_HttpGet(const std::wstring& path, std::string& body);
void CurseForge_SearchAsync(const std::wstring& query, const std::wstring& mcVersion, int kind, const std::wstring& loader, HWND hNotify, bool force = false);
void Modrinth_GetSearchResults(std::vector<ModrinthProject>& out);
void Modrinth_FetchProjectDetailAsync(const std::wstring& projectId, const std::wstring& mcVersion, HWND hNotify, int source = 0, int kind = 0);
void CurseForge_FetchProjectDetailAsync(const std::wstring& modId, const std::wstring& mcVersion, int kind, HWND hNotify);
void Modrinth_GetProjectDetail(ModrinthProjectDetail& out);

bool Modrinth_DownloadFileAsync(const std::wstring& downloadUrl, const std::wstring& filename, const std::wstring& sha1, long long size, int kind, const std::wstring& worldDir, const std::wstring& gameRoot, HWND hNotify, const std::wstring& renameTo = L"");
std::wstring Modrinth_LastError();
const WCHAR* Modrinth_KindName(int kind);
void Modrinth_ClearCache();

ATOM UIRegisterMainClass(HINSTANCE hInstance);
HWND UICreateMainWindow(HINSTANCE hInstance);
void UI_SetStatus(const WCHAR* fmt, ...);
std::wstring UI_GetStatus();

std::string  W2U8(const std::wstring& w);
std::wstring U82W(const std::string& s);
std::wstring ReadFileUtf8W(const std::wstring& path);
bool         ReplaceVarsInPlace(std::wstring& s, const std::map<std::wstring, std::wstring>& vars);

namespace mj { struct Value; }
struct RuleContext { bool demo, customResolution, quickPlay; RuleContext() : demo(false), customResolution(false), quickPlay(false) {} };
bool RulesAllow(const mj::Value& item, const RuleContext& ctx);
bool LibRulesAllow(const mj::Value& lib);