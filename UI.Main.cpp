// UI.Main.cpp
// SimpleCraft Launcher 1.6.0.0 - UI 模块
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "UI.Internal.h"
#include "Modpack.Install.h"
#include <cstdio>
#include <algorithm>

MainUI g_UI = {};
std::vector<McVersion> g_UiVersions;
void LayoutControls(HWND hWnd) {
    RECT rc; GetClientRect(hWnd, &rc);
    int W = (int)lround((double)rc.right / (double)g_scale);
    int H = (int)lround((double)rc.bottom / (double)g_scale);
    int top = NAVBAR_HEIGHT;

    int navW[4] = { 120, 120, 120, 120 }, totalNavW = 480, navX = (W - totalNavW) / 2;
    for (int i = 0; i < 4; ++i) { g_UI.rcNav[i] = { navX, 0, navX + navW[i], NAVBAR_HEIGHT }; navX += navW[i]; }

    if (g_UI.curPage == PAGE_LAUNCH) {
        int leftW = W / 3; if (leftW < 300) leftW = 300;
        // 1.6.1.3：玩家名输入框恢复旧版窄宽度，并在左栏垂直居中
        int inputX = 40, inputW = leftW - 80;
        int areaTop = top + 24, areaBottom = H - 154;
        int rowY = areaTop + (areaBottom - areaTop - 34) / 2;
        if (rowY < areaTop + 8) rowY = areaTop + 8;
        g_UI.rcAcctCombo = { inputX, rowY, inputX + inputW, rowY + 34 };

        // 1.6.1.1：底部主按钮 / 版本选择；未选择版本时不显示版本设置
        int btnX = 24, btnW = leftW - 48;
        g_UI.rcLaunchBtn = { btnX, H - 154, btnX + btnW, H - 90 };
        g_UI.rcVerSelectBtn = { btnX, H - 80, btnX + btnW, H - 44 };
        g_UI.rcVerSetBtn = { 0, 0, 0, 0 };
        if (HomeSelectedVersionValid()) {
            int half = (btnW - 10) / 2;
            g_UI.rcVerSelectBtn = { btnX, H - 80, btnX + half, H - 44 };
            g_UI.rcVerSetBtn = { btnX + half + 10, H - 80, btnX + btnW, H - 44 };
        }

        Place(g_UI.hEditName, g_UI.rcAcctCombo.left, g_UI.rcAcctCombo.top,
              g_UI.rcAcctCombo.right - g_UI.rcAcctCombo.left,
              g_UI.rcAcctCombo.bottom - g_UI.rcAcctCombo.top);

        int nx = leftW + 40, nw2 = W - nx - 40;
        if (g_Settings.homeNewsMode == 1) {
            int ny = top + 116;
            for (int i = 0; i < NEWS_MAX; ++i) g_UI.rcNewsItem[i] = { nx, ny + i * 56, nx + nw2, ny + i * 56 + 50 };
        } else {
            for (int i = 0; i < NEWS_MAX; ++i) g_UI.rcNewsItem[i] = { 0, 0, 0, 0 };
        }
    }

    if (g_UI.curPage == PAGE_VERSION_SELECT) {
        int tx = 20, ty = top + 20;
        for (int i = 0; i < VC_COUNT; ++i) { g_UI.rcVerCat[i] = { tx + (i == 0 ? 0 : 12), ty, tx + 180, ty + (i == 0 ? 40 : 36) }; ty += (i == 0 ? 72 : 40); }
        g_UI.rcVerBack = { 20, H - 60, 140, H - 20 };
        int contentX = 220, contentW = W - contentX - 30; if (contentW < 240) contentW = 240;
        int listTop = top + 58;
        g_UI.rcVerList = { contentX, listTop, contentX + contentW, H - listTop - 20 };
        Place(g_UI.hVersionList, contentX, listTop, contentW, H - listTop - 20);
        int colW = S(contentW) - GetSystemMetrics(SM_CXVSCROLL) - 4;
        if (colW > 0) ListView_SetColumnWidth(g_UI.hVersionList, 0, colW);
    }

    if (g_UI.curPage == PAGE_VERSION_SETTINGS) {
        g_UI.rcVsBack = { 40, H - 56, 160, H - 18 };
        g_UI.rcVsTab[0] = { 40, top + 72, 180, top + 108 };
        g_UI.rcVsTab[1] = { 190, top + 72, 330, top + 108 };

        int x = 40, w = W - 80, gap = 12;
        int bw = (w - gap * 3) / 4;
        int by = top + 162;
        g_UI.rcVsOpenDir     = { x, by, x + bw, by + 42 };
        g_UI.rcVsFolderSaves = { x + (bw + gap), by, x + (bw + gap) + bw, by + 42 };
        g_UI.rcVsFolderMods  = { x + (bw + gap) * 2, by, x + (bw + gap) * 2 + bw, by + 42 };
        g_UI.rcVsFolderShots = { x + (bw + gap) * 3, by, x + (bw + gap) * 3 + bw, by + 42 };

        int y3 = by + 42 + 34 + 36;
        g_UI.rcVsFixAssets    = { x, y3, x + bw, y3 + 42 };
        g_UI.rcVsExportScript = { x + (bw + gap), y3, x + (bw + gap) + bw, y3 + 42 };
        g_UI.rcVsDelete       = { x + (bw + gap) * 2, y3, x + (bw + gap) * 2 + bw, y3 + 42 };

        bool modTab = (g_UI.versionSetTab == 1 && VersionSettingsModded());
        if (modTab) {
            Place(g_UI.hVersionSearch, 40, top + 124, 300, 28);
            Place(g_UI.hVersionList, 40, top + 162, W - 80, H - (top + 162) - 78);
            int colW = S(W - 80) - GetSystemMetrics(SM_CXVSCROLL) - 4;
            if (colW > 0) ListView_SetColumnWidth(g_UI.hVersionList, 0, colW);
        }
    }

    if (g_UI.curPage == PAGE_DOWNLOAD) {
        int tx = 20, ty = top + 20;
        g_UI.rcDlTab[0] = { tx, ty, tx + 180, ty + 40 }; ty += 72;
        for (int i = 1; i < DL_TAB_COUNT; ++i) { g_UI.rcDlTab[i] = { tx + 12, ty, tx + 180, ty + 36 }; ty += 40; }
        int contentX = 220, contentW = W - contentX - 30; if (contentW < 240) contentW = 240;
        int listTop = top + 60;
        Place(g_UI.hVersionSearch, contentX, top + 18, 220, 28);
        Place(g_UI.hSearch,     contentX,      top + 18, 220, 28);
        Place(g_UI.hBtnSearch,  contentX + 228, top + 18, 76, 28);
        Place(g_UI.hComboWorld, contentX + 410, top + 18, 220, 240);
        Place(g_UI.hComboModSource, contentX + 310, top + 18, 190, 200);
        Place(g_UI.hVersionList, contentX, listTop, contentW, H - listTop - 46);
        int colW = S(contentW) - GetSystemMetrics(SM_CXVSCROLL) - 4;
        if (colW > 0) ListView_SetColumnWidth(g_UI.hVersionList, 0, colW);
    }

    if (g_UI.curPage == PAGE_OPTIONS) {
        int sx = 20, sy = top + 16;
        for (int i = 0; i < 3; ++i) g_UI.rcSetTab[i] = { sx, sy + i * 48, sx + 160, sy + i * 48 + 40 };

        int x = 210, w = W - x - 40; if (w < 360) w = 360;
        int labelW = 150, startY = top + 40;
        SettingsLayout L = GetSettingsLayout(startY, W);
        int inX = x + labelW, inW = w - labelW;

        // Java 列表每页的命中矩形（在右列，无论当前子页是否显示都先算好）
        g_UI.rcJavaHeader = { L.colR, L.yJavaHeader, L.colR + L.colRW, L.yJavaHeader + 30 };
        for (int i = 0; i < 5; ++i) g_UI.rcJavaRow[i] = { L.colR, L.yJavaList + i * 30, L.colR + L.colRW, L.yJavaList + i * 30 + 28 };

        // 1.6.2.0：皮肤——两个切换按钮 + 列表 + 选择按钮
        int halfW = (L.colRW - 10) / 2;
        g_UI.rcSkinMode[0] = { L.colR, L.ySkinMode, L.colR + halfW, L.ySkinMode + 30 };
        g_UI.rcSkinMode[1] = { L.colR + halfW + 10, L.ySkinMode, L.colR + L.colRW, L.ySkinMode + 30 };
        for (int i = 0; i < 5; ++i)
            g_UI.rcSkinRow[i] = { L.colR, L.ySkinList + i * 26, L.colR + L.colRW, L.ySkinList + i * 26 + 24 };
        Place(g_UI.hBtnSkinAdd, L.colR, L.ySkinAdd, 150, 30);

        if (g_UI.settingsTab == 0) {
            Place(g_UI.hComboIsolation,  inX, L.yIso, inW, 240);
            Place(g_UI.hComboVisibility, inX, L.yVis, inW, 240);
            Place(g_UI.hComboHomeNews,   inX, L.yHome, inW, 240);
            Place(g_UI.hEditThreads,     inX, L.yThreads, 110, 28);
            Place(g_UI.hEditCustomInfo,  inX, L.yCustomInfo, inW - 10, 28);
        } else if (g_UI.settingsTab == 1) {
            int labW = 104;
            Place(g_UI.hComboSource,     L.colL + labW, L.yGameSrc, L.colLW - labW, 240);
            Place(g_UI.hComboComSource,  L.colL + labW, L.yComSrc, L.colLW - labW, 240);
            Place(g_UI.hEditMemory,      L.colL + labW, L.yMem, 110, 28);
            Place(g_UI.hEditGameW,       L.colL + labW, L.yWinW, 70, 28);
            Place(g_UI.hEditGameH,       L.colL + labW + 96, L.yWinW, 70, 28);
            Place(g_UI.hComboFullscreen, L.colL + labW, L.yFull, L.colLW - labW, 240);
            Place(g_UI.hEditJvm,         L.colR + 92, L.yJvm, L.colRW - 92, 28);
        } else {
            Place(g_UI.hBtnOpenData,  x, L.yData + 80, 120, 28);
            Place(g_UI.hBtnOpenLog,   x + 130, L.yData + 80, 120, 28);
            Place(g_UI.hBtnRestoreDefaults, x, L.yData + 118, 150, 28);
        }
    }

    if (g_UI.curPage == PAGE_MORE) {
        // 1.6.1.2：两个子菜单统一在左侧栏内对齐
        g_UI.rcMoreTab[MORE_TAB_HELP]  = { 16, top + 12, 176, top + 48 };
        g_UI.rcMoreTab[MORE_TAB_ABOUT] = { 16, top + 60, 176, top + 96 };
        int contentX = 220, contentW = W - contentX - 30; if (contentW < 240) contentW = 240;
        int hy = top + 82;
        for (int i = 0; i < HOME_HELP_COUNT; ++i) g_UI.rcHelpItem[i] = { contentX - 4, hy + i * 62, contentX + contentW, hy + i * 62 + 56 };
    }

    if (g_UI.curPage == PAGE_PROGRESS) {
        int py = top + 70, cardH = H - py - 100, leftW = 360;
        g_UI.rcProgressBack = { 40, H - 60, 180, H - 20 };
        g_UI.rcProgressLeft  = { 40, py, 40 + leftW, py + cardH };
        g_UI.rcProgressRight = { 40 + leftW + 30, py, W - 40, py + cardH };
        int stageY = py + 20;
        for (int i = 0; i < MAX_PROGRESS_ROWS; ++i) g_UI.rcProgressStage[i] = { g_UI.rcProgressRight.left + 24, stageY + i * 42, g_UI.rcProgressRight.right - 24, stageY + i * 42 + 38 };
    }

    if (g_UI.curPage == PAGE_DETAIL) {
        g_UI.rcDetailBack = { W - 120, top + 20, W - 40, top + 56 };
        g_UI.rcDetailDownload = { W - 300, top + 20, W - 136, top + 56 };
    }

    if (g_UI.curPage == PAGE_MOD_DETAIL) {
        g_UI.rcModBack        = { 40, top + 20, 150, top + 56 };
        g_UI.rcModOpenBrowser = { W - 240, top + 20, W - 40, top + 56 };
        int rowX = 40, rowW = W - 80, rowH = 56, gap = 10, y = top + 280;
        for (int i = 0; i < 4; ++i) { g_UI.rcModLoaderBtn[i] = { rowX, y, rowX + rowW, y + rowH }; y += rowH + gap; }
    }
}

