// UI.Launch.cpp
// SimpleCraft Launcher 1.6.0.0 - UI 模块
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "UI.Internal.h"
#include <cstdio>
#include <algorithm>

int TabKind() { return g_UI.dlTab - DL_TAB_MOD; }
bool IsCommunityTab() { return g_UI.dlTab >= DL_TAB_MOD && g_UI.dlTab <= DL_TAB_SHADER; }
std::vector<ModrinthProject>& ModList() { return g_UI.mods[TabKind()]; }

std::wstring SelectedMcVersion() { return ExtractMcVersion(g_Settings.selectedVersion); }
std::wstring DetectLoaderUI() {
    std::wstring v = StrLower(g_Settings.selectedVersion);
    if (v.find(L"neoforge") != std::wstring::npos) return L"neoforge";
    if (v.find(L"fabric") != std::wstring::npos) return L"fabric";
    if (v.find(L"quilt") != std::wstring::npos) return L"quilt";
    if (v.find(L"forge") != std::wstring::npos) return L"forge";
    return std::wstring();
}

bool HomeSelectedVersionValid() {
    if (g_Settings.selectedVersion.empty()) return false;
    std::vector<std::wstring> versions; ScanInstalledVersions(versions);
    for (size_t i = 0; i < versions.size(); ++i)
        if (versions[i] == g_Settings.selectedVersion) return true;
    return false;
}

std::wstring ActiveGameRootUI() {
    if (g_Settings.versionIsolation == VIM_ALL && !g_Settings.selectedVersion.empty())
        return std::wstring(FOLDER_VERSIONS) + L"\\" + g_Settings.selectedVersion;
    return FOLDER_MINECRAFT;
}

struct TaskParam { std::wstring id, url; BOOL isLaunchMode; };
DWORD WINAPI WorkerThread(LPVOID p) {
    DownloaderThreadScope scope;
    TaskParam* t = (TaskParam*)p;
    bool ok = Game_PrepareAndLaunch(t->id, t->url, t->isLaunchMode != FALSE);
    Progress_Finish(ok ? TRUE : FALSE);
    delete t;
    return 0;
}

DWORD WINAPI VerifyAndFixThread(LPVOID p) {
    DownloaderThreadScope scope;
    std::wstring* id = (std::wstring*)p;
    Progress_SkipStage(STAGE_JAVA);
    Progress_SetStage(STAGE_VERSION_JSON);
    Progress_SetTask(L"正在校验版本文件...");
    std::wstring report;
    bool ok = Downloader_VerifyInstalledVersion(*id, report);
    if (!ok) {
        Progress_SetTask(L"发现缺失/损坏，正在补全游戏文件...");
        Downloader_EnsureVersionFilesSync(*id, Downloader_GetVersionUrl(*id), STAGE_VERSION_LIBS, true);
        Progress_SetStage(STAGE_ASSETS);
        Progress_SetTask(L"正在补全资源文件...");
        Downloader_EnsureAssetsSync(*id, true);
        std::wstring report2;
        ok = Downloader_VerifyInstalledVersion(*id, report2);
        report = report2;
    }
    Progress_SetStage(STAGE_GAME_INSTALL);
    Progress_SetTask(ok ? L"补全完成" : L"补全失败");
    Progress_SetPercent(100);
    if (ok) UI_SetStatus(L"版本 %ls 校验通过。", id->c_str());
    else UI_SetStatus(L"版本 %ls 校验失败：\n%ls", id->c_str(), report.c_str());
    Progress_Finish(ok ? TRUE : FALSE);
    delete id;
    return 0;
}

