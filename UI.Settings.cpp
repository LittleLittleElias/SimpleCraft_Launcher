// UI.Settings.cpp
// SimpleCraft Launcher 1.6.2.0 - 设置页（启动器 / 游戏 / 其他）
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "UI.Internal.h"
#include <cstdio>
#include <algorithm>

#define JAVA_ROWS_VISIBLE 5
#define SKIN_ROWS_VISIBLE 5

SettingsLayout GetSettingsLayout(int startY, int W) {
    SettingsLayout L = {};
    // 启动器
    L.launcherSec = startY;
    L.yIso = L.launcherSec + 30;
    L.yVis = L.yIso + 38;
    L.yHome = L.yVis + 38;
    L.yThreads = L.yHome + 38;
    L.yCustomInfo = L.yThreads + 38;

    // 游戏：左右两列（1.6.2.0 加入显示与皮肤后单列放不下）
    int x = 210, w = W - x - 40; if (w < 360) w = 360;
    int colW = (w - 24) / 2; if (colW < 170) colW = 170;
    L.colL = x; L.colLW = colW;
    L.colR = x + colW + 24; L.colRW = w - colW - 24;

    // 左列：下载 / 性能 / 显示
    L.gameSec = startY;
    L.yGameSrc = L.gameSec + 30;
    L.yComSrc = L.yGameSrc + 34;
    L.perfSec = L.yComSrc + 34 + 14;
    L.yMem = L.perfSec + 30;
    L.dispSec = L.yMem + 34 + 16;
    L.yWinW = L.dispSec + 30;
    L.yFull = L.yWinW + 34;

    // 右列：皮肤 / Java
    L.skinSec = startY;
    L.ySkinMode = L.skinSec + 30;
    L.ySkinList = L.ySkinMode + 34;
    L.ySkinAdd = L.ySkinList + SKIN_ROWS_VISIBLE * 26 + 10;
    L.javaSec = L.ySkinAdd + 34 + 14;
    L.yJavaHeader = L.javaSec + 30;
    L.yJavaList = L.yJavaHeader + 32;
    int javaRows = 0;
    if (g_UI.javaExpanded) {
        javaRows = (int)g_UI.javaList.size();
        if (javaRows < 1) javaRows = 1;
        if (javaRows > JAVA_ROWS_VISIBLE) javaRows = JAVA_ROWS_VISIBLE;
    }
    L.yJvm = L.yJavaList + javaRows * 30 + 18;

    // 其他
    L.otherSec = startY;
    L.yData = L.otherSec + 30;
    return L;
}

static void SettingsSection(HDC hdc, int x, int w, int secY, const WCHAR* text) {
    DrawTextLine(hdc, text, Px4(x, secY, x + w, secY + 24), RGB(60, 90, 140), g_UI.hFontBtn, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(210, 215, 220));
    HGDIOBJ op = SelectObject(hdc, pen); MoveToEx(hdc, S(x), S(secY + 28), NULL);
    LineTo(hdc, S(x + w), S(secY + 28)); SelectObject(hdc, op); DeleteObject(pen);
}