static const WCHAR* PageName(int page) {
    switch (page) {
        case PAGE_LAUNCH: return L"启动页";
        case PAGE_DOWNLOAD: return L"下载页";
        case PAGE_OPTIONS: return L"设置页";
        case PAGE_PROGRESS: return L"进度页";
        case PAGE_DETAIL: return L"版本详情";
        case PAGE_VERSION_SELECT: return L"选择版本";
        case PAGE_VERSION_SETTINGS: return L"版本设置";
        case PAGE_MOD_DETAIL: return L"资源详情";
        case PAGE_MORE: return L"更多页";
        default: return L"未知页面";
    }
}

void SwitchPage(HWND hWnd, int page) {
    g_UI.curPage = page;
    LauncherLog_InfoM(L"FormMain", L"页面切换：%ls（%d）", PageName(page), page);
    BOOL showLaunch = (page == PAGE_LAUNCH);
    BOOL showVerSelect = (page == PAGE_VERSION_SELECT);

    if (page == PAGE_VERSION_SETTINGS) {
        g_UI.versionSetTab = 0;
        g_UI.versionModFilter.clear();
        g_UI.hovVsTab = -1;
        SetWindowTextW(g_UI.hVersionSearch, L"");
        SendMessageW(g_UI.hVersionSearch, EM_SETCUEBANNER, TRUE, (LPARAM)L"搜索 Mod...");
        RefreshVersionMods();
    } else {
        SendMessageW(g_UI.hVersionSearch, EM_SETCUEBANNER, TRUE, (LPARAM)L"搜索版本...");
    }

    UpdateAccountControls();
    UpdateSettingsTabVisibility();

    if (page == PAGE_OPTIONS && g_UI.settingsTab == 1) {
        g_UI.javaExpanded = false;
        Java_ScanAsync(hWnd);
    }

    if (page == PAGE_DOWNLOAD) {
        if (g_UI.dlTab == DL_TAB_DATA) RefreshWorldCombo();
        BOOL showSearch = IsCommunityTab(), showWorld = (g_UI.dlTab == DL_TAB_DATA);
        BOOL showVersionSearch = (g_UI.dlTab == DL_TAB_VANILLA);
        ShowWindow(g_UI.hVersionSearch, showVersionSearch);
        ShowWindow(g_UI.hSearch, showSearch); ShowWindow(g_UI.hBtnSearch, showSearch);
        ShowWindow(g_UI.hComboWorld, showWorld);
        ShowWindow(g_UI.hComboModSource, (showSearch && !showWorld) ? SW_SHOW : SW_HIDE);
        ShowWindow(g_UI.hVersionList, SW_SHOW);
        UpdateListHint(); FillVersionList();
    } else if (showVerSelect) {
        ShowWindow(g_UI.hVersionSearch, SW_HIDE);
        ShowWindow(g_UI.hSearch, SW_HIDE); ShowWindow(g_UI.hBtnSearch, SW_HIDE);
        ShowWindow(g_UI.hComboWorld, SW_HIDE); ShowWindow(g_UI.hComboModSource, SW_HIDE);
        ShowWindow(g_UI.hVersionList, SW_SHOW);
        RefreshVersionList(); UpdateListHint(); FillVersionList();
    } else if (page == PAGE_VERSION_SETTINGS && g_UI.versionSetTab == 1 && VersionSettingsModded()) {
        ShowWindow(g_UI.hVersionSearch, SW_SHOW);
        ShowWindow(g_UI.hSearch, SW_HIDE); ShowWindow(g_UI.hBtnSearch, SW_HIDE);
        ShowWindow(g_UI.hComboWorld, SW_HIDE); ShowWindow(g_UI.hComboModSource, SW_HIDE);
        ShowWindow(g_UI.hVersionList, SW_SHOW);
        g_UI.listHint = g_UI.versionMods.empty() ? L"mods 文件夹为空" : L"没有匹配的 Mod";
        FillVersionList();
    } else {
        ShowWindow(g_UI.hVersionSearch, SW_HIDE);
        ShowWindow(g_UI.hSearch, SW_HIDE); ShowWindow(g_UI.hBtnSearch, SW_HIDE);
        ShowWindow(g_UI.hComboWorld, SW_HIDE); ShowWindow(g_UI.hComboModSource, SW_HIDE);
        ShowWindow(g_UI.hVersionList, SW_HIDE);
    }
    LayoutControls(hWnd); InvalidateRect(hWnd, NULL, TRUE);
}