void StartTask(HWND hWnd, const std::wstring& id, const std::wstring& url, BOOL isLaunchMode, int returnPage) {
    if (Progress_IsActive()) { MessageBoxW(hWnd, L"已有任务进行中。", L"提示", MB_OK); return; }
    g_UI.progressTaskId = id;
    g_UI.progressMode = isLaunchMode ? PM_LAUNCH : PM_DOWNLOAD;
    g_UI.returnPage = returnPage;
    if (!isLaunchMode) g_UI.downloadingVersionId = id;
    g_UI.waitingForGameWindow = FALSE;
    g_UI.gameWindowSeen = FALSE;
    g_UI.cancelThenReturn = FALSE;
    Progress_Begin(g_UI.progressMode);
    SwitchPage(hWnd, PAGE_PROGRESS);

    TaskParam* t = new TaskParam{ id, url, isLaunchMode };
    HANDLE h = CreateThread(NULL, 0, WorkerThread, t, 0, NULL);
    if (h) CloseHandle(h); else { delete t; Progress_Finish(FALSE); }
}

struct LoaderParam { int type; std::wstring mcver, ver; HWND hwnd; };
DWORD WINAPI LoaderThread(LPVOID p) {
    DownloaderThreadScope scope;
    LoaderParam* t = (LoaderParam*)p;
    bool ok = false;
    switch (t->type) {
        case PL_FORGE:    ok = Downloader_InstallForge(t->mcver, t->ver); break;
        case PL_FABRIC:   ok = Downloader_InstallFabric(t->mcver, t->ver); break;
        case PL_NEOFORGE: ok = Downloader_InstallNeoForge(t->mcver, t->ver); break;
        case PL_OPTIFINE: ok = Downloader_InstallOptiFine(t->mcver, t->ver); break;
    }
    if (t->hwnd) PostMessageW(t->hwnd, WM_APP_INSTALL_DONE, ok ? INSTALL_MSG_OK : INSTALL_MSG_FAIL, 0);
    delete t;
    return 0;
}

std::wstring LoaderTaskName(int type, const std::wstring& mcver, const std::wstring& ver) {
    switch (type) {
        case PL_FORGE:    return mcver + L"-forge-" + ver;
        case PL_FABRIC:   return L"fabric-loader-" + ver + L"-" + mcver;
        case PL_NEOFORGE: return L"neoforge-" + ver;
        case PL_OPTIFINE: return mcver + L"-OptiFine_" + ver;
        default:          return ver;
    }
}

void StartLoaderInstall(HWND hWnd, int type, const std::wstring& mcver, const std::wstring& ver) {
    if (Progress_IsActive()) { MessageBoxW(hWnd, L"已有任务进行中。", L"提示", MB_OK); return; }
    g_UI.progressTaskId = LoaderTaskName(type, mcver, ver);
    g_UI.progressMode = PM_INSTALL;
    g_UI.pendingLoaderType = type;   // 进度页据此显示 Forge / Fabric / NeoForge / OptiFine
    g_UI.returnPage = PAGE_LAUNCH;
    g_UI.waitingForGameWindow = FALSE;
    g_UI.gameWindowSeen = FALSE;
    g_UI.cancelThenReturn = FALSE;
    Progress_Begin(PM_INSTALL);
    switch (type) {
        case PL_FORGE:    Progress_SetTask(L"安装 Forge..."); break;
        case PL_FABRIC:   Progress_SetTask(L"安装 Fabric..."); break;
        case PL_NEOFORGE: Progress_SetTask(L"安装 NeoForge..."); break;
        case PL_OPTIFINE: Progress_SetTask(L"安装 OptiFine..."); break;
    }
    SwitchPage(hWnd, PAGE_PROGRESS);

    LoaderParam* p = new LoaderParam{ type, mcver, ver, hWnd };
    HANDLE h = CreateThread(NULL, 0, LoaderThread, p, 0, NULL);
    if (h) CloseHandle(h); else { delete p; Progress_Finish(FALSE); }
}

void RefreshVersionList() {
    std::vector<std::wstring> all;
    ScanInstalledVersions(all);
    g_UI.verList.clear();
    CollectVersionsByCategory(g_UI.verCat, all, g_UI.verList);

    if (!g_Settings.selectedVersion.empty()) {
        std::vector<std::wstring> filtered;
        for (size_t i = 0; i < g_UI.verList.size(); ++i) {
            if (g_UI.verList[i] != g_Settings.selectedVersion) {
                filtered.push_back(g_UI.verList[i]);
            }
        }
        g_UI.verList.swap(filtered);
    }
}