static void SettingsLabel(HDC hdc, int x, int y, int labelW, const WCHAR* text) {
    DrawTextLine(hdc, text, Px4(x, y + 4, x + labelW, y + 26), RGB(60, 60, 60), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void PaintOptionsPage(HDC hdc, int W, int H) {
    int top = NAVBAR_HEIGHT;
    FillRectColor(hdc, Px4(0, top, 190, H), RGB(247, 248, 250));
    FillRectColor(hdc, Px4(190, top, 191, H), RGB(230, 230, 230));

    const WCHAR* tabs[3] = { L"启动器", L"游戏", L"其他" };
    for (int i = 0; i < 3; ++i) {
        bool active = (g_UI.settingsTab == i);
        RECT r = Px(g_UI.rcSetTab[i]);
        if (active) FillRectColor(hdc, r, RGB(220, 234, 250));
        else if (g_UI.hovSetTab == i) FillRectColor(hdc, r, RGB(238, 242, 248));
        r.left += S(15);
        DrawTextLine(hdc, tabs[i], r, active ? RGB(30, 90, 160) : RGB(60, 60, 60),
                     g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    int x = 210, w = W - x - 40, labelW = 150;
    if (w < 360) w = 360;
    int startY = top + 40;
    SettingsLayout L = GetSettingsLayout(startY, W);

    if (g_UI.settingsTab == 0) {
        SettingsSection(hdc, x, w, L.launcherSec, L"启动器");
        SettingsLabel(hdc, x, L.yIso, labelW, L"默认版本隔离");
        SettingsLabel(hdc, x, L.yVis, labelW, L"启动器可见性");
        SettingsLabel(hdc, x, L.yHome, labelW, L"主页");
        SettingsLabel(hdc, x, L.yThreads, labelW, L"下载进程");
        SettingsLabel(hdc, x, L.yCustomInfo, labelW, L"自定义信息");
    } else if (g_UI.settingsTab == 1) {
        int colW = L.colLW, labW = 104;
        // ---- 左列 ----
        SettingsSection(hdc, L.colL, colW, L.gameSec, L"下载");
        SettingsLabel(hdc, L.colL, L.yGameSrc, labW, L"游戏下载源");
        SettingsLabel(hdc, L.colL, L.yComSrc, labW, L"社区资源下载源");

        SettingsSection(hdc, L.colL, colW, L.perfSec, L"性能");
        SettingsLabel(hdc, L.colL, L.yMem, labW, L"最大内存");
        DrawTextLine(hdc, L"MB", Px4(L.colL + labW + 118, L.yMem + 4, L.colL + labW + 200, L.yMem + 26),
                     RGB(90, 90, 90), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SettingsSection(hdc, L.colL, colW, L.dispSec, L"显示");
        SettingsLabel(hdc, L.colL, L.yWinW, labW, L"窗口大小");
        DrawTextLine(hdc, L"×", Px4(L.colL + labW + 78, L.yWinW + 4, L.colL + labW + 96, L.yWinW + 26),
                     RGB(120, 120, 120), g_UI.hFontUI, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SettingsLabel(hdc, L.colL, L.yFull, labW, L"全屏");

        // ---- 右列：皮肤 ----
        SettingsSection(hdc, L.colR, L.colRW, L.skinSec, L"皮肤");
        for (int i = 0; i < 2; ++i) {
            bool active = (g_Settings.skinMode == i);
            bool hover = (g_UI.hovSkinMode == i);
            RECT r = Px(g_UI.rcSkinMode[i]);
            DrawRoundRectColor(hdc, r,
                               active ? RGB(220, 234, 250) : (hover ? RGB(238, 244, 252) : RGB(252, 252, 252)),
                               active ? RGB(150, 190, 235) : RGB(212, 219, 229), 6);
            DrawTextLine(hdc, i == 0 ? L"默认皮肤" : L"自定义皮肤", Px(g_UI.rcSkinMode[i]),
                         active ? RGB(30, 90, 160) : RGB(70, 70, 70), g_UI.hFontUI,
                         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        if (g_Settings.skinMode == 1) {
            if (g_Settings.skinList.empty()) {
                // 1.6.2.2：不再显示说明文字
            } else {
                for (int i = 0; i < SKIN_ROWS_VISIBLE; ++i) {
                    if (i >= (int)g_Settings.skinList.size()) break;
                    RECT rr = Px(g_UI.rcSkinRow[i]);
                    bool sel = (StrLower(g_Settings.skinList[i]) == StrLower(g_Settings.skinName));
                    if (sel) FillRectColor(hdc, rr, RGB(228, 240, 252));
                    else if (g_UI.hovSkinRow == i) FillRectColor(hdc, rr, RGB(245, 249, 254));
                    DrawTextLine(hdc, g_Settings.skinList[i],
                                 Px4(g_UI.rcSkinRow[i].left + 10, g_UI.rcSkinRow[i].top,
                                     g_UI.rcSkinRow[i].right - 56, g_UI.rcSkinRow[i].bottom),
                                 sel ? RGB(25, 90, 160) : RGB(50, 50, 50), g_UI.hFontUI,
                                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    if (sel)
                        DrawTextLine(hdc, L"使用中",
                                     Px4(g_UI.rcSkinRow[i].right - 52, g_UI.rcSkinRow[i].top,
                                         g_UI.rcSkinRow[i].right - 8, g_UI.rcSkinRow[i].bottom),
                                     RGB(90, 140, 200), g_UI.hFontSmall,
                                     DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                }
            }
        }

        // ---- 右列：Java ----
        SettingsSection(hdc, L.colR, L.colRW, L.javaSec, L"Java");
        int jcount = (int)g_UI.javaList.size();
        std::wstring title = Format(L"Java %d", jcount);
        DrawTextLine(hdc, title, Px4(L.colR + 24, L.yJavaHeader, L.colR + L.colRW - 20, L.yJavaHeader + 28),
                     RGB(45, 45, 45), g_UI.hFontBtn, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextLine(hdc, g_UI.javaExpanded ? L"-" : L"+", Px4(L.colR, L.yJavaHeader, L.colR + 22, L.yJavaHeader + 28),
                     RGB(90, 110, 140), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        if (g_UI.javaExpanded) {
            for (int i = 0; i < JAVA_ROWS_VISIBLE; ++i) {
                int idx = g_UI.javaScroll + i;
                if (idx >= (int)g_UI.javaList.size()) break;
                RECT rr = Px(g_UI.rcJavaRow[i]);
                bool hv = (g_UI.hovJavaRow == i);
                if (hv) FillRectColor(hdc, rr, RGB(238, 245, 252));
                std::wstring ver = g_UI.javaList[idx].major > 0
                    ? Format(L"Java %d", g_UI.javaList[idx].major) : L"未知版本";
                DrawTextLine(hdc, ver, Px4(g_UI.rcJavaRow[i].left + 8, g_UI.rcJavaRow[i].top,
                                           g_UI.rcJavaRow[i].left + 80, g_UI.rcJavaRow[i].bottom),
                             RGB(35, 35, 35), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                DrawTextLine(hdc, g_UI.javaList[idx].path,
                             Px4(g_UI.rcJavaRow[i].left + 84, g_UI.rcJavaRow[i].top,
                                 g_UI.rcJavaRow[i].right - 8, g_UI.rcJavaRow[i].bottom),
                             RGB(90, 90, 90), g_UI.hFontSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
        }
        SettingsLabel(hdc, L.colR, L.yJvm, 92, L"JVM 参数");
    } else {
        SettingsSection(hdc, x, w, L.yData, L"数据与日志");
        DrawTextLine(hdc, AbsPath(L""), Px4(x, L.yData + 30, x + w, L.yData + 52),
                     RGB(70, 70, 70), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

void UpdateSettingsTabVisibility() {
    BOOL opt = (g_UI.curPage == PAGE_OPTIONS);
    int t = g_UI.settingsTab;
    ShowWindow(g_UI.hComboIsolation,  (opt && t == 0) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hComboVisibility, (opt && t == 0) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hComboHomeNews,   (opt && t == 0) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hEditThreads,     (opt && t == 0) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hEditCustomInfo,  (opt && t == 0) ? SW_SHOW : SW_HIDE);

    ShowWindow(g_UI.hComboSource,     (opt && t == 1) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hComboComSource,  (opt && t == 1) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hEditMemory,      (opt && t == 1) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hEditGameW,       (opt && t == 1) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hEditGameH,       (opt && t == 1) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hComboFullscreen, (opt && t == 1) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hBtnSkinAdd,      (opt && t == 1 && g_Settings.skinMode == 1) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hEditJvm,         (opt && t == 1) ? SW_SHOW : SW_HIDE);

    ShowWindow(g_UI.hBtnOpenData,     (opt && t == 2) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hBtnOpenLog,      (opt && t == 2) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_UI.hBtnRestoreDefaults, (opt && t == 2) ? SW_SHOW : SW_HIDE);

    // 旧的三条 Java 路径输入已由折叠列表取代，保留控件但永远不显示
    ShowWindow(g_UI.hEditJava8, SW_HIDE); ShowWindow(g_UI.hEditJava17, SW_HIDE); ShowWindow(g_UI.hEditJava21, SW_HIDE);
    ShowWindow(g_UI.hBtnBrowse8, SW_HIDE); ShowWindow(g_UI.hBtnBrowse17, SW_HIDE); ShowWindow(g_UI.hBtnBrowse21, SW_HIDE);
}

void FillAccountCombo() {
    if (!g_UI.hEditName) return;
    std::wstring name = g_Settings.playerName.empty() ? L"Steve" : g_Settings.playerName;
    SetWindowTextW(g_UI.hEditName, name.c_str());
}

void UpdateAccountControls() {
    BOOL show = (g_UI.curPage == PAGE_LAUNCH);
    ShowWindow(g_UI.hEditName, show ? SW_SHOW : SW_HIDE);
}

void LoadSettingsToControls() {
    if (!g_UI.hEditName) return;
    FillAccountCombo();

    SendMessageW(g_UI.hComboIsolation, CB_SETCURSEL, g_Settings.versionIsolation, 0);
    SendMessageW(g_UI.hComboVisibility, CB_SETCURSEL, g_Settings.launcherVisibility, 0);
    SendMessageW(g_UI.hComboSource, CB_SETCURSEL, g_Settings.downloadSource, 0);
    SendMessageW(g_UI.hComboComSource, CB_SETCURSEL, g_Settings.communitySource, 0);
    SendMessageW(g_UI.hComboHomeNews, CB_SETCURSEL, g_Settings.homeNewsMode, 0);
    if (g_UI.hComboModSource) SendMessageW(g_UI.hComboModSource, CB_SETCURSEL, g_Settings.modSource == 1 ? 1 : 0, 0);
    SendMessageW(g_UI.hComboFullscreen, CB_SETCURSEL, g_Settings.gameFullscreen, 0);
    WCHAR mem[32]; FormatBuf(mem, 32, L"%d", g_Settings.memoryMB); SetWindowTextW(g_UI.hEditMemory, mem);
    WCHAR gw[32];  FormatBuf(gw, 32, L"%d", g_Settings.gameWidth);  SetWindowTextW(g_UI.hEditGameW, gw);
    WCHAR gh[32];  FormatBuf(gh, 32, L"%d", g_Settings.gameHeight); SetWindowTextW(g_UI.hEditGameH, gh);
    WCHAR th[32]; FormatBuf(th, 32, L"%d", g_Settings.downloadThreads); SetWindowTextW(g_UI.hEditThreads, th);
    SetWindowTextW(g_UI.hEditCustomInfo, g_Settings.customInfo.c_str());
    SetWindowTextW(g_UI.hEditJava8, g_Settings.java8Path.c_str());
    SetWindowTextW(g_UI.hEditJava17, g_Settings.java17Path.c_str());
    SetWindowTextW(g_UI.hEditJava21, g_Settings.java21Path.c_str());
    SetWindowTextW(g_UI.hEditJvm, g_Settings.jvmArgs.c_str());
}


// 1.6.2.6：切换版本隔离时，把玩家数据“复制”到新的游戏目录（不移动、不覆盖已有文件），
// 避免切换后突然看不到存档/Mod，或者切回去时旧数据留在版本目录里。
static void CopyTreeIfMissing(const std::wstring& src, const std::wstring& dst) {
    if (!DirExists(src)) return;
    // 1.6.2.6：目标目录已存在时也要逐文件补缺，不能因为“目录在”就整棵跳过；
    // 已存在的文件不覆盖，避免把新目录里的进度/配置改回旧值。
    EnsureFolder(dst);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((src + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring sp = src + L"\\" + fd.cFileName;
        std::wstring dp = dst + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) CopyTreeIfMissing(sp, dp);
        else if (!FileExists(dp)) CopyFileW(sp.c_str(), dp.c_str(), TRUE);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void MigrateIsolationData(int oldMode, int newMode) {
    if (oldMode == newMode || g_Settings.selectedVersion.empty()) return;
    std::wstring verDir = std::wstring(FOLDER_VERSIONS) + L"\\" + g_Settings.selectedVersion;
    std::wstring srcRoot = (newMode == VIM_ALL) ? std::wstring(FOLDER_MINECRAFT) : verDir;
    std::wstring dstRoot = (newMode == VIM_ALL) ? verDir : std::wstring(FOLDER_MINECRAFT);
    const wchar_t* items[] = { L"saves", L"mods", L"resourcepacks", L"shaderpacks",
                               L"screenshots", L"config", L"defaultconfigs", L"kubejs", L"scripts",
                               L"options.txt", L"optionsof.txt", L"servers.dat" };
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i) {
        std::wstring src = srcRoot + L"\\" + items[i];
        std::wstring dst = dstRoot + L"\\" + items[i];
        if (FileExists(src) && !FileExists(dst)) {
            EnsureFolder(dstRoot);
            CopyFileW(src.c_str(), dst.c_str(), TRUE);
        } else if (DirExists(src)) {
            CopyTreeIfMissing(src, dst);
        }
    }
    LauncherLog_Info(L"版本隔离切换：已把玩家数据复制到 %ls", dstRoot.c_str());
}

void SaveSettingsFromControls(HWND hWnd, bool showToast) {
    WCHAR name[64] = { 0 }; GetWindowTextW(g_UI.hEditName, name, 63);
    if (IsValidPlayerName(name)) g_Settings.playerName = name;
    else { g_Settings.playerName = L"Steve"; SetWindowTextW(g_UI.hEditName, L"Steve"); }

    int oldIso = g_Settings.versionIsolation;
    int iso = (int)SendMessageW(g_UI.hComboIsolation, CB_GETCURSEL, 0, 0);
    if (iso >= 0) {
        if (iso != oldIso) MigrateIsolationData(oldIso, iso);
        g_Settings.versionIsolation = iso;
    }
    int vis = (int)SendMessageW(g_UI.hComboVisibility, CB_GETCURSEL, 0, 0); if (vis >= 0) g_Settings.launcherVisibility = vis;
    int src = (int)SendMessageW(g_UI.hComboSource, CB_GETCURSEL, 0, 0); if (src >= 0) g_Settings.downloadSource = src;
    int comSrc = (int)SendMessageW(g_UI.hComboComSource, CB_GETCURSEL, 0, 0); if (comSrc >= 0) g_Settings.communitySource = comSrc;
    int homeNews = (int)SendMessageW(g_UI.hComboHomeNews, CB_GETCURSEL, 0, 0); if (homeNews >= 0) g_Settings.homeNewsMode = homeNews;
    int full = (int)SendMessageW(g_UI.hComboFullscreen, CB_GETCURSEL, 0, 0); if (full >= 0) g_Settings.gameFullscreen = full;

    WCHAR mem[32] = { 0 }; GetWindowTextW(g_UI.hEditMemory, mem, 31);
    int mb = _wtoi(mem); if (mb < 512) mb = 512; if (mb > 65536) mb = 65536;
    g_Settings.memoryMB = mb;
    WCHAR memFixed[32]; FormatBuf(memFixed, 32, L"%d", mb); SetWindowTextW(g_UI.hEditMemory, memFixed);

    WCHAR gwBuf[32] = { 0 }; GetWindowTextW(g_UI.hEditGameW, gwBuf, 31);
    int gw = _wtoi(gwBuf); if (gw < 320) gw = 854; if (gw > 7680) gw = 7680;
    g_Settings.gameWidth = gw;
    WCHAR gwFixed[32]; FormatBuf(gwFixed, 32, L"%d", gw); SetWindowTextW(g_UI.hEditGameW, gwFixed);

    WCHAR ghBuf[32] = { 0 }; GetWindowTextW(g_UI.hEditGameH, ghBuf, 31);
    int gh = _wtoi(ghBuf); if (gh < 240) gh = 480; if (gh > 4320) gh = 4320;
    g_Settings.gameHeight = gh;
    WCHAR ghFixed[32]; FormatBuf(ghFixed, 32, L"%d", gh); SetWindowTextW(g_UI.hEditGameH, ghFixed);

    WCHAR th[32] = { 0 }; GetWindowTextW(g_UI.hEditThreads, th, 31);
    int threads = _wtoi(th);
    if (threads < 1) threads = DOWNLOAD_THREADS_DEFAULT;
    if (threads > DOWNLOAD_THREADS_MAX) threads = DOWNLOAD_THREADS_MAX;
    g_Settings.downloadThreads = threads;
    WCHAR thFixed[32]; FormatBuf(thFixed, 32, L"%d", threads); SetWindowTextW(g_UI.hEditThreads, thFixed);

    WCHAR buf[MAX_PATH * 2] = { 0 };
    GetWindowTextW(g_UI.hEditJava8, buf, MAX_PATH * 2 - 1); g_Settings.java8Path = TrimStr(buf);
    GetWindowTextW(g_UI.hEditJava17, buf, MAX_PATH * 2 - 1); g_Settings.java17Path = TrimStr(buf);
    GetWindowTextW(g_UI.hEditJava21, buf, MAX_PATH * 2 - 1); g_Settings.java21Path = TrimStr(buf);

    WCHAR jvm[2048] = { 0 }; GetWindowTextW(g_UI.hEditJvm, jvm, 2047); g_Settings.jvmArgs = jvm;

    WCHAR info[256] = { 0 }; GetWindowTextW(g_UI.hEditCustomInfo, info, 255);
    g_Settings.customInfo = TrimStr(info);
    if (g_Settings.customInfo.empty()) {
        g_Settings.customInfo = L"SimpleCraft Launcher";
        SetWindowTextW(g_UI.hEditCustomInfo, g_Settings.customInfo.c_str());
    }

    Settings_Save();
    if (showToast && hWnd) SetStatus(hWnd, L"设置已自动保存。");
}