// ===========================================================================
// 详情页数据
// ===========================================================================
void PaintMain(HWND hWnd) {
    PAINTSTRUCT ps; HDC hdc = BeginPaint(hWnd, &ps);
    RECT rcClient; GetClientRect(hWnd, &rcClient);
    int W = (int)lround((double)rcClient.right / (double)g_scale);
    int H = (int)lround((double)rcClient.bottom / (double)g_scale);

    FillRectColor(hdc, rcClient, RGB(252, 252, 252)); SetBkMode(hdc, TRANSPARENT);
    FillRectColor(hdc, Px4(0, 0, W, NAVBAR_HEIGHT), RGB(245, 246, 248));
    FillRectColor(hdc, Px4(0, NAVBAR_HEIGHT - 1, W, NAVBAR_HEIGHT), RGB(220, 222, 226));

    const WCHAR* navNames[4] = { L"启动", L"下载", L"设置", L"更多" };
    for (int i = 0; i < 4; ++i) {
        bool active = false;
        if (i < 3) active = (g_UI.curPage == i) ||
                      ((g_UI.curPage == PAGE_VERSION_SELECT || g_UI.curPage == PAGE_VERSION_SETTINGS) && i == 0) ||
                      ((g_UI.curPage == PAGE_DETAIL || g_UI.curPage == PAGE_MOD_DETAIL) && i == 1);
        else active = (g_UI.curPage == PAGE_MORE);
        bool hover = (g_UI.hovNav == i);
        COLORREF c = active ? RGB(40, 40, 40) : (hover ? RGB(80, 80, 80) : RGB(120, 120, 120));
        DrawTextLine(hdc, navNames[i], Px(g_UI.rcNav[i]), c, g_UI.hFontNav, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (active) {
            HPEN pen = CreatePen(PS_SOLID, S(3), RGB(60, 130, 200));
            HGDIOBJ op = SelectObject(hdc, pen);
            MoveToEx(hdc, S(g_UI.rcNav[i].left + 20), S(NAVBAR_HEIGHT - 2), NULL);
            LineTo(hdc, S(g_UI.rcNav[i].right - 20), S(NAVBAR_HEIGHT - 2));
            SelectObject(hdc, op); DeleteObject(pen);
        }
    }

    switch (g_UI.curPage) {
        case PAGE_LAUNCH:          PaintLaunchPage(hdc, W, H); break;
        case PAGE_DOWNLOAD:        PaintDownloadPage(hdc, W, H); break;
        case PAGE_OPTIONS:         PaintOptionsPage(hdc, W, H); break;
        case PAGE_PROGRESS:        PaintProgressPage(hdc, W, H); break;
        case PAGE_DETAIL:          PaintDetailPage(hdc, W); break;
        case PAGE_VERSION_SELECT:  PaintVersionSelectPage(hdc, W, H); break;
        case PAGE_VERSION_SETTINGS:PaintVersionSettingsPage(hdc, W, H); break;
        case PAGE_MOD_DETAIL:      PaintModDetailPage(hdc, W, H); break;
        case PAGE_MORE:            PaintMorePage(hdc, W, H); break;
        default: break;
    }
    EndPaint(hWnd, &ps);
}

// ===========================================================================
// 列表项自绘
// ===========================================================================
LRESULT CALLBACK MainProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            EnsureScale();
            g_UI.curPage = PAGE_LAUNCH; g_UI.moreTab = MORE_TAB_HELP; g_UI.hovMoreTab = -1; g_UI.hovHelpItem = -1;
            g_UI.hovNewsItem = -1; g_UI.dlTab = DL_TAB_VANILLA; g_UI.verCat = VC_VANILLA;
            g_UI.hovNav = -1; g_UI.hovVerCat = -1; g_UI.returnPage = PAGE_LAUNCH; g_UI.pendingLoaderType = PL_NONE;
            g_UI.modDetailKind = MK_MOD; g_UI.modDetailLoading = false;
            g_UI.launchingGame = FALSE; g_UI.settingsTab = 0; g_UI.hovSetTab = -1;
            g_UI.javaExpanded = false; g_UI.javaScroll = 0; g_UI.hovJavaRow = -1;
            g_UI.hovJavaHeader = FALSE;
            g_UI.hovSkinMode = -1; g_UI.hovSkinRow = -1;

            g_UI.hFontNav = CreateUIFont(-16, FALSE); g_UI.hFontTitle = CreateUIFont(-22, TRUE);
            g_UI.hFontUI = CreateUIFont(-14, FALSE); g_UI.hFontSmall = CreateUIFont(-12, FALSE);
            g_UI.hFontBtn = CreateUIFont(-16, TRUE); g_UI.hFontBig = CreateUIFont(-40, TRUE);

            // 1.6.1.2：玩家名使用普通输入框
            g_UI.hEditName = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"Steve",
                                             WS_CHILD | ES_AUTOHSCROLL,
                                             0, 0, 10, 10, hWnd, (HMENU)101, g_App.hInstance, NULL);
            SendMessageW(g_UI.hEditName, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            SendMessageW(g_UI.hEditName, EM_SETLIMITTEXT, 16, 0);

            g_UI.hVersionList = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_OWNERDRAWFIXED | LVS_NOCOLUMNHEADER | LVS_SHOWSELALWAYS, 0, 0, 10, 10, hWnd, (HMENU)103, g_App.hInstance, NULL);
            ListView_SetExtendedListViewStyle(g_UI.hVersionList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER); SendMessageW(g_UI.hVersionList, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            LVCOLUMNW col = { LVCF_WIDTH | LVCF_TEXT, 0, 400, (LPWSTR)L"项目" }; ListView_InsertColumn(g_UI.hVersionList, 0, &col);
            ListView_SetImageList(g_UI.hVersionList, ImageList_Create(1, S(58), ILC_COLOR32, 1, 1), LVSIL_SMALL);

            g_UI.hSearch = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, hWnd, (HMENU)401, g_App.hInstance, NULL);
            SendMessageW(g_UI.hSearch, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE); SendMessageW(g_UI.hSearch, EM_SETCUEBANNER, TRUE, (LPARAM)L"输入内容...");
            g_searchOldProc = (WNDPROC)SetWindowLongPtrW(g_UI.hSearch, GWLP_WNDPROC, (LONG_PTR)SearchEditProc);
            g_UI.hBtnSearch = CreateWindowExW(0, L"BUTTON", L"搜索", WS_CHILD | BS_PUSHBUTTON, 0, 0, 10, 10, hWnd, (HMENU)402, g_App.hInstance, NULL); SendMessageW(g_UI.hBtnSearch, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            g_UI.hComboWorld = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL, 0, 0, 10, 10, hWnd, (HMENU)404, g_App.hInstance, NULL); SendMessageW(g_UI.hComboWorld, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);

            // 1.6.2.1：社区内容来源切换
            g_UI.hComboModSource = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 10, 10, hWnd, (HMENU)218, g_App.hInstance, NULL);
            SendMessageW(g_UI.hComboModSource, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            SendMessageW(g_UI.hComboModSource, CB_ADDSTRING, 0, (LPARAM)L"来源：Modrinth");
            SendMessageW(g_UI.hComboModSource, CB_ADDSTRING, 0, (LPARAM)L"来源：CurseForge");

            g_UI.hVersionSearch = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, hWnd, (HMENU)405, g_App.hInstance, NULL);
            SendMessageW(g_UI.hVersionSearch, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            SendMessageW(g_UI.hVersionSearch, EM_SETCUEBANNER, TRUE, (LPARAM)L"搜索版本...");

            g_UI.hComboIsolation = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 10, 10, hWnd, (HMENU)210, g_App.hInstance, NULL); SendMessageW(g_UI.hComboIsolation, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            SendMessageW(g_UI.hComboIsolation, CB_ADDSTRING, 0, (LPARAM)L"隔离所有版本"); SendMessageW(g_UI.hComboIsolation, CB_ADDSTRING, 0, (LPARAM)L"关闭版本隔离");

            g_UI.hComboVisibility = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 10, 10, hWnd, (HMENU)211, g_App.hInstance, NULL); SendMessageW(g_UI.hComboVisibility, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            SendMessageW(g_UI.hComboVisibility, CB_ADDSTRING, 0, (LPARAM)L"启动后最小化"); SendMessageW(g_UI.hComboVisibility, CB_ADDSTRING, 0, (LPARAM)L"启动后关闭启动器"); SendMessageW(g_UI.hComboVisibility, CB_ADDSTRING, 0, (LPARAM)L"启动后保持不变");

            g_UI.hComboSource = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 10, 10, hWnd, (HMENU)204, g_App.hInstance, NULL); SendMessageW(g_UI.hComboSource, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            SendMessageW(g_UI.hComboSource, CB_ADDSTRING, 0, (LPARAM)L"自动"); SendMessageW(g_UI.hComboSource, CB_ADDSTRING, 0, (LPARAM)L"仅官方源"); SendMessageW(g_UI.hComboSource, CB_ADDSTRING, 0, (LPARAM)L"仅 BMCLAPI 镜像");

            g_UI.hComboComSource = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 10, 10, hWnd, (HMENU)212, g_App.hInstance, NULL); SendMessageW(g_UI.hComboComSource, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            SendMessageW(g_UI.hComboComSource, CB_ADDSTRING, 0, (LPARAM)L"自动"); SendMessageW(g_UI.hComboComSource, CB_ADDSTRING, 0, (LPARAM)L"仅官方源"); SendMessageW(g_UI.hComboComSource, CB_ADDSTRING, 0, (LPARAM)L"仅 MCIM 镜像");

            g_UI.hComboHomeNews = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 10, 10, hWnd, (HMENU)214, g_App.hInstance, NULL); SendMessageW(g_UI.hComboHomeNews, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            SendMessageW(g_UI.hComboHomeNews, CB_ADDSTRING, 0, (LPARAM)L"空白"); SendMessageW(g_UI.hComboHomeNews, CB_ADDSTRING, 0, (LPARAM)L"资讯");

            g_UI.hEditMemory = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"2048", WS_CHILD | ES_AUTOHSCROLL | ES_NUMBER, 0, 0, 10, 10, hWnd, (HMENU)206, g_App.hInstance, NULL); SendMessageW(g_UI.hEditMemory, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE); SendMessageW(g_UI.hEditMemory, EM_SETLIMITTEXT, 6, 0);
            g_UI.hEditThreads = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"64", WS_CHILD | ES_AUTOHSCROLL | ES_NUMBER, 0, 0, 10, 10, hWnd, (HMENU)213, g_App.hInstance, NULL); SendMessageW(g_UI.hEditThreads, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE); SendMessageW(g_UI.hEditThreads, EM_SETLIMITTEXT, 3, 0);
            g_UI.hEditCustomInfo = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"SimpleCraft Launcher", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, hWnd, (HMENU)215, g_App.hInstance, NULL); SendMessageW(g_UI.hEditCustomInfo, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE); SendMessageW(g_UI.hEditCustomInfo, EM_SETLIMITTEXT, 255, 0);
            g_UI.hEditJava8 = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, hWnd, (HMENU)221, g_App.hInstance, NULL); SendMessageW(g_UI.hEditJava8, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE); g_UI.hBtnBrowse8 = CreateWindowExW(0, L"BUTTON", L"浏览...", WS_CHILD | BS_PUSHBUTTON, 0, 0, 10, 10, hWnd, (HMENU)431, g_App.hInstance, NULL); SendMessageW(g_UI.hBtnBrowse8, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            g_UI.hEditJava17 = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, hWnd, (HMENU)222, g_App.hInstance, NULL); SendMessageW(g_UI.hEditJava17, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE); g_UI.hBtnBrowse17 = CreateWindowExW(0, L"BUTTON", L"浏览...", WS_CHILD | BS_PUSHBUTTON, 0, 0, 10, 10, hWnd, (HMENU)432, g_App.hInstance, NULL); SendMessageW(g_UI.hBtnBrowse17, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            g_UI.hEditJava21 = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, hWnd, (HMENU)223, g_App.hInstance, NULL); SendMessageW(g_UI.hEditJava21, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE); g_UI.hBtnBrowse21 = CreateWindowExW(0, L"BUTTON", L"浏览...", WS_CHILD | BS_PUSHBUTTON, 0, 0, 10, 10, hWnd, (HMENU)433, g_App.hInstance, NULL); SendMessageW(g_UI.hBtnBrowse21, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            g_UI.hEditJvm = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, hWnd, (HMENU)205, g_App.hInstance, NULL); SendMessageW(g_UI.hEditJvm, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);

            g_UI.hBtnOpenData = CreateWindowExW(0, L"BUTTON", L"打开数据目录", WS_CHILD | BS_PUSHBUTTON, 0, 0, 10, 10, hWnd, (HMENU)442, g_App.hInstance, NULL);
            SendMessageW(g_UI.hBtnOpenData, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            g_UI.hBtnOpenLog = CreateWindowExW(0, L"BUTTON", L"打开日志目录", WS_CHILD | BS_PUSHBUTTON, 0, 0, 10, 10, hWnd, (HMENU)443, g_App.hInstance, NULL);
            SendMessageW(g_UI.hBtnOpenLog, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            g_UI.hBtnRestoreDefaults = CreateWindowExW(0, L"BUTTON", L"恢复默认设置", WS_CHILD | BS_PUSHBUTTON, 0, 0, 10, 10, hWnd, (HMENU)444, g_App.hInstance, NULL);
            SendMessageW(g_UI.hBtnRestoreDefaults, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);

            // 1.6.2.0：游戏窗口大小 / 全屏 / 皮肤
            g_UI.hEditGameW = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"854", WS_CHILD | ES_AUTOHSCROLL | ES_NUMBER, 0, 0, 10, 10, hWnd, (HMENU)215, g_App.hInstance, NULL);
            SendMessageW(g_UI.hEditGameW, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE); SendMessageW(g_UI.hEditGameW, EM_SETLIMITTEXT, 5, 0);
            g_UI.hEditGameH = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"480", WS_CHILD | ES_AUTOHSCROLL | ES_NUMBER, 0, 0, 10, 10, hWnd, (HMENU)216, g_App.hInstance, NULL);
            SendMessageW(g_UI.hEditGameH, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE); SendMessageW(g_UI.hEditGameH, EM_SETLIMITTEXT, 5, 0);
            g_UI.hComboFullscreen = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 10, 10, hWnd, (HMENU)217, g_App.hInstance, NULL);
            SendMessageW(g_UI.hComboFullscreen, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);
            SendMessageW(g_UI.hComboFullscreen, CB_ADDSTRING, 0, (LPARAM)L"窗口化");
            SendMessageW(g_UI.hComboFullscreen, CB_ADDSTRING, 0, (LPARAM)L"全屏");
            g_UI.hBtnSkinAdd = CreateWindowExW(0, L"BUTTON", L"选择皮肤文件...", WS_CHILD | BS_PUSHBUTTON, 0, 0, 10, 10, hWnd, (HMENU)451, g_App.hInstance, NULL);
            SendMessageW(g_UI.hBtnSkinAdd, WM_SETFONT, (WPARAM)g_UI.hFontUI, TRUE);

            LoadSettingsToControls(); RefreshVersionList(); RefreshWorldCombo(); SwitchPage(hWnd, PAGE_LAUNCH);
            Java_ScanAsync(hWnd);
            EnsureNewsLoaded();   // 1.5.8.0：资讯模式才真正发起请求
            return 0;
        }

        case WM_SIZE: LayoutControls(hWnd); InvalidateRect(hWnd, NULL, FALSE); return 0;
        case WM_PAINT: PaintMain(hWnd); return 0;
        case WM_ERASEBKGND: return 1;

        case WM_GETMINMAXINFO: {
            MINMAXINFO* mm = (MINMAXINFO*)lParam; int mw = S(860), mh = S(600);
            RECT wa; if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0)) {
                int ww = wa.right - wa.left, wh = wa.bottom - wa.top;
                if (mw > ww) mw = ww; if (mh > wh) mh = wh;
            }
            mm->ptMinTrackSize.x = mw; mm->ptMinTrackSize.y = mh;
            return 0;
        }

        case WM_CLOSE:
            if (Progress_IsActive() && !g_UI.closingForGame) {
                if (MessageBoxW(hWnd, L"任务进行中，确定退出？", L"确认", MB_YESNO | MB_ICONWARNING) != IDYES) return 0;
                Progress_RequestCancel();
            }
            DestroyWindow(hWnd); return 0;

        case WM_LBUTTONDOWN: {
            POINT raw = { (short)LOWORD(lParam), (short)HIWORD(lParam) }, pt = ToLogical(raw);
            const int navPage[4] = { PAGE_LAUNCH, PAGE_DOWNLOAD, PAGE_OPTIONS, PAGE_MORE };
            for (int i = 0; i < 4; ++i) if (PtIn(g_UI.rcNav[i], pt)) { if (Progress_IsActive()) return 0; if (g_UI.curPage != navPage[i]) SwitchPage(hWnd, navPage[i]); return 0; }

            if (g_UI.curPage == PAGE_LAUNCH) {
                if (PtIn(g_UI.rcLaunchBtn, pt)) { OnLaunchClick(hWnd); return 0; }
                if (PtIn(g_UI.rcVerSelectBtn, pt)) { SwitchPage(hWnd, PAGE_VERSION_SELECT); return 0; }
                if (HomeSelectedVersionValid() && PtIn(g_UI.rcVerSetBtn, pt)) { SwitchPage(hWnd, PAGE_VERSION_SETTINGS); return 0; }
                if (g_Settings.homeNewsMode == 1 && g_NewsState == 2) {
                    for (int i = 0; i < (int)g_News.size() && i < NEWS_MAX; ++i)
                        if (PtIn(g_UI.rcNewsItem[i], pt)) { ShellExecuteW(NULL, L"open", g_News[i].url.c_str(), NULL, NULL, SW_SHOWNORMAL); return 0; }
                }
            } else if (g_UI.curPage == PAGE_OPTIONS) {
                for (int i = 0; i < 3; ++i) {
                    if (PtIn(g_UI.rcSetTab[i], pt)) {
                        bool changed = (g_UI.settingsTab != i);
                        g_UI.settingsTab = i;
                        if (i == 1) {
                            // 每次进入“游戏”页自动扫描，并默认折叠
                            g_UI.javaExpanded = false;
                            Java_ScanAsync(hWnd);
                        }
                        if (changed) {
                            LayoutControls(hWnd); UpdateSettingsTabVisibility();
                            InvalidateRect(hWnd, NULL, TRUE);
                        }
                        return 0;
                    }
                }
                if (g_UI.settingsTab == 1) {
                    for (int i = 0; i < 2; ++i) {
                        if (PtIn(g_UI.rcSkinMode[i], pt)) {
                            if (g_Settings.skinMode != i) {
                                g_Settings.skinMode = i;
                                if (i == 1 && g_Settings.skinName.empty() && !g_Settings.skinList.empty())
                                    g_Settings.skinName = g_Settings.skinList[0];
                                Settings_Save();
                                LayoutControls(hWnd); UpdateSettingsTabVisibility();
                                InvalidateRect(hWnd, NULL, TRUE);
                            }
                            return 0;
                        }
                    }
                    if (g_Settings.skinMode == 1) {
                        for (int i = 0; i < 5; ++i) {
                            if (i >= (int)g_Settings.skinList.size()) break;
                            if (PtIn(g_UI.rcSkinRow[i], pt)) {
                                g_Settings.skinName = g_Settings.skinList[i];
                                Settings_Save();
                                InvalidateRect(hWnd, NULL, TRUE);
                                SetStatus(hWnd, L"当前皮肤：" + g_Settings.skinName);
                                return 0;
                            }
                        }
                    }
                    if (PtIn(g_UI.rcJavaHeader, pt)) {
                        g_UI.javaExpanded = !g_UI.javaExpanded;
                        LayoutControls(hWnd);
                        UpdateSettingsTabVisibility();
                        InvalidateRect(hWnd, NULL, TRUE);
                        return 0;
                    }
                    if (g_UI.javaExpanded) {
                        for (int i = 0; i < 5; ++i) {
                            int idx = g_UI.javaScroll + i;
                            if (idx >= (int)g_UI.javaList.size()) break;
                            if (PtIn(g_UI.rcJavaRow[i], pt)) {
                                std::wstring arg = L"/select,\"" + g_UI.javaList[idx].path + L"\"";
                                ShellExecuteW(NULL, L"open", L"explorer.exe", arg.c_str(), NULL, SW_SHOWNORMAL);
                                return 0;
                            }
                        }
                    }
                }
            } else if (g_UI.curPage == PAGE_VERSION_SELECT) {
                if (PtIn(g_UI.rcVerBack, pt)) { SwitchPage(hWnd, PAGE_LAUNCH); return 0; }
                for (int i = 0; i < VC_COUNT; ++i) if (PtIn(g_UI.rcVerCat[i], pt)) { if (g_UI.verCat != i) { g_UI.verCat = i; RefreshVersionSelectPage(hWnd); } return 0; }
            } else if (g_UI.curPage == PAGE_VERSION_SETTINGS) {
                if (PtIn(g_UI.rcVsBack, pt)) { SwitchPage(hWnd, PAGE_LAUNCH); return 0; }
                for (int i = 0; i < 2; ++i) {
                    if (PtIn(g_UI.rcVsTab[i], pt)) {
                        if (i == 1 && !VersionSettingsModded()) { SetStatus(hWnd, L"原版版本没有 Mod 管理。"); return 0; }
                        g_UI.versionSetTab = i;
                        g_UI.versionModFilter.clear();
                        SetWindowTextW(g_UI.hVersionSearch, L"");
                        RefreshVersionMods();
                        bool showMods = (i == 1 && VersionSettingsModded());
                        ShowWindow(g_UI.hVersionSearch, showMods ? SW_SHOW : SW_HIDE);
                        ShowWindow(g_UI.hVersionList, showMods ? SW_SHOW : SW_HIDE);
                        if (showMods) {
                            g_UI.listHint = g_UI.versionMods.empty() ? L"mods 文件夹为空" : L"没有匹配的 Mod";
                            FillVersionList(); InvalidateRect(g_UI.hVersionList, NULL, TRUE);
                        }
                        LayoutControls(hWnd);
                        InvalidateRect(hWnd, NULL, FALSE);
                        return 0;
                    }
                }
                if (g_UI.versionSetTab == 1) return 0;

                auto openFolder = [&](const std::wstring& dir) {
                    EnsureFolder(dir);
                    if (DirExists(dir)) ShellExecuteW(NULL, L"open", dir.c_str(), NULL, NULL, SW_SHOWNORMAL);
                    else MessageBoxW(hWnd, L"文件夹不存在。", L"提示", MB_OK);
                };
                if (!g_Settings.selectedVersion.empty()) {
                    std::wstring root = AbsPath(ActiveGameRootUI());
                    if (PtIn(g_UI.rcVsOpenDir, pt))     { openFolder(AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + g_Settings.selectedVersion)); return 0; }
                    if (PtIn(g_UI.rcVsFolderSaves, pt)) { openFolder(root + L"\\saves"); return 0; }
                    if (PtIn(g_UI.rcVsFolderMods, pt))  { openFolder(root + L"\\mods"); return 0; }
                    if (PtIn(g_UI.rcVsFolderShots, pt)) { openFolder(root + L"\\screenshots"); return 0; }
                }
                if (PtIn(g_UI.rcVsFixAssets, pt)) {
                    if (!g_Settings.selectedVersion.empty()) {
                        if (Progress_IsActive()) return 0;
                        std::wstring* ver = new std::wstring(g_Settings.selectedVersion);
                        g_UI.progressTaskId = L"校验并补全";
                        g_UI.progressMode = PM_DOWNLOAD;
                        g_UI.returnPage = PAGE_VERSION_SETTINGS;
                        Progress_Begin(PM_DOWNLOAD);
                        Progress_SetTask(L"准备校验...");
                        SwitchPage(hWnd, PAGE_PROGRESS);
                        HANDLE h = CreateThread(NULL, 0, VerifyAndFixThread, ver, 0, NULL);
                        if (h) CloseHandle(h); else { delete ver; Progress_Finish(FALSE); }
                    } else {
                        MessageBoxW(hWnd, L"请先选择一个版本。", L"提示", MB_OK);
                    }
                    return 0;
                }
                if (PtIn(g_UI.rcVsExportScript, pt)) {
                    if (g_Settings.selectedVersion.empty()) { MessageBoxW(hWnd, L"请先选择一个版本。", L"提示", MB_OK); return 0; }
                    std::wstring java = Java_GetOrDownload(g_Settings.selectedVersion);
                    if (java.empty()) { MessageBoxW(hWnd, L"未找到可用的 Java，无法导出启动脚本。", L"导出失败", MB_OK | MB_ICONERROR); return 0; }
                    if (Game_ExportLaunchScript(g_Settings.selectedVersion, java))
                        MessageBoxW(hWnd, (L"启动脚本已导出：\n" + AbsPath(FILE_LATEST_LAUNCH)).c_str(), L"导出成功", MB_OK);
                    else
                        MessageBoxW(hWnd, L"导出启动脚本失败，请查看日志。", L"导出失败", MB_OK | MB_ICONERROR);
                    return 0;
                }
                if (PtIn(g_UI.rcVsDelete, pt)) {
                    if (!g_Settings.selectedVersion.empty() && MessageBoxW(hWnd, L"确定删除当前版本？\n\n存档、Mod、资源包和配置会先备份到 Minecraft\\backup，再删除版本文件。", L"确认", MB_YESNO | MB_ICONWARNING) == IDYES) {
                        if (Downloader_DeleteVersion(g_Settings.selectedVersion)) {
                            g_Settings.selectedVersion.clear(); Settings_Save(); RefreshVersionList();
                            SetStatus(hWnd, L"版本已删除，玩家数据已备份。"); SwitchPage(hWnd, PAGE_LAUNCH);
                        } else {
                            MessageBoxW(hWnd, L"备份玩家数据失败，版本未删除。请查看日志。", L"删除失败", MB_OK | MB_ICONERROR);
                        }
                    }
                    return 0;
                }
            } else if (g_UI.curPage == PAGE_DOWNLOAD) {
                for (int i = 0; i < DL_TAB_COUNT; ++i) {
                    if (PtIn(g_UI.rcDlTab[i], pt)) {
                        if (g_UI.dlTab != i) {
                            g_UI.dlTab = i; RefreshDownloadTab(hWnd); LayoutControls(hWnd);
                            SetStatus(hWnd, IsCommunityTab() ? Format(L"%ls：输入内容...", Modrinth_KindName(TabKind())) : L"原版游戏列表");
                            if (i == DL_TAB_DATA) RefreshWorldCombo(); if (IsCommunityTab()) TriggerSearch(hWnd, false);
                        }
                        return 0;
                    }
                }
            } else if (g_UI.curPage == PAGE_MORE) {
                for (int i = 0; i < MORE_TAB_COUNT; ++i) if (PtIn(g_UI.rcMoreTab[i], pt)) { if (g_UI.moreTab != i) { g_UI.moreTab = i; InvalidateRect(hWnd, NULL, TRUE); } return 0; }
                if (g_UI.moreTab == MORE_TAB_HELP) {
                    for (int i = 0; i < HOME_HELP_COUNT; ++i)
                        if (PtIn(g_UI.rcHelpItem[i], pt)) { ShellExecuteW(NULL, L"open", kHelpEntries[i].url, NULL, NULL, SW_SHOWNORMAL); return 0; }
                }
            } else if (g_UI.curPage == PAGE_PROGRESS) {
                if (PtIn(g_UI.rcProgressBack, pt)) {
                    if (g_UI.cancelThenReturn) return 0;
                    if (Progress_IsActive()) {
                        if (MessageBoxW(hWnd, L"任务还在进行。\n\n停止任务并返回？\n未完成的文件会被清理，已完成的文件会保留。",
                                        L"停止任务", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return 0;
                        // 返回页立刻切换，后台线程收到取消后停止并清理 .part 分片；
                        // 旧任务结束前再次点下载会被“已有任务进行中”挡住，不会和清理过程抢文件。
                        g_UI.cancelThenReturn = TRUE;
                        Progress_RequestCancel();
                        SetStatus(hWnd, L"正在停止任务并清理未完成文件...");
                        SwitchPage(hWnd, g_UI.returnPage);
                        InvalidateRect(hWnd, NULL, TRUE);
                        return 0;
                    }
                    SwitchPage(hWnd, g_UI.returnPage); return 0;
                }
            } else if (g_UI.curPage == PAGE_DETAIL) {
                if (PtIn(g_UI.rcDetailBack, pt)) { SwitchPage(hWnd, PAGE_DOWNLOAD); return 0; }
                if (PtIn(g_UI.rcDetailDownload, pt)) {
                    if (Downloader_IsVersionDownloaded(g_UI.detailMcVersion)) {
                        if (MessageBoxW(hWnd, L"确定删除该版本？\n\n存档、Mod、资源包和配置会先备份到 Minecraft\\backup。", L"确认", MB_YESNO | MB_ICONWARNING) == IDYES) {
                            if (Downloader_DeleteVersion(g_UI.detailMcVersion)) {
                                if (g_Settings.selectedVersion == g_UI.detailMcVersion) { g_Settings.selectedVersion.clear(); Settings_Save(); }
                                RefreshVersionList(); FillVersionList(); SwitchPage(hWnd, PAGE_DOWNLOAD);
                            } else {
                                MessageBoxW(hWnd, L"备份玩家数据失败，版本未删除。请查看日志。", L"删除失败", MB_OK | MB_ICONERROR);
                            }
                        }
                    } else {
                        for (size_t i = 0; i < g_UiVersions.size(); ++i) if (g_UiVersions[i].id == g_UI.detailMcVersion) {
                            g_UI.downloadingVersionId = g_UI.detailMcVersion;
                            // 1.6.4.0：下载完成后不再自动启动，但会自动选中该版本；
                            // 下载结束直接回启动页，按钮上显示的就是刚下好的版本。
                            StartTask(hWnd, g_UiVersions[i].id, g_UiVersions[i].url, FALSE, PAGE_LAUNCH);
                            break;
                        }
                    }
                    return 0;
                }
                RECT rcClient; GetClientRect(hWnd, &rcClient); int W = (int)lround((double)rcClient.right / (double)g_scale); DetailRows rows = ComputeDetailRows(W);
                for (int i = 0; i < 4; ++i) {
                    if (PtIn(rows.header[i], pt)) {
                        DetailInfo info = GetDetailInfo(i);
                        if (info.canExpand && !info.installed && !info.conflict) { g_UI.detailExpanded[i] = !g_UI.detailExpanded[i]; InvalidateRect(hWnd, NULL, TRUE); }
                        return 0;
                    }
                    if (rows.hasSub[i] && PtIn(rows.sub[i], pt)) { ToggleDetailInstall(hWnd, i); return 0; }
                }
            } else if (g_UI.curPage == PAGE_MOD_DETAIL) {
                // 1.6.2.1：简介滚动条
                if (g_UI.rcModScrollThumb.right > 0 && PtIn(g_UI.rcModScrollTrack, pt)) {
                    int bodyH = g_UI.rcModBody.bottom - g_UI.rcModBody.top;
                    int maxScroll = g_UI.modDetailBodyH - bodyH;
                    if (maxScroll < 0) maxScroll = 0;
                    if (PtIn(g_UI.rcModScrollThumb, pt)) {
                        g_UI.draggingModScroll = TRUE;
                        g_UI.dragModScrollGrab = pt.y - g_UI.rcModScrollThumb.top;
                        SetCapture(hWnd);
                    } else {
                        int pageStep = bodyH - 30;
                        if (pt.y < g_UI.rcModScrollThumb.top) g_UI.modDetailScroll -= pageStep;
                        else g_UI.modDetailScroll += pageStep;
                        if (g_UI.modDetailScroll < 0) g_UI.modDetailScroll = 0;
                        if (g_UI.modDetailScroll > maxScroll) g_UI.modDetailScroll = maxScroll;
                    }
                    InvalidateRect(hWnd, NULL, FALSE);
                    return 0;
                }
                if (PtIn(g_UI.rcModBack, pt)) { SwitchPage(hWnd, PAGE_DOWNLOAD); return 0; }
                if (PtIn(g_UI.rcModOpenBrowser, pt)) {
                    // 1.6.2.1：优先用详情页里给出的真实地址（CurseForge 走 curseforge.com）
                    if (!g_UI.modDetail.webUrl.empty()) {
                        ShellExecuteW(NULL, L"open", g_UI.modDetail.webUrl.c_str(), NULL, NULL, SW_SHOWNORMAL);
                        return 0;
                    }
                    std::wstring slug = g_UI.modDetail.slug.empty() ? g_UI.modDetail.id : g_UI.modDetail.slug;
                    const WCHAR* typeStr = L"mod";
                    switch (g_UI.modDetailKind) {
                        case MK_MOD: typeStr = L"mod"; break; case MK_MODPACK: typeStr = L"modpack"; break;
                        case MK_DATAPACK: typeStr = L"datapack"; break; case MK_RESOURCEPACK: typeStr = L"resourcepack"; break; case MK_SHADER: typeStr = L"shader"; break;
                    }
                    if (!slug.empty()) { std::wstring url = std::wstring(L"https://modrinth.com/") + typeStr + L"/" + slug; ShellExecuteW(NULL, L"open", url.c_str(), NULL, NULL, SW_SHOWNORMAL); }
                    return 0;
                }
                const ModrinthVersionInfo* vers[4] = { &g_UI.modDetail.forgeLatest, &g_UI.modDetail.fabricLatest, &g_UI.modDetail.neoforgeLatest, &g_UI.modDetail.optiFineLatest };
                bool has[4] = { g_UI.modDetail.hasForge, g_UI.modDetail.hasFabric, g_UI.modDetail.hasNeoForge, g_UI.modDetail.hasOptiFine };
                // 1.6.4.0：资源包没有加载器区分，详情页只保留“通用版本”一行。
                int loaderRows = (g_UI.modDetailKind == MK_RESOURCEPACK) ? 1 : 4;
                for (int i = 0; i < loaderRows; ++i) {
                    if (!has[i] && !(g_UI.modDetailKind == MK_RESOURCEPACK && i == 0)) continue;
                    RECT rowPx = Px(g_UI.rcModLoaderBtn[i]), btnPx = { rowPx.right - S(116), rowPx.top + S(13), rowPx.right - S(20), rowPx.bottom - S(13) };
                    if (PtIn(btnPx, raw)) {
                        const ModrinthVersionInfo* v = vers[i];
                        if (v->downloadUrl.empty()) { MessageBoxW(hWnd, L"该版本没有可下载的文件。", L"提示", MB_OK | MB_ICONWARNING); return 0; }
                        if (Progress_IsActive()) { MessageBoxW(hWnd, L"已有任务进行中。", L"提示", MB_OK); return 0; }

                        g_UI.progressTaskId = v->filename.empty() ? L"下载内容" : v->filename;
                        g_UI.progressMode = PM_MOD_DOWNLOAD;
                        g_UI.returnPage = PAGE_MOD_DETAIL;
                        Progress_Begin(PM_MOD_DOWNLOAD);
                        Progress_SetTask(L"准备下载...");
                        SwitchPage(hWnd, PAGE_PROGRESS);
                        std::wstring renameTo = BuildDownloadDisplayName(g_UI.modDetail, *v, g_UI.modDetailKind);
                        if (!Modrinth_DownloadFileAsync(v->downloadUrl, v->filename, v->sha1, v->size, g_UI.modDetailKind, g_UI.worldName, ActiveGameRootUI(), hWnd, renameTo)) {
                            MessageBoxW(hWnd, L"无法启动下载。", L"错误", MB_OK);
                            Progress_Finish(FALSE);
                        }
                        return 0;
                    }
                }
                return 0;
            }
            return 0;
        }

        case WM_LBUTTONUP:
            if (g_UI.draggingModScroll) {
                g_UI.draggingModScroll = FALSE;
                ReleaseCapture();
                InvalidateRect(hWnd, NULL, FALSE);
                return 0;
            }
            break;

        case WM_MOUSEMOVE: {
            POINT raw = { (short)LOWORD(lParam), (short)HIWORD(lParam) }, pt = ToLogical(raw);
            if (g_UI.draggingModScroll && g_UI.curPage == PAGE_MOD_DETAIL) {
                int bodyH = g_UI.rcModBody.bottom - g_UI.rcModBody.top;
                int maxScroll = g_UI.modDetailBodyH - bodyH; if (maxScroll < 0) maxScroll = 0;
                int thumbH = g_UI.rcModScrollThumb.bottom - g_UI.rcModScrollThumb.top;
                int travel = bodyH - 4 - thumbH;
                if (travel > 0 && maxScroll > 0) {
                    int y = pt.y - g_UI.dragModScrollGrab - (g_UI.rcModBody.top + 2);
                    g_UI.modDetailScroll = (int)((long long)y * maxScroll / travel);
                    if (g_UI.modDetailScroll < 0) g_UI.modDetailScroll = 0;
                    if (g_UI.modDetailScroll > maxScroll) g_UI.modDetailScroll = maxScroll;
                }
                InvalidateRect(hWnd, NULL, FALSE);
                return 0;
            }
            int oldNav = g_UI.hovNav; BOOL oldL = g_UI.hovLaunch, oldVS = g_UI.hovVerSel, oldVSet = g_UI.hovVerSet;
            int oldSetTab = g_UI.hovSetTab, oldJavaRow = g_UI.hovJavaRow;
            int oldSkinMode = g_UI.hovSkinMode, oldSkinRow = g_UI.hovSkinRow;
            BOOL oldJavaHeader = g_UI.hovJavaHeader;
            int oldNews = g_UI.hovNewsItem, oldMoreTab = g_UI.hovMoreTab, oldHelp = g_UI.hovHelpItem;
            BOOL oldBack = g_UI.hovProgressBack, oldDl = g_UI.hovDetailDownload; int oldCat = g_UI.hovVerCat; BOOL oldVBack = g_UI.hovVerBack;
            BOOL oldVsBack = g_UI.hovVsBack, oldVsFix = g_UI.hovVsFixAssets, oldVsOpen = g_UI.hovVsOpenDir, oldVsDel = g_UI.hovVsDelete;
            BOOL oldModBack = g_UI.hovModBack, oldModOpen = g_UI.hovModOpenBrowser;
            BOOL oldModBtn[4] = { g_UI.hovModLoaderBtn[0], g_UI.hovModLoaderBtn[1], g_UI.hovModLoaderBtn[2], g_UI.hovModLoaderBtn[3] };

            g_UI.hovNav = -1; for (int i = 0; i < 4; ++i) if (PtIn(g_UI.rcNav[i], pt)) { g_UI.hovNav = i; break; }
            g_UI.hovSetTab = -1;
            if (g_UI.curPage == PAGE_OPTIONS)
                for (int i = 0; i < 3; ++i) if (PtIn(g_UI.rcSetTab[i], pt)) { g_UI.hovSetTab = i; break; }
            g_UI.hovJavaHeader = (g_UI.curPage == PAGE_OPTIONS && g_UI.settingsTab == 1 && PtIn(g_UI.rcJavaHeader, pt));
            g_UI.hovSkinMode = -1; g_UI.hovSkinRow = -1;
            if (g_UI.curPage == PAGE_OPTIONS && g_UI.settingsTab == 1) {
                for (int i = 0; i < 2; ++i) if (PtIn(g_UI.rcSkinMode[i], pt)) { g_UI.hovSkinMode = i; break; }
                if (g_Settings.skinMode == 1)
                    for (int i = 0; i < 5; ++i) {
                        if (i >= (int)g_Settings.skinList.size()) break;
                        if (PtIn(g_UI.rcSkinRow[i], pt)) { g_UI.hovSkinRow = i; break; }
                    }
            }
            g_UI.hovJavaRow = -1;
            if (g_UI.curPage == PAGE_OPTIONS && g_UI.settingsTab == 1 && g_UI.javaExpanded) {
                for (int i = 0; i < 5; ++i) {
                    if (g_UI.javaScroll + i >= (int)g_UI.javaList.size()) break;
                    if (PtIn(g_UI.rcJavaRow[i], pt)) { g_UI.hovJavaRow = i; break; }
                }
            }
            g_UI.hovLaunch = (g_UI.curPage == PAGE_LAUNCH && PtIn(g_UI.rcLaunchBtn, pt)); g_UI.hovVerSel = (g_UI.curPage == PAGE_LAUNCH && PtIn(g_UI.rcVerSelectBtn, pt)); g_UI.hovVerSet = (g_UI.curPage == PAGE_LAUNCH && PtIn(g_UI.rcVerSetBtn, pt));
            g_UI.hovProgressBack = (g_UI.curPage == PAGE_PROGRESS && PtIn(g_UI.rcProgressBack, pt)); g_UI.hovDetailDownload = (g_UI.curPage == PAGE_DETAIL && PtIn(g_UI.rcDetailDownload, pt));
            g_UI.hovVerCat = -1; if (g_UI.curPage == PAGE_VERSION_SELECT) for (int i = 0; i < VC_COUNT; ++i) if (PtIn(g_UI.rcVerCat[i], pt)) { g_UI.hovVerCat = i; break; }
            g_UI.hovVerBack = (g_UI.curPage == PAGE_VERSION_SELECT && PtIn(g_UI.rcVerBack, pt));
            g_UI.hovVsBack = (g_UI.curPage == PAGE_VERSION_SETTINGS && PtIn(g_UI.rcVsBack, pt));
            g_UI.hovVsFixAssets = (g_UI.curPage == PAGE_VERSION_SETTINGS && PtIn(g_UI.rcVsFixAssets, pt));
            g_UI.hovVsOpenDir = (g_UI.curPage == PAGE_VERSION_SETTINGS && PtIn(g_UI.rcVsOpenDir, pt)); g_UI.hovVsDelete = (g_UI.curPage == PAGE_VERSION_SETTINGS && PtIn(g_UI.rcVsDelete, pt));
            g_UI.hovVsFolderSaves = (g_UI.curPage == PAGE_VERSION_SETTINGS && PtIn(g_UI.rcVsFolderSaves, pt));
            g_UI.hovVsFolderMods  = (g_UI.curPage == PAGE_VERSION_SETTINGS && PtIn(g_UI.rcVsFolderMods, pt));
            g_UI.hovVsFolderShots = (g_UI.curPage == PAGE_VERSION_SETTINGS && PtIn(g_UI.rcVsFolderShots, pt));
            g_UI.hovVsExportScript = (g_UI.curPage == PAGE_VERSION_SETTINGS && PtIn(g_UI.rcVsExportScript, pt));
            g_UI.hovVsTab = -1;
            if (g_UI.curPage == PAGE_VERSION_SETTINGS)
                for (int i = 0; i < 2; ++i) if (PtIn(g_UI.rcVsTab[i], pt)) { g_UI.hovVsTab = i; break; }
            g_UI.hovModBack = (g_UI.curPage == PAGE_MOD_DETAIL && PtIn(g_UI.rcModBack, pt)); g_UI.hovModOpenBrowser = (g_UI.curPage == PAGE_MOD_DETAIL && PtIn(g_UI.rcModOpenBrowser, pt));
            for (int i = 0; i < 4; ++i) {
                if (g_UI.curPage == PAGE_MOD_DETAIL) {
                    RECT rowPx = Px(g_UI.rcModLoaderBtn[i]), btnPx = { rowPx.right - S(116), rowPx.top + S(13), rowPx.right - S(20), rowPx.bottom - S(13) };
                    g_UI.hovModLoaderBtn[i] = PtIn(btnPx, raw);
                } else g_UI.hovModLoaderBtn[i] = FALSE;
            }

            g_UI.hovNewsItem = -1;
            if (g_UI.curPage == PAGE_LAUNCH && g_Settings.homeNewsMode == 1 && g_NewsState == 2)
                for (int i = 0; i < (int)g_News.size() && i < NEWS_MAX; ++i)
                    if (PtIn(g_UI.rcNewsItem[i], pt)) { g_UI.hovNewsItem = i; break; }
            g_UI.hovMoreTab = -1;
            if (g_UI.curPage == PAGE_MORE)
                for (int i = 0; i < MORE_TAB_COUNT; ++i) if (PtIn(g_UI.rcMoreTab[i], pt)) { g_UI.hovMoreTab = i; break; }
            g_UI.hovHelpItem = -1;
            if (g_UI.curPage == PAGE_MORE && g_UI.moreTab == MORE_TAB_HELP)
                for (int i = 0; i < HOME_HELP_COUNT; ++i) if (PtIn(g_UI.rcHelpItem[i], pt)) { g_UI.hovHelpItem = i; break; }

            bool changed = (oldNav != g_UI.hovNav || oldSetTab != g_UI.hovSetTab ||
                            oldSkinMode != g_UI.hovSkinMode || oldSkinRow != g_UI.hovSkinRow ||
                            oldJavaRow != g_UI.hovJavaRow || oldJavaHeader != g_UI.hovJavaHeader ||
                            oldNews != g_UI.hovNewsItem || oldMoreTab != g_UI.hovMoreTab || oldHelp != g_UI.hovHelpItem || oldL != g_UI.hovLaunch || oldVS != g_UI.hovVerSel || oldVSet != g_UI.hovVerSet || oldBack != g_UI.hovProgressBack || oldDl != g_UI.hovDetailDownload || oldCat != g_UI.hovVerCat || oldVBack != g_UI.hovVerBack || oldVsBack != g_UI.hovVsBack || oldVsFix != g_UI.hovVsFixAssets || oldVsOpen != g_UI.hovVsOpenDir || oldVsDel != g_UI.hovVsDelete || oldModBack != g_UI.hovModBack || oldModOpen != g_UI.hovModOpenBrowser);
            for (int i = 0; i < 4; ++i) if (oldModBtn[i] != g_UI.hovModLoaderBtn[i]) changed = true;
            if (changed) InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        case WM_NOTIFY: {
            LPNMHDR nm = (LPNMHDR)lParam;
            if (nm->hwndFrom != g_UI.hVersionList) break;
            if (nm->code == NM_CLICK) {
                LPNMITEMACTIVATE pia = (LPNMITEMACTIVATE)lParam;
                if (pia->iItem < 0) return 0;
                LVITEMW lvi = { LVIF_PARAM, pia->iItem }; ListView_GetItem(g_UI.hVersionList, &lvi);
                int idx = (int)lvi.lParam; if (idx < 0) return 0;

                if (g_UI.curPage == PAGE_VERSION_SETTINGS && g_UI.versionSetTab == 1) {
                    std::wstring filter = StrLower(g_UI.versionModFilter);
                    std::vector<std::wstring> shown;
                    for (size_t i = 0; i < g_UI.versionMods.size(); ++i)
                        if (filter.empty() || StrLower(g_UI.versionMods[i]).find(filter) != std::wstring::npos)
                            shown.push_back(g_UI.versionMods[i]);
                    if (idx >= (int)shown.size()) return 0;
                    RECT itemRc = { 0, 0, 0, 0 };
                    ListView_GetItemRect(g_UI.hVersionList, pia->iItem, &itemRc, LVIR_BOUNDS);
                    if (pia->ptAction.x >= itemRc.left + S(10) && pia->ptAction.x <= itemRc.left + S(74)) {
                        std::wstring name = shown[idx];
                        if (MessageBoxW(hWnd, (L"确定删除 Mod：\n" + name + L"？").c_str(), L"删除 Mod", MB_YESNO | MB_ICONWARNING) == IDYES) {
                            std::wstring path = AbsPath(ActiveGameRootUI() + L"\\mods\\" + name);
                            SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
                            if (DeleteFileW(path.c_str())) {
                                SetStatus(hWnd, L"已删除 Mod：" + name);
                                RefreshVersionMods(); FillVersionList();
                                InvalidateRect(hWnd, NULL, FALSE);
                            } else {
                                MessageBoxW(hWnd, L"删除失败，文件可能正在被游戏占用。", L"删除 Mod", MB_OK | MB_ICONERROR);
                            }
                        }
                    }
                    return 0;
                }

                if (g_UI.curPage == PAGE_VERSION_SELECT) {
                    if (idx >= (int)g_UI.verList.size()) return 0;
                    g_Settings.selectedVersion = g_UI.verList[idx]; Settings_Save();
                    RefreshVersionList(); FillVersionList();
                    SetStatus(hWnd, L"当前版本：" + g_Settings.selectedVersion);
                    InvalidateRect(hWnd, NULL, FALSE);
                    SwitchPage(hWnd, PAGE_LAUNCH);
                    return 0;
                }

                if (g_UI.dlTab == DL_TAB_VANILLA) {
                    const McVersion* vp = VersionFilteredAt(idx);
                    if (vp) OpenDetail(hWnd, vp->id);
                } else {
                    if (idx >= (int)ModList().size()) return 0;
                    const ModrinthProject& m = ModList()[idx];
                    if (g_UI.dlTab == DL_TAB_DATA && g_UI.worldName.empty()) { MessageBoxW(hWnd, L"请先创建一个存档，再安装数据包。", L"提示", MB_OK); return 0; }
                    std::wstring mcver = SelectedMcVersion(); int kind = TabKind();
                    if ((kind == MK_MOD || kind == MK_RESOURCEPACK || kind == MK_SHADER) && g_Settings.versionIsolation == VIM_ALL && g_Settings.selectedVersion.empty()) {
                        MessageBoxW(hWnd, L"请先在启动页选择一个游戏版本，再安装内容。", L"提示", MB_OK); return 0;
                    }
                    g_UI.modDetailKind = kind; g_UI.modDetailLoading = true; g_UI.modDetail = ModrinthProjectDetail{};
                    g_UI.modDetailScroll = 0; g_UI.modDetailBodyH = 0; g_UI.draggingModScroll = FALSE;
                    g_UI.modDetail.title = m.title; g_UI.modDetail.description = m.description;
                    SwitchPage(hWnd, PAGE_MOD_DETAIL); SetStatus(hWnd, Format(L"正在加载 %ls 详情...", m.title.c_str()));
                    Modrinth_FetchProjectDetailAsync(m.id, mcver, hWnd, m.source, kind);
                }
            }
            return 0;
        }

        case WM_DRAWITEM: {
            LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)lParam;
            if (dis->hwndItem == g_UI.hVersionList) { DrawListItem(hWnd, dis); return TRUE; }
            break;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam), code = HIWORD(wParam);
            if (id == 101 && code == EN_KILLFOCUS) {
                WCHAR buf[64] = { 0 }; GetWindowTextW(g_UI.hEditName, buf, 63);
                if (!IsValidPlayerName(buf)) SetWindowTextW(g_UI.hEditName, L"Steve");
                SaveSettingsFromControls(hWnd, true); return 0;
            }
            if (id == 405 && code == EN_CHANGE) {
                WCHAR buf[128] = { 0 };
                GetWindowTextW(g_UI.hVersionSearch, buf, 127);
                if (g_UI.curPage == PAGE_VERSION_SETTINGS && g_UI.versionSetTab == 1) {
                    g_UI.versionModFilter = buf;
                    FillVersionList();
                    InvalidateRect(g_UI.hVersionList, NULL, TRUE);
                } else {
                    g_UI.versionFilter = buf;
                    UpdateListHint(); FillVersionList();
                }
                InvalidateRect(hWnd, NULL, FALSE);
                return 0;
            }
            if (id == 404 && code == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(g_UI.hComboWorld, CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < (int)g_UI.worldDirs.size()) g_UI.worldName = g_UI.worldDirs[(size_t)sel];
                else g_UI.worldName.clear();
                InvalidateRect(hWnd, NULL, FALSE); return 0;
            }
            if ((id == 210 || id == 211 || id == 204 || id == 212) && code == CBN_SELCHANGE) { SaveSettingsFromControls(hWnd, true); return 0; }
            if (id == 218 && code == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(g_UI.hComboModSource, CB_GETCURSEL, 0, 0);
                int src = (sel == 1) ? 1 : 0;
                if (src != g_Settings.modSource) {
                    g_Settings.modSource = src; Settings_Save();
                    // 1.6.2.1：切源后所有分类的旧列表都失效，清空并重新拉取
                    for (int i = 0; i < MK_COUNT; ++i) g_UI.mods[i].clear();
                    TriggerSearch(hWnd, true);
                    FillVersionList();
                    SetStatus(hWnd, src == 1 ? L"已切换到 CurseForge 源" : L"已切换到 Modrinth 源");
                }
                UpdateListHint(); FillVersionList();
                InvalidateRect(hWnd, NULL, TRUE);
                return 0;
            }
            if (id == 214 && code == CBN_SELCHANGE) {
                SaveSettingsFromControls(hWnd, true);
                if (g_Settings.homeNewsMode == 1) {
                    if (g_NewsState == 3) InterlockedExchange(&g_NewsState, 0);   // 允许失败后重试
                    EnsureNewsLoaded();
                }
                LayoutControls(hWnd); InvalidateRect(hWnd, NULL, TRUE);
                return 0;
            }
            if ((id == 206 || id == 205 || id == 221 || id == 222 || id == 223 || id == 213 || id == 215 || id == 216) && code == EN_KILLFOCUS) { SaveSettingsFromControls(hWnd, true); return 0; }
            if (id == 217 && code == CBN_SELCHANGE) { SaveSettingsFromControls(hWnd, true); return 0; }
            if (id == 451) {
                WCHAR file[MAX_PATH * 2] = { 0 };
                OPENFILENAMEW ofn = { sizeof(ofn) };
                ofn.hwndOwner = hWnd;
                ofn.lpstrFilter = L"PNG 皮肤文件\0*.png\0所有文件\0*.*\0\0";
                ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH * 2;
                ofn.lpstrTitle = L"选择皮肤文件";
                ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                if (GetOpenFileNameW(&ofn)) {
                    std::wstring name, err;
                    if (Skin_Import(file, name, err)) {
                        std::vector<std::wstring> disk;
                        Skin_ScanList(disk);
                        g_Settings.skinList.swap(disk);
                        bool found = false;
                        for (size_t i = 0; i < g_Settings.skinList.size(); ++i)
                            if (StrLower(g_Settings.skinList[i]) == StrLower(name)) { found = true; break; }
                        if (!found) g_Settings.skinList.push_back(name);
                        g_Settings.skinMode = 1;
                        g_Settings.skinName = name;
                        Settings_Save();
                        LayoutControls(hWnd); UpdateSettingsTabVisibility();
                        InvalidateRect(hWnd, NULL, TRUE);
                        SetStatus(hWnd, L"已添加皮肤：" + name);
                    } else {
                        MessageBoxW(hWnd, err.c_str(), L"无法使用该皮肤", MB_OK | MB_ICONWARNING);
                    }
                }
                // 1.6.2.6：即使系统/旧 Shell 忽略 OFN_NOCHANGEDIR，也把工作目录拨回 exe 所在目录。
                SetCurrentDirectoryW(GetExeDir().c_str());
                return 0;
            }
            if (id == 402) { TriggerSearch(hWnd, true); return 0; }
            if (id == 442) { ShellExecuteW(NULL, L"open", AbsPath(L"").c_str(), NULL, NULL, SW_SHOWNORMAL); return 0; }
            if (id == 443) { ShellExecuteW(NULL, L"open", AbsPath(FOLDER_LOG).c_str(), NULL, NULL, SW_SHOWNORMAL); return 0; }
            if (id == 444) {
                if (MessageBoxW(hWnd, L"确定要恢复启动器默认设置吗？\n\n已安装的版本、存档和皮肤文件不会被删除。",
                                L"恢复默认设置", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                    Settings_ResetDefaults();
                    LoadSettingsToControls();
                    UpdateAccountControls();
                    LayoutControls(hWnd);
                    UpdateSettingsTabVisibility();
                    InvalidateRect(hWnd, NULL, TRUE);
                    SetStatus(hWnd, L"已恢复默认设置。");
                }
                return 0;
            }
            if (id == 431 || id == 432 || id == 433) {
                WCHAR file[MAX_PATH * 2] = { 0 }; OPENFILENAMEW ofn = { sizeof(ofn) };
                ofn.hwndOwner = hWnd; ofn.lpstrFilter = L"Java 可执行文件\0java.exe\0可执行文件\0*.exe\0\0";
                ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH * 2; ofn.lpstrTitle = L"选择 java.exe"; ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                if (GetOpenFileNameW(&ofn)) {
                    if (id == 431) SetWindowTextW(g_UI.hEditJava8, file); else if (id == 432) SetWindowTextW(g_UI.hEditJava17, file); else SetWindowTextW(g_UI.hEditJava21, file);
                    SaveSettingsFromControls(hWnd, true);
                }
                SetCurrentDirectoryW(GetExeDir().c_str());
                return 0;
            }
            break;
        }

        case WM_APP_VERSIONS_READY:
            Downloader_GetVersionsCopy(g_UiVersions); g_UI.versionsLoaded = true;
            if (g_UI.curPage == PAGE_DOWNLOAD && g_UI.dlTab == DL_TAB_VANILLA) { UpdateListHint(); FillVersionList(); }
            InvalidateRect(hWnd, NULL, FALSE); return 0;

        case WM_APP_FETCH_DONE:
            if (wParam == FETCH_FORGE)    g_UI.forgeLoading = false;
            if (wParam == FETCH_FABRIC)   g_UI.fabricLoading = false;
            if (wParam == FETCH_NEOFORGE) g_UI.neoLoading = false;
            if (wParam == FETCH_OPTIFINE) g_UI.ofLoading = false;
            if (g_UI.curPage == PAGE_DETAIL) InvalidateRect(hWnd, NULL, FALSE); return 0;

        case WM_APP_SEARCH_PAGE: return 0;
        case WM_APP_SEARCH_PARTIAL: {
            int kind = (int)wParam;
            if (!IsCommunityTab() || kind != TabKind()) return 0;
            Modrinth_GetSearchResults(ModList());
            FillVersionList();
            SetStatus(hWnd, Format(L"共 %d 个结果", (int)ModList().size()));
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        case WM_APP_SEARCH_DONE: {
            int kind = (int)wParam;
            if (!IsCommunityTab() || kind != TabKind()) return 0;
            Modrinth_GetSearchResults(ModList()); g_UI.searching = false;
            UpdateListHint(); FillVersionList();
            std::wstring err = Modrinth_LastError();
            if (ModList().empty()) SetStatus(hWnd, err.empty() ? L"没有找到结果" : err);
            else SetStatus(hWnd, err.empty() ? Format(L"共 %d 个结果", (int)ModList().size()) : err);
            InvalidateRect(hWnd, NULL, FALSE); return 0;
        }

        case WM_APP_MOD_DETAIL_READY:
            Modrinth_GetProjectDetail(g_UI.modDetail); g_UI.modDetailLoading = false;
            if (g_UI.curPage == PAGE_MOD_DETAIL) {
                std::wstring err = Modrinth_LastError(); if (!err.empty()) SetStatus(hWnd, err);
                LayoutControls(hWnd); InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;

        case WM_APP_NEWS_READY:
            if (g_UI.curPage == PAGE_LAUNCH) { LayoutControls(hWnd); InvalidateRect(hWnd, NULL, TRUE); }
            return 0;

        case WM_APP_JAVA_SCAN_DONE: {
            Java_GetCachedInfos(g_UI.javaList);
            int maxScroll = (int)g_UI.javaList.size() - 5;
            if (maxScroll < 0) maxScroll = 0;
            if (g_UI.javaScroll > maxScroll) g_UI.javaScroll = maxScroll;
            if (g_UI.curPage == PAGE_OPTIONS && g_UI.settingsTab == 1) {
                // 1.6.1.0：列表条目数变化后重排，折叠/展开与 JVM 参数区位置同步
                LayoutControls(hWnd);
                UpdateSettingsTabVisibility();
                InvalidateRect(hWnd, NULL, TRUE);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (g_UI.curPage == PAGE_MOD_DETAIL) {
                int bodyH = g_UI.rcModBody.bottom - g_UI.rcModBody.top;
                int maxScroll = g_UI.modDetailBodyH - bodyH; if (maxScroll < 0) maxScroll = 0;
                if (maxScroll > 0) {
                    int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                    g_UI.modDetailScroll -= (delta / WHEEL_DELTA) * 48;
                    if (g_UI.modDetailScroll < 0) g_UI.modDetailScroll = 0;
                    if (g_UI.modDetailScroll > maxScroll) g_UI.modDetailScroll = maxScroll;
                    InvalidateRect(hWnd, NULL, FALSE);
                    return 0;
                }
            }
            if (g_UI.curPage == PAGE_OPTIONS && g_UI.settingsTab == 1 && g_UI.javaExpanded) {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                int maxScroll = (int)g_UI.javaList.size() - 5;
                if (maxScroll < 0) maxScroll = 0;
                g_UI.javaScroll -= (delta / WHEEL_DELTA);
                if (g_UI.javaScroll < 0) g_UI.javaScroll = 0;
                if (g_UI.javaScroll > maxScroll) g_UI.javaScroll = maxScroll;
                InvalidateRect(hWnd, NULL, FALSE);
                return 0;
            }
            break;
        }

        case WM_APP_STATUS:
            g_UI.status = UI_GetStatus(); InvalidateRect(hWnd, NULL, FALSE); return 0;

        case WM_APP_PROGRESS_UPDATE:
            if (g_UI.curPage == PAGE_PROGRESS) InvalidateRect(hWnd, NULL, FALSE); return 0;

        case WM_APP_PROGRESS_FINISH: {
            BOOL success = (BOOL)wParam; int mode = (int)lParam;
            ProgressSnapshot snap; Progress_GetSnapshot(snap);
            if (!snap.finished || snap.mode != mode) return 0;
            RefreshVersionList(); FillVersionList();

            // 1.6.3.0：启动任务无论成功、失败还是被取消，都要复位这个标志，
            // 否则取消一次启动后，后续再点“启动游戏”会被永久挡住。
            if (mode == PM_LAUNCH) g_UI.launchingGame = FALSE;

            // 1.6.4.0：返回页已经立刻切换，这里只等后台线程真正停止、清理完残留分片。
            if (g_UI.cancelThenReturn) {
                g_UI.cancelThenReturn = FALSE;
                g_UI.waitingForGameWindow = FALSE;
                g_UI.gameWindowSeen = FALSE;
                g_UI.downloadingVersionId.clear();
                if (g_UI.curPage == PAGE_PROGRESS) SwitchPage(hWnd, g_UI.returnPage);
                SetStatus(hWnd, snap.cancelRequested ? L"任务已取消，未完成文件已清理。" : L"任务已结束。");
                return 0;
            }

            if (success && mode == PM_LAUNCH) {
                // 1.6.3.0：进程创建成功不等于游戏窗口已经出现。
                // 先留在当前页，等 WM_APP_GAME_WINDOW_READY 真正检测到窗口后再跳转。
                if (!g_UI.gameWindowSeen) {
                    g_UI.waitingForGameWindow = TRUE;
                    SetStatus(hWnd, L"等待游戏窗口出现...");
                    if (g_UI.curPage == PAGE_PROGRESS) InvalidateRect(hWnd, NULL, FALSE);
                }
                return 0;
            }

            if (success && mode == PM_DOWNLOAD && !g_UI.downloadingVersionId.empty()) {
                g_Settings.selectedVersion = g_UI.downloadingVersionId;
                Settings_Save();
                RefreshVersionList(); FillVersionList();
            }
            if (success && mode == PM_DOWNLOAD && g_UI.pendingLoaderType != PL_NONE) {
                int type = g_UI.pendingLoaderType; std::wstring mc = g_UI.pendingLoaderMc, ver = g_UI.pendingLoaderVer;
                g_UI.downloadingVersionId.clear();
                StartLoaderInstall(hWnd, type, mc, ver); return 0;
            }
            if (success && mode == PM_DOWNLOAD) g_UI.downloadingVersionId.clear();

            if (g_UI.curPage == PAGE_PROGRESS) {
                if (success) { SetStatus(hWnd, L"任务完成。"); SwitchPage(hWnd, g_UI.returnPage); }
                else {
                    if (snap.cancelRequested) SetStatus(hWnd, L"任务已取消。");
                    else {
                        std::wstring err = Downloader_LastError(); SetStatus(hWnd, err.empty() ? L"任务失败。" : err);
                        if (mode != PM_LAUNCH) MessageBoxW(hWnd, err.empty() ? L"任务失败，请查看日志。" : err.c_str(), L"任务失败", MB_OK | MB_ICONERROR);
                    }
                    InvalidateRect(hWnd, NULL, FALSE);
                }
            }
            return 0;
        }

        case WM_APP_INSTALL_DONE: {
            WPARAM v = wParam;
            if (v == INSTALL_MSG_OK || v == INSTALL_MSG_FAIL) {
                BOOL ok = (v == INSTALL_MSG_OK);
                if (ok && !g_UI.progressTaskId.empty()) {
                    g_Settings.selectedVersion = g_UI.progressTaskId;
                    Settings_Save();
                    RefreshVersionList(); FillVersionList();
                }
                g_UI.pendingLoaderType = PL_NONE;
                Progress_Finish(ok ? TRUE : FALSE);
                return 0;
            }
            int kind = (int)(v & 0xFF); bool ok = ((v & 0xF00) == INSTALL_MSG_MOD_OK);
            Progress_Finish(ok ? TRUE : FALSE);
            if (!ok) {
                std::wstring err = Modrinth_LastError();
                MessageBoxW(hWnd, err.empty() ? L"下载失败，请查看日志。" : err.c_str(), L"下载失败", MB_OK | MB_ICONERROR);
            } else if (kind == MK_MODPACK) {
                std::wstring vid = Modpack_LastInstalledVersion();
                if (!vid.empty()) {
                    g_Settings.versionIsolation = VIM_ALL;
                    g_Settings.selectedVersion = vid;
                    Settings_Save();
                    RefreshVersionList(); FillVersionList();
                    SetStatus(hWnd, (L"整合包已安装：" + vid + L"，已切换到该版本。").c_str());
                    SwitchPage(hWnd, PAGE_LAUNCH);
                } else {
                    SetStatus(hWnd, L"整合包已下载。");
                }
            } else {
                SetStatus(hWnd, L"下载完成。");
            }
            if (kind == (int)TabKind()) InvalidateRect(hWnd, NULL, FALSE);
            if (g_UI.curPage == PAGE_DETAIL) InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        case WM_APP_GAME_LAUNCHED:
            g_UI.launchingGame = FALSE;
            if (wParam == 1) {
                // 游戏本来就在运行，窗口已经存在，可以直接回启动页。
                g_UI.waitingForGameWindow = FALSE;
                g_UI.gameWindowSeen = TRUE;
                SwitchPage(hWnd, PAGE_LAUNCH);
                SetStatus(hWnd, L"游戏已在运行，已将其窗口置于最前。");
            } else if (!g_UI.gameWindowSeen) {
                // 1.6.3.0：进程刚创建，先别切页；进度页左侧显示等待状态。
                g_UI.waitingForGameWindow = TRUE;
                SetStatus(hWnd, wParam == 2
                    ? L"游戏进程仍在运行，等待游戏窗口出现..."
                    : L"等待游戏窗口出现...");
                if (g_UI.curPage == PAGE_PROGRESS) InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;

        case WM_APP_GAME_WINDOW_READY: {
            BOOL found = (BOOL)wParam;
            if (found) {
                // 正常情况下会先收到 WM_APP_GAME_LAUNCHED；这里再兜一层，
                // 防止窗口创建得极快时“窗口已出现”先于“进程已启动”到达，
                // 导致进度页一直停着不跳转。
                BOOL shouldSwitch = g_UI.waitingForGameWindow ||
                    (g_UI.curPage == PAGE_PROGRESS && g_UI.progressMode == PM_LAUNCH &&
                     !g_UI.cancelThenReturn);
                g_UI.waitingForGameWindow = FALSE;
                g_UI.gameWindowSeen = TRUE;
                // 先跳转启动页，再执行用户设置的“最小化/保持不变/关闭”。
                if (shouldSwitch) SwitchPage(hWnd, PAGE_LAUNCH);
                SetStatus(hWnd, L"游戏窗口已出现。");
                if (g_Settings.launcherVisibility == LVM_MINIMIZE) ShowWindow(hWnd, SW_MINIMIZE);
                else if (g_Settings.launcherVisibility == LVM_CLOSE) { g_UI.closingForGame = TRUE; PostMessageW(hWnd, WM_CLOSE, 0, 0); }
            } else {
                SetStatus(hWnd, L"未检测到游戏窗口，游戏可能仍在加载...");
                if (g_UI.curPage == PAGE_PROGRESS) InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_APP_GAME_NO_WINDOW: {
            g_UI.waitingForGameWindow = FALSE;
            g_UI.gameWindowSeen = FALSE;
            if (g_UI.curPage == PAGE_PROGRESS) SwitchPage(hWnd, PAGE_LAUNCH);
            std::wstring msg = L"游戏进程已退出但未出现窗口。\n\n是否打开启动器日志目录？";
            if (MessageBoxW(hWnd, msg.c_str(), L"启动失败", MB_YESNO | MB_ICONERROR | MB_TOPMOST) == IDYES) ShellExecuteW(NULL, L"open", AbsPath(FOLDER_LOG).c_str(), NULL, NULL, SW_SHOWNORMAL);
            SetStatus(hWnd, L"游戏进程已退出但未出现窗口。"); return 0;
        }

        case WM_APP_GAME_CRASHED: {
            DWORD code = (DWORD)wParam;
            g_UI.waitingForGameWindow = FALSE;
            if (g_UI.curPage == PAGE_PROGRESS) SwitchPage(hWnd, PAGE_LAUNCH);
            if (code != 0) MinecraftLog_ShowCrashWindow(code);
            return 0;
        }
        case WM_APP_LAUNCH_FAILED:
            // 启动失败后必须复位，否则后续“下载完自动启动”会被 launchingGame 永久挡住
            g_UI.launchingGame = FALSE;
            g_UI.waitingForGameWindow = FALSE;
            g_UI.gameWindowSeen = FALSE;
            if (g_UI.curPage == PAGE_PROGRESS) SwitchPage(hWnd, PAGE_LAUNCH);
            SetStatus(hWnd, L"启动失败，详见日志。");
            MinecraftLog_ShowLaunchError((DWORD)wParam, L"");
            return 0;

        case WM_DESTROY:
            if (g_UI.hFontNav)   DeleteObject(g_UI.hFontNav);
            if (g_UI.hFontTitle) DeleteObject(g_UI.hFontTitle);
            if (g_UI.hFontUI)    DeleteObject(g_UI.hFontUI);
            if (g_UI.hFontSmall) DeleteObject(g_UI.hFontSmall);
            if (g_UI.hFontBtn)   DeleteObject(g_UI.hFontBtn);
            if (g_UI.hFontBig)   DeleteObject(g_UI.hFontBig);
            PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ===========================================================================
// 窗口注册与创建
// ===========================================================================
ATOM UIRegisterMainClass(HINSTANCE hInstance) {
    WNDCLASSEXW wc = {}; wc.cbSize = sizeof(wc); wc.style = CS_HREDRAW | CS_VREDRAW; wc.lpfnWndProc = MainProc; wc.hInstance = hInstance; wc.hCursor = LoadCursorW(NULL, IDC_ARROW); wc.lpszClassName = MAIN_CLASS_NAME; wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(101)); if (!wc.hIcon) wc.hIcon = LoadIconW(NULL, IDI_APPLICATION); wc.hIconSm = wc.hIcon;
    return RegisterClassExW(&wc);
}

HWND UICreateMainWindow(HINSTANCE hInstance) {
    EnsureScale(); RECT wa; if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0)) { wa.left = wa.top = 0; wa.right = GetSystemMetrics(SM_CXSCREEN); wa.bottom = GetSystemMetrics(SM_CYSCREEN); }
    int ww = wa.right - wa.left, wh = wa.bottom - wa.top, w = S(MAIN_WIDTH), h = S(MAIN_HEIGHT);
    if (w > ww - S(16)) w = ww - S(16); if (h > wh - S(16)) h = wh - S(16);
    if (w < S(760)) w = (ww > S(760)) ? S(760) : ww; if (h < S(520)) h = (wh > S(520)) ? S(520) : wh;
    int x = wa.left + (ww - w) / 2, y = wa.top + (wh - h) / 2;
    return CreateWindowExW(0, MAIN_CLASS_NAME, LAUNCHER_NAME, WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_THICKFRAME, x, y, w, h, NULL, NULL, hInstance, NULL);
}