void RefreshVersionSelectPage(HWND hWnd) {
    RefreshVersionList(); FillVersionList(); InvalidateRect(hWnd, NULL, FALSE);
}

// 1.5.7: 版本搜索过滤
int VersionFilteredCount() {
    if (g_UI.versionFilter.empty()) return (int)g_UiVersions.size();
    std::wstring filter = StrLower(g_UI.versionFilter);
    int n = 0;
    for (size_t i = 0; i < g_UiVersions.size(); ++i)
        if (StrLower(g_UiVersions[i].id).find(filter) != std::wstring::npos) ++n;
    return n;
}

const McVersion* VersionFilteredAt(int idx) {
    if (g_UI.versionFilter.empty()) {
        if (idx < 0 || idx >= (int)g_UiVersions.size()) return nullptr;
        return &g_UiVersions[(size_t)idx];
    }
    std::wstring filter = StrLower(g_UI.versionFilter);
    int n = 0;
    for (size_t i = 0; i < g_UiVersions.size(); ++i) {
        if (StrLower(g_UiVersions[i].id).find(filter) != std::wstring::npos) {
            if (n == idx) return &g_UiVersions[i];
            ++n;
        }
    }
    return nullptr;
}

int ListItemCount() {
    if (g_UI.curPage == PAGE_VERSION_SETTINGS && g_UI.versionSetTab == 1) {
        int n = 0;
        std::wstring filter = StrLower(g_UI.versionModFilter);
        for (size_t i = 0; i < g_UI.versionMods.size(); ++i)
            if (filter.empty() || StrLower(g_UI.versionMods[i]).find(filter) != std::wstring::npos) ++n;
        return n;
    }
    if (g_UI.curPage == PAGE_VERSION_SELECT) return (int)g_UI.verList.size();
    if (g_UI.dlTab == DL_TAB_VANILLA) return VersionFilteredCount();
    if (IsCommunityTab()) return (int)ModList().size();
    return 0;
}

