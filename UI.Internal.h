// UI.Internal.h
// SimpleCraft Launcher 1.6.0.0 - UI 模块内部共享定义
#pragma once
#include "Launcher.Common.h"
#include "Check.Json.h"
#include <cmath>

#define NEWS_MAX 6

struct HomeNewsItem { std::wstring title, date, url; };

struct MainUI {
    int  curPage, hovNav;
    RECT rcNav[4];

    HWND hEditName;      // 1.6.1.2：玩家名输入框（EDIT）
    RECT rcLaunchBtn, rcVerSelectBtn, rcVerSetBtn;
    BOOL hovLaunch, hovVerSel, hovVerSet;
    RECT rcAcctCombo;
    int  hovNewsItem;
    RECT rcNewsItem[NEWS_MAX];
    BOOL launchingGame;

    int  dlTab;
    RECT rcDlTab[DL_TAB_COUNT];
    HWND hSearch, hBtnSearch, hVersionList, hComboWorld;
    HWND hVersionSearch;
    HWND hComboModSource;   // 1.6.2.1：社区内容来源（Modrinth / CurseForge）

    int  moreTab, hovMoreTab, hovHelpItem;
    RECT rcMoreTab[MORE_TAB_COUNT];
    RECT rcHelpItem[HOME_HELP_COUNT];

    // 1.6.0.1：设置页子菜单（启动器 / 游戏 / 其他）
    int  settingsTab, hovSetTab;
    RECT rcSetTab[3];

    HWND hComboIsolation, hComboVisibility, hComboSource, hComboComSource;
    HWND hComboHomeNews;
    HWND hEditMemory, hEditJvm;
    HWND hEditThreads;
    HWND hEditCustomInfo;
    HWND hEditJava8, hEditJava17, hEditJava21;
    HWND hBtnBrowse8, hBtnBrowse17, hBtnBrowse21;
    HWND hBtnOpenData, hBtnOpenLog, hBtnRestoreDefaults;

    // 1.6.2.0：设置-游戏 的显示与皮肤
    HWND hEditGameW, hEditGameH, hComboFullscreen, hBtnSkinAdd;
    RECT rcSkinMode[2];      // 默认皮肤 / 自定义皮肤
    int  hovSkinMode;        // -1 未命中
    RECT rcSkinRow[5];
    int  hovSkinRow;

    // 1.6.0.1：Java 折叠列表
    std::vector<JavaInfo> javaList;
    bool javaExpanded;
    int  javaScroll, hovJavaRow;
    BOOL hovJavaHeader;
    RECT rcJavaHeader, rcJavaRow[6];

    int  verCat;
    RECT rcVerCat[VC_COUNT];
    RECT rcVerList;
    std::vector<std::wstring> verList;
    int  hovVerCat;
    RECT rcVerBack;
    BOOL hovVerBack;

    RECT rcVsBack, rcVsFixAssets, rcVsOpenDir, rcVsDelete;
    RECT rcVsFolderSaves, rcVsFolderMods, rcVsFolderShots, rcVsExportScript;
    BOOL hovVsBack, hovVsFixAssets, hovVsOpenDir, hovVsDelete;
    BOOL hovVsFolderSaves, hovVsFolderMods, hovVsFolderShots, hovVsExportScript;
    // 1.6.4.0：版本设置子页（0=设置 1=Mod 管理）
    int  versionSetTab, hovVsTab;
    RECT rcVsTab[2];
    std::vector<std::wstring> versionMods;
    std::wstring versionModFilter;

    int pendingLoaderType;
    std::wstring pendingLoaderMc, pendingLoaderVer;
    std::wstring downloadingVersionId;
    // 1.6.3.0：启动后先停在进度页，等游戏窗口真正出现再跳转启动页。
    BOOL waitingForGameWindow, gameWindowSeen;
    // 点击下载页返回后，等待工作线程停止并清理完未完成文件再离开。
    BOOL cancelThenReturn;

    std::wstring progressTaskId;
    int  progressMode, returnPage;
    BOOL closingForGame;
    RECT rcProgressBack, rcProgressLeft, rcProgressRight, rcProgressStage[MAX_PROGRESS_ROWS];
    BOOL hovProgressBack;

    std::wstring detailMcVersion;
    bool detailExpanded[4];
    RECT rcDetailBack, rcDetailDownload;
    BOOL hovDetailDownload;

    int  modDetailKind;
    bool modDetailLoading;
    ModrinthProjectDetail modDetail;
    RECT rcModBack, rcModOpenBrowser, rcModLoaderBtn[4];
    BOOL hovModBack, hovModOpenBrowser, hovModLoaderBtn[4];
    // 1.6.2.1：简介正文滚动
    int  modDetailScroll;      // 已滚动逻辑像素
    int  modDetailBodyH;       // 正文总高度（逻辑像素）
    RECT rcModBody;            // 正文可视区域（逻辑坐标）
    RECT rcModScrollTrack, rcModScrollThumb;
    BOOL draggingModScroll;
    int  dragModScrollGrab;    // 按下点相对滑块顶部的偏移

    std::wstring worldName;
    std::vector<std::wstring> worldDirs;
    std::vector<ModrinthProject> mods[MK_COUNT];
    std::wstring listHint;
    std::wstring status;
    std::wstring versionFilter;
    bool searching;
    bool versionsLoaded;
    bool forgeLoading, fabricLoading, neoLoading, ofLoading;