void FillVersionList() {
    if (!g_UI.hVersionList) return;
    // 1.6.2.1：列表可能上万条，插入期间关闭重绘，避免逐条刷新
    SendMessageW(g_UI.hVersionList, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_UI.hVersionList);
    int n = ListItemCount();
    if (n <= 0) {
        LVITEMW it = {}; it.mask = LVIF_TEXT | LVIF_PARAM; it.iItem = 0; it.pszText = (LPWSTR)L""; it.lParam = -1;
        ListView_InsertItem(g_UI.hVersionList, &it);
        SendMessageW(g_UI.hVersionList, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(g_UI.hVersionList, NULL, TRUE);
        return;
    }
    for (int i = 0; i < n; ++i) {
        LVITEMW it = {}; it.mask = LVIF_TEXT | LVIF_PARAM; it.iItem = i; it.pszText = (LPWSTR)L""; it.lParam = (LPARAM)i;
        ListView_InsertItem(g_UI.hVersionList, &it);
    }
    SendMessageW(g_UI.hVersionList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_UI.hVersionList, NULL, TRUE);
}

void SetStatus(HWND hWnd, const std::wstring& text) {
    g_UI.status = text;
    if (hWnd) InvalidateRect(hWnd, NULL, FALSE);
}

void UpdateListHint() {
    if (g_UI.curPage == PAGE_VERSION_SELECT) {
        g_UI.listHint = g_UI.verList.empty() ? L"该分类下暂无其他版本" : L"";
        return;
    }
    if (g_UI.dlTab == DL_TAB_VANILLA) {
        if (!g_UI.versionsLoaded) g_UI.listHint = L"正在获取版本清单...";
        else if (g_UiVersions.empty()) g_UI.listHint = L"暂无已安装版本";
        else if (VersionFilteredCount() == 0) g_UI.listHint = L"没有匹配的版本";
        else g_UI.listHint = L"";
    } else if (IsCommunityTab()) {
        if (g_UI.searching) g_UI.listHint = L"正在加载…";
        else if (ModList().empty()) g_UI.listHint = L"输入内容...";
        else g_UI.listHint = L"";
    }
}

void PaintLaunchPage(HDC hdc, int W, int H) {
    int top = NAVBAR_HEIGHT, leftW = W / 3; if (leftW < 300) leftW = 300;

    // 1.6.2.0：去掉右侧浅蓝渐变，整页纯白
    FillRectColor(hdc, Px4(0, top, W, H), RGB(255, 255, 255));
    FillRectColor(hdc, Px4(leftW, top, leftW + 1, H), RGB(226, 232, 240));

    std::vector<std::wstring> versions; ScanInstalledVersions(versions);
    bool hasSelected = false;
    for (size_t i = 0; i < versions.size(); ++i)
        if (versions[i] == g_Settings.selectedVersion) { hasSelected = true; break; }

    // 主按钮：标题 + 版本文字放在按钮内部
    std::wstring title, sub;
    if (hasSelected) { title = L"启动游戏"; sub = g_Settings.selectedVersion; }
    else if (versions.empty()) { title = L"下载游戏"; sub = L"未找到可用的游戏版本"; }
    else { title = L"选择版本"; sub = L"未选择版本"; }

    if (hasSelected) {
        COLORREF btnBg = g_UI.hovLaunch ? RGB(30, 105, 205) : RGB(36, 118, 224);
        DrawRoundRectColor(hdc, Px(g_UI.rcLaunchBtn), btnBg, btnBg, 8);
        DrawTextLine(hdc, title, Px4(g_UI.rcLaunchBtn.left, g_UI.rcLaunchBtn.top + 8,
                                     g_UI.rcLaunchBtn.right, g_UI.rcLaunchBtn.top + 36),
                     RGB(255, 255, 255), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextLine(hdc, sub, Px4(g_UI.rcLaunchBtn.left + 8, g_UI.rcLaunchBtn.top + 34,
                                   g_UI.rcLaunchBtn.right - 8, g_UI.rcLaunchBtn.bottom - 4),
                     RGB(225, 238, 255), g_UI.hFontSmall,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    } else {
        COLORREF cardBg = g_UI.hovLaunch ? RGB(244, 250, 255) : RGB(255, 255, 255);
        DrawRoundRectColor(hdc, Px(g_UI.rcLaunchBtn), cardBg, RGB(58, 132, 220), 8);
        DrawTextLine(hdc, title, Px4(g_UI.rcLaunchBtn.left, g_UI.rcLaunchBtn.top + 8,
                                     g_UI.rcLaunchBtn.right, g_UI.rcLaunchBtn.top + 36),
                     RGB(36, 118, 224), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextLine(hdc, sub, Px4(g_UI.rcLaunchBtn.left + 8, g_UI.rcLaunchBtn.top + 34,
                                   g_UI.rcLaunchBtn.right - 8, g_UI.rcLaunchBtn.bottom - 4),
                     RGB(150, 150, 150), g_UI.hFontSmall,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    // 1.6.2.1：输入框左上方标注“玩家名”（左对齐，不再贴右边）
    if (g_UI.rcAcctCombo.right > 0) {
        RECT lbl = { g_UI.rcAcctCombo.left, g_UI.rcAcctCombo.top - 26,
                     g_UI.rcAcctCombo.left + 120, g_UI.rcAcctCombo.top - 2 };
        DrawTextLine(hdc, L"玩家名", Px(lbl), RGB(115, 115, 115), g_UI.hFontSmall,
                     DT_LEFT | DT_BOTTOM | DT_SINGLELINE | DT_NOCLIP);
    }

    DrawRoundRectColor(hdc, Px(g_UI.rcVerSelectBtn), g_UI.hovVerSel ? RGB(233, 244, 255) : RGB(255, 255, 255),
                       RGB(188, 203, 222), 8);
    DrawTextLine(hdc, L"版本选择", Px(g_UI.rcVerSelectBtn), RGB(55, 55, 55), g_UI.hFontUI,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (hasSelected) {
        DrawRoundRectColor(hdc, Px(g_UI.rcVerSetBtn), g_UI.hovVerSet ? RGB(232, 238, 247) : RGB(247, 249, 252),
                           RGB(212, 219, 229), 8);
        DrawTextLine(hdc, L"版本设置", Px(g_UI.rcVerSetBtn), RGB(80, 80, 80), g_UI.hFontUI,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    // 右侧：资讯模式显示资讯，否则显示欢迎语
    if (g_Settings.homeNewsMode == 1 && g_NewsState == 2 && !g_News.empty()) {
        int x = leftW + 40, w = W - x - 40;
        DrawTextLine(hdc, L"Minecraft资讯", Px4(x, top + 24, x + w, top + 50), RGB(90, 100, 115), g_UI.hFontBtn, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(228, 231, 235));
        HGDIOBJ op2 = SelectObject(hdc, pen);
        MoveToEx(hdc, S(x), S(top + 52), NULL); LineTo(hdc, S(x + w), S(top + 52));
        SelectObject(hdc, op2); DeleteObject(pen);
        for (size_t i = 0; i < g_News.size() && i < NEWS_MAX; ++i) {
            g_UI.rcNewsItem[i] = { x, top + 58 + (int)i * 56, x + w, top + 58 + (int)i * 56 + 50 };
            RECT lr = g_UI.rcNewsItem[i];
            if (g_UI.hovNewsItem == (int)i) FillRectColor(hdc, Px(lr), RGB(242, 246, 251));
            DrawTextLine(hdc, g_News[i].title, Px4(lr.left + 8, lr.top + 2, lr.right - 8, lr.top + 28),
                         RGB(40, 40, 40), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextLine(hdc, g_News[i].date, Px4(lr.left + 8, lr.top + 26, lr.right - 8, lr.top + 48),
                         RGB(150, 150, 150), g_UI.hFontSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    } else if (g_Settings.homeNewsMode != 1) {
        // 1.6.2.0：欢迎语回到左上角，顶部对齐（与下方内容不刻意对齐）
        DrawTextLine(hdc, L"欢迎使用 SimpleCraft Launcher",
                     Px4(leftW + 40, top + 40, W - 40, top + 80),
                     RGB(40, 40, 40), g_UI.hFontTitle,
                     DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    // 1.6.4.0：启动页左下角自定义信息，默认 SimpleCraft Launcher。
    if (!g_Settings.customInfo.empty()) {
        DrawTextLine(hdc, g_Settings.customInfo,
                     Px4(24, H - 34, leftW - 20, H - 10),
                     RGB(150, 155, 165), g_UI.hFontSmall,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

void PaintVersionSelectPage(HDC hdc, int W, int H) {
    int top = NAVBAR_HEIGHT;
    FillRectColor(hdc, Px4(0, top, 210, H), RGB(247, 248, 250));
    FillRectColor(hdc, Px4(210, top, 211, H), RGB(230, 230, 230));
    for (int i = 0; i < VC_COUNT; ++i) {
        bool active = (g_UI.verCat == i), hover = (g_UI.hovVerCat == i);
        RECT r = Px(g_UI.rcVerCat[i]);
        if (active) FillRectColor(hdc, r, RGB(220, 234, 250)); else if (hover) FillRectColor(hdc, r, RGB(238, 242, 248));
        r.left += S(15);
        DrawTextLine(hdc, VersionCategoryName(i), r, active ? RGB(30, 90, 160) : RGB(60, 60, 60), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    COLORREF backBg = g_UI.hovVerBack ? RGB(225, 232, 242) : RGB(240, 244, 250);
    DrawRoundRectColor(hdc, Px(g_UI.rcVerBack), backBg, RGB(205, 215, 225), 8);
    DrawTextLine(hdc, L"返回", Px(g_UI.rcVerBack), RGB(60, 100, 160), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    std::wstring title = Format(L"%ls - 已安装版本", VersionCategoryName(g_UI.verCat));
    DrawTextLine(hdc, title, Px4(220, top + 8, W - 40, top + 48), RGB(40, 40, 40), g_UI.hFontTitle, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void OnLaunchClick(HWND hWnd) {
    std::vector<std::wstring> list; ScanInstalledVersions(list);
    if (list.empty()) { SwitchPage(hWnd, PAGE_DOWNLOAD); SetStatus(hWnd, L"暂无已安装版本"); return; }

    WCHAR name[64] = { 0 }; GetWindowTextW(g_UI.hEditName, name, 63);
    if (!IsValidPlayerName(name)) {
        SetWindowTextW(g_UI.hEditName, L"Steve");
        SetStatus(hWnd, L"玩家名已重置为 Steve");
        name[0] = 0; wcscpy_s(name, 64, L"Steve");
    }
    g_Settings.playerName = name;

    if (g_Settings.selectedVersion.empty() || !HomeSelectedVersionValid()) {
        SwitchPage(hWnd, PAGE_VERSION_SELECT);
        SetStatus(hWnd, L"请选择版本");
        return;
    }
    Settings_Save();
    StartTask(hWnd, g_Settings.selectedVersion, L"", TRUE, PAGE_LAUNCH);
}

// ===========================================================================
// 主窗口过程
// ===========================================================================

bool VersionSettingsModded() {
    std::wstring lower = StrLower(g_Settings.selectedVersion);
    if (lower.find(L"forge") != std::wstring::npos || lower.find(L"fabric") != std::wstring::npos ||
        lower.find(L"neoforge") != std::wstring::npos || lower.find(L"optifine") != std::wstring::npos ||
        lower.find(L"quilt") != std::wstring::npos) return true;
    if (lower.empty()) return false;
    std::wstring json = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + g_Settings.selectedVersion +
                                L"\\" + g_Settings.selectedVersion + L".json");
    std::wstring text = StrLower(ReadFileUtf8W(json));
    return text.find(L"net.minecraftforge") != std::wstring::npos ||
           text.find(L"net.fabricmc") != std::wstring::npos ||
           text.find(L"optifine") != std::wstring::npos ||
           text.find(L"bootstraplauncher") != std::wstring::npos ||
           text.find(L"knotclient") != std::wstring::npos ||
           text.find(L"launchwrapper") != std::wstring::npos;
}

void RefreshVersionMods() {
    g_UI.versionMods.clear();
    if (g_Settings.selectedVersion.empty() || !VersionSettingsModded()) return;
    std::wstring dir = AbsPath(ActiveGameRootUI() + L"\\mods");
    if (!DirExists(dir)) { LauncherLog_WarnM(L"UI", L"Mod 目录不存在：%ls", dir.c_str()); return; }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) { LauncherLog_WarnM(L"UI", L"无法枚举 Mod 目录：%ls", dir.c_str()); return; }
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring n = fd.cFileName;
        if (StrLower(n).size() >= 4 && StrLower(n).substr(StrLower(n).size() - 4) == L".jar")
            g_UI.versionMods.push_back(n);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(g_UI.versionMods.begin(), g_UI.versionMods.end());
    LauncherLog_InfoM(L"UI", L"已刷新 Mod 列表：%ls（%d 个）", dir.c_str(), (int)g_UI.versionMods.size());
}

void PaintVersionSettingsPage(HDC hdc, int W, int H) {
    int top = NAVBAR_HEIGHT;
    FillRectColor(hdc, Px4(0, top, W, top + 112), RGB(245, 248, 252));
    std::wstring ver = g_Settings.selectedVersion;
    DrawTextLine(hdc, L"版本设置", Px4(40, top + 8, W - 40, top + 30), RGB(105, 112, 125), g_UI.hFontSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextLine(hdc, ver.empty() ? L"未选择版本" : ver, Px4(40, top + 28, W - 40, top + 64), RGB(35, 35, 35), g_UI.hFontTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    bool modded = VersionSettingsModded();
    const WCHAR* tabs[2] = { L"设置", L"Mod 管理" };
    for (int i = 0; i < 2; ++i) {
        bool active = (g_UI.versionSetTab == i && (i == 0 || modded));
        bool hover = (g_UI.hovVsTab == i && (i == 0 || modded));
        RECT r = Px(g_UI.rcVsTab[i]);
        if (active) FillRectColor(hdc, r, RGB(220, 234, 250));
        else if (hover) FillRectColor(hdc, r, RGB(238, 243, 249));
        DrawTextLine(hdc, tabs[i], r, !modded && i == 1 ? RGB(175, 175, 175) : (active ? RGB(30, 90, 160) : RGB(65, 65, 65)),
                     g_UI.hFontUI, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    int x = 40, w = W - 80;
    auto section = [&](int y, const WCHAR* label) {
        DrawTextLine(hdc, label, Px4(x, y, x + w, y + 24), RGB(60, 90, 140), g_UI.hFontBtn, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(210, 215, 220));
        HGDIOBJ op = SelectObject(hdc, pen); MoveToEx(hdc, S(x), S(y + 28), NULL);
        LineTo(hdc, S(x + w), S(y + 28)); SelectObject(hdc, op); DeleteObject(pen);
    };
    auto button = [&](const RECT& lr, const WCHAR* text, bool hover, bool danger) {
        RECT r = Px(lr);
        COLORREF bg = danger ? (hover ? RGB(245, 220, 220) : RGB(250, 235, 235))
                             : (hover ? RGB(220, 232, 246) : RGB(235, 242, 250));
        COLORREF bd = danger ? RGB(230, 200, 200) : RGB(200, 215, 230);
        DrawRoundRectColor(hdc, r, bg, bd, 8);
        DrawTextLine(hdc, text, r, danger ? RGB(190, 60, 60) : RGB(50, 100, 170), g_UI.hFontBtn,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    };

    if (g_UI.versionSetTab == 1) {
        if (!modded) {
            DrawTextLine(hdc, L"原版版本没有 Mod 管理。", Px4(x, top + 140, x + w, top + 180),
                         RGB(140, 140, 140), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        } else {
            DrawTextLine(hdc, Format(L"已安装 %d 个 Mod", (int)g_UI.versionMods.size()),
                         Px4(360, top + 124, W - 40, top + 152), RGB(95, 100, 110), g_UI.hFontSmall,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    } else {
        int y = top + 126;
        section(y, L"快捷方式");
        int by = y + 36;
        button(g_UI.rcVsOpenDir,      L"版本文件夹", g_UI.hovVsOpenDir, false);
        button(g_UI.rcVsFolderSaves,  L"存档文件夹", g_UI.hovVsFolderSaves, false);
        button(g_UI.rcVsFolderMods,   L"Mod 文件夹", g_UI.hovVsFolderMods, false);
        button(g_UI.rcVsFolderShots,  L"截图文件夹", g_UI.hovVsFolderShots, false);

        int y2 = by + 42 + 34;
        section(y2, L"高级");
        int y3 = y2 + 36;
        button(g_UI.rcVsFixAssets,    L"补全资源文件", g_UI.hovVsFixAssets, false);
        button(g_UI.rcVsExportScript, L"导出启动脚本", g_UI.hovVsExportScript, false);
        button(g_UI.rcVsDelete,       L"删除版本", g_UI.hovVsDelete, true);

        std::wstring lower = StrLower(ver), type = L"原版";
        if (lower.find(L"neoforge") != std::wstring::npos) type = L"NeoForge";
        else if (lower.find(L"fabric") != std::wstring::npos) type = L"Fabric";
        else if (lower.find(L"forge") != std::wstring::npos) type = L"Forge";
        else if (lower.find(L"optifine") != std::wstring::npos) type = L"OptiFine";
        DrawTextLine(hdc, Format(L"%ls · Java %d · %d MB", type.c_str(), Java_RequiredMajor(ver), g_Settings.memoryMB),
                     Px4(x, y3 + 58, x + w, y3 + 84), RGB(145, 150, 160), g_UI.hFontSmall,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    COLORREF backBg = g_UI.hovVsBack ? RGB(225, 232, 242) : RGB(240, 244, 250);
    DrawRoundRectColor(hdc, Px(g_UI.rcVsBack), backBg, RGB(205, 215, 225), 8);
    DrawTextLine(hdc, L"返回", Px(g_UI.rcVsBack), RGB(60, 100, 160), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