    HFONT hFontNav, hFontTitle, hFontUI, hFontSmall, hFontBtn, hFontBig;
};

extern MainUI            g_UI;
extern float             g_scale;
extern std::vector<McVersion> g_UiVersions;
extern std::vector<HomeNewsItem> g_News;
extern volatile LONG     g_NewsState;   // 0 未请求 / 1 加载中 / 2 已就绪 / 3 失败
extern WNDPROC           g_searchOldProc;

struct SettingsLayout {
    // 启动器
    int launcherSec, yIso, yVis, yHome, yThreads, yCustomInfo;
    // 游戏：左列（下载 / 性能 / 显示）
    int gameSec, yGameSrc, yComSrc, perfSec, yMem;
    int dispSec, yWinW, yFull;
    // 游戏：右列（皮肤 / Java）
    int colL, colLW, colR, colRW;
    int skinSec, ySkinMode, ySkinList, ySkinAdd;
    int javaSec, yJavaHeader, yJavaList, yJvm;
    // 其他
    int otherSec, yData;
};

struct DetailInfo { bool canExpand, installed, conflict, needVanilla, loading; std::wstring status, ver; };
struct DetailRows { RECT header[4], sub[4]; bool hasSub[4]; };

// 绘制 / 坐标
void  EnsureScale();
int   S(int v);
RECT  Px4(int l, int t, int r, int b);
RECT  Px(const RECT& r);
POINT ToLogical(POINT p);
bool  PtIn(const RECT& r, POINT p);
HFONT CreateUIFont(int logicalHeight, BOOL bold);
void  FillRectColor(HDC hdc, const RECT& r, COLORREF c);
void  DrawRoundRectColor(HDC hdc, const RECT& r, COLORREF fill, COLORREF border, int radius);
void  DrawTextLine(HDC hdc, const std::wstring& s, const RECT& r, COLORREF color, HFONT font, UINT flags);
void  Place(HWND h, int x, int y, int w, int hgt);

// 页面与交互
void  LayoutControls(HWND hWnd);
void  SwitchPage(HWND hWnd, int page);
void  PaintMain(HWND hWnd);
void  PaintLaunchPage(HDC hdc, int W, int H);
void  PaintVersionSelectPage(HDC hdc, int W, int H);
void  PaintVersionSettingsPage(HDC hdc, int W, int H);
bool  VersionSettingsModded();
void  RefreshVersionMods();
void  PaintDownloadPage(HDC hdc, int W, int H);
void  PaintOptionsPage(HDC hdc, int W, int H);
void  PaintProgressPage(HDC hdc, int W, int H);
void  PaintDetailPage(HDC hdc, int W);
void  PaintModDetailPage(HDC hdc, int W, int H);
// 1.6.4.0：Mod / 资源包下载后的可读文件名
std::wstring BuildDownloadDisplayName(const ModrinthProjectDetail& detail,
                                      const ModrinthVersionInfo& ver, int kind);
void  PaintMorePage(HDC hdc, int W, int H);
void  DrawListItem(HWND hWnd, LPDRAWITEMSTRUCT dis);

void  RefreshVersionList();
void  RefreshVersionSelectPage(HWND hWnd);
int   VersionFilteredCount();
const McVersion* VersionFilteredAt(int idx);
int   ListItemCount();
void  FillVersionList();
void  SetStatus(HWND hWnd, const std::wstring& text);
void  UpdateListHint();
std::wstring WorldLabel(const std::wstring& path);
void  RefreshWorldCombo();
void  TriggerSearch(HWND hWnd, bool force = false);
void  RefreshDownloadTab(HWND hWnd);
void  OpenDetail(HWND hWnd, const std::wstring& id);
void  ToggleDetailInstall(HWND hWnd, int index);
DetailInfo GetDetailInfo(int i);
DetailRows ComputeDetailRows(int W);
void  StartTask(HWND hWnd, const std::wstring& id, const std::wstring& url, BOOL isLaunchMode, int returnPage);
void  StartLoaderInstall(HWND hWnd, int type, const std::wstring& mcver, const std::wstring& ver);
bool  HomeSelectedVersionValid();
void  OnLaunchClick(HWND hWnd);
void  UpdateSettingsTabVisibility();
void  FillAccountCombo();
void  UpdateAccountControls();
void  LoadSettingsToControls();
void  SaveSettingsFromControls(HWND hWnd, bool showToast);
SettingsLayout GetSettingsLayout(int startY, int W);
LRESULT CALLBACK SearchEditProc(HWND hWnd, UINT m, WPARAM w, LPARAM l);
std::wstring TrimStr(const std::wstring& s);

int   TabKind();
bool  IsCommunityTab();
std::vector<ModrinthProject>& ModList();
std::wstring SelectedMcVersion();
std::wstring DetectLoaderUI();
std::wstring ActiveGameRootUI();

void  EnsureNewsLoaded();
DWORD WINAPI VerifyAndFixThread(LPVOID p);

struct HelpEntry { const WCHAR* title; const WCHAR* desc; const WCHAR* url; };
extern const HelpEntry kHelpEntries[HOME_HELP_COUNT];
