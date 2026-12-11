// Game.Process.cpp
// SimpleCraft Launcher 1.6.0.0 - 游戏进程监控 / 窗口查找与置前
#include "Launcher.Common.h"
#include "Game.Internal.h"
#include <cstdio>
#include <algorithm>

DWORD g_LastGamePid = 0;   // 最近一次启动的游戏进程 PID（跨窗口/监控线程共享）
// ---------------------------------------------------------------------------
// 1.5.7: 游戏窗口居中
// ---------------------------------------------------------------------------
static void CenterGameWindow(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    if (IsIconic(hwnd) || IsZoomed(hwnd)) return;
    RECT rc;
    if (!GetWindowRect(hwnd, &rc)) return;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    if (sw <= 0 || sh <= 0) return;
    // 全屏/无边框全屏不居中
    if (w >= sw - 4 && h >= sh - 4) return;
    int x = (sw - w) / 2;
    int y = (sh - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    SetWindowPos(hwnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    LauncherLog_InfoM(L"Game", L"游戏窗口已居中到 (%d, %d)，尺寸 %dx%d", x, y, w, h);
}

// ---------------------------------------------------------------------------
// 游戏进程监控 + 窗口检测
// ---------------------------------------------------------------------------
struct EnumGameWindowData { DWORD pid; HWND hwnd; };

static bool LooksLikeGameWindow(HWND hwnd) {
    WCHAR cls[256] = { 0 };
    WCHAR title[512] = { 0 };
    GetClassNameW(hwnd, cls, 255);
    GetWindowTextW(hwnd, title, 511);
    std::wstring c = StrLower(std::wstring(cls));
    std::wstring t = StrLower(std::wstring(title));
    return c.find(L"glfw") != std::wstring::npos ||
           c.find(L"lwjgl") != std::wstring::npos ||
           t.find(L"minecraft") != std::wstring::npos ||
           t.find(L"forge") != std::wstring::npos;
}

static BOOL CALLBACK EnumGameWindowProc(HWND hwnd, LPARAM lParam) {
    EnumGameWindowData* d = (EnumGameWindowData*)lParam;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != d->pid) return TRUE;

    RECT rc;
    if (!GetWindowRect(hwnd, &rc)) return TRUE;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    // 1.6.4.1：最小化的窗口 GetWindowRect 可能只剩标题栏高度，
    // 用还原后的位置判断，避免把已经最小化的游戏窗口漏掉。
    if (IsIconic(hwnd)) {
        WINDOWPLACEMENT wp = { sizeof(wp) };
        if (GetWindowPlacement(hwnd, &wp)) {
            w = wp.rcNormalPosition.right - wp.rcNormalPosition.left;
            h = wp.rcNormalPosition.bottom - wp.rcNormalPosition.top;
        }
    }
    if (w < 100 || h < 100) return TRUE;

    // 1.6.4.1：以前只接受可见窗口，游戏窗口如果被 Java/LWJGL 按
    // STARTUPINFO 的 SW_HIDE 隐藏，就会永远等不到窗口。
    // 隐藏窗口只在类名/标题明显是 GLFW/LWJGL/Minecraft 时接受，
    // 避免把 Java 控制台、崩溃对话框当成游戏窗口。
    if (!IsWindowVisible(hwnd) && !LooksLikeGameWindow(hwnd)) return TRUE;

    d->hwnd = hwnd;
    return FALSE;
}

DWORD WINAPI GameWatchThread(LPVOID p) {
    GameWatchParam* wp = (GameWatchParam*)p;
    DWORD pid = GetProcessId(wp->hProc);
    DWORD start = GetTickCount();
    LauncherLog_InfoM(L"Game", L"开始监控游戏进程：PID %u，版本 %ls", (unsigned)pid, wp->versionId.c_str());
    bool foundWindow = false;
    bool windowNotified = false;
    bool noWindowNotified = false;
    DWORD exitCode = STILL_ACTIVE;
    // 1.6.2.1：记住游戏窗口句柄，用于判断“玩家主动关窗”
    HWND gameHwnd = NULL;
    bool windowClosed = false;
    DWORD windowClosedTick = 0;

    for (;;) {
        DWORD code = 0;
        bool exited = GetExitCodeProcess(wp->hProc, &code) && code != STILL_ACTIVE;

        if (!foundWindow) {
            EnumGameWindowData d = { pid, NULL };
            EnumWindows(EnumGameWindowProc, (LPARAM)&d);
            if (d.hwnd) {
                foundWindow = true;
                gameHwnd = d.hwnd;
                // 1.6.4.1：窗口存在但不可见/被最小化时主动恢复，
                // 避免“进程在跑、任务栏看不到、启动器一直等”的假死状态。
                if (!IsWindowVisible(d.hwnd) || IsIconic(d.hwnd)) {
                    LauncherLog_WarnM(L"Game", L"检测到游戏窗口不可见或已最小化，正在恢复显示，版本 %ls",
                                      wp->versionId.c_str());
                    ForceForegroundWindow(d.hwnd);
                }
                // 1.5.7: 游戏窗口居中
                CenterGameWindow(d.hwnd);
                if (!windowNotified && wp->hMain && IsWindow(wp->hMain)) {
                    PostMessageW(wp->hMain, WM_APP_GAME_WINDOW_READY, 1, 0);
                    windowNotified = true;
                }
                LauncherLog_InfoM(L"Game", L"游戏窗口已出现，版本 %ls，句柄 0x%p",
                                  wp->versionId.c_str(), (void*)d.hwnd);
            }
        }

        // 1.6.2.1：进程还活着但窗口没了 —— 玩家点了关闭按钮
        if (foundWindow && gameHwnd && !windowClosed && !IsWindow(gameHwnd)) {
            windowClosed = true;
            windowClosedTick = GetTickCount();
            LauncherLog_WarnM(L"Game", L"游戏窗口已关闭，版本 %ls，等待进程退出", wp->versionId.c_str());
        }

        if (exited) {
            exitCode = code;
            LauncherLog_InfoM(L"Game", L"游戏进程退出，版本 %ls，退出码 %u，检测到窗口=%d",
                              wp->versionId.c_str(), code, foundWindow ? 1 : 0);
            break;
        }

        if (!foundWindow && !noWindowNotified && GetTickCount() - start > 60000) {
            if (wp->hMain && IsWindow(wp->hMain))
                PostMessageW(wp->hMain, WM_APP_GAME_WINDOW_READY, 0, 0);
            noWindowNotified = true;
            LauncherLog_WarnM(L"Game", L"60 秒内未检测到游戏窗口，版本 %ls", wp->versionId.c_str());
        }

        Sleep(200);
    }

    if (exitCode != 0) {
        // 1.6.2.1：关闭游戏窗口时 Java 可能返回非 0 退出码，这不是崩溃。
        // 判定依据：窗口先消失（30 秒内进程退出）或根本没有崩溃证据（无新崩溃报告、日志无崩溃头）。
        bool quietClose = false;
        if (foundWindow) {
            if (windowClosed && GetTickCount() - windowClosedTick < 30000) quietClose = true;
            else if (!MinecraftLog_HasCrashEvidence(600)) quietClose = true;
        }
        if (quietClose) {
            LauncherLog_InfoM(L"Game", L"游戏退出（退出码 %u），无崩溃证据，按正常关闭处理，版本 %ls",
                              exitCode, wp->versionId.c_str());
        } else {
            LauncherLog_ErrorM(L"Game", L"游戏进程异常退出，版本 %ls，退出码 %u，控制台日志：%ls",
                               wp->versionId.c_str(), exitCode, LauncherLog_GetGameConsolePath().c_str());
            if (wp->hMain && IsWindow(wp->hMain))
                PostMessageW(wp->hMain, WM_APP_GAME_CRASHED, (WPARAM)exitCode, 0);
        }
    } else if (!foundWindow) {
        LauncherLog_ErrorM(L"Game", L"游戏进程正常退出但未出现窗口，版本 %ls（可能 Java 版本不匹配），控制台日志：%ls",
                           wp->versionId.c_str(), LauncherLog_GetGameConsolePath().c_str());
        if (wp->hMain && IsWindow(wp->hMain))
            PostMessageW(wp->hMain, WM_APP_GAME_NO_WINDOW, 0, 0);
    }

    if (g_LastGamePid == pid) g_LastGamePid = 0;   // 进程已退出，允许下次正常启动
    CloseHandle(wp->hProc);
    delete wp;
    return 0;
}

void FailLaunch(DWORD err, const std::wstring& detail) {
    LauncherLog_ErrorM(L"Game", L"启动失败 (%u)：%ls", err, detail.c_str());
    if (g_App.hMain && IsWindow(g_App.hMain))
        PostMessageW(g_App.hMain, WM_APP_LAUNCH_FAILED, (WPARAM)err, 0);
}

// ---------------------------------------------------------------------------
// 游戏进程 / 窗口检测（1.5.7.3）
// 旧逻辑只按窗口类名猜“游戏在跑”，既可能误判别的 GLFW 程序，
// 也做不到“把已在运行的游戏窗口显示到最前”。改为：窗口 + 所属进程双重校验。
// ---------------------------------------------------------------------------
bool IsProcessAlive(DWORD pid) {
    if (!pid) return false;
    HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    DWORD wr = WaitForSingleObject(h, 0);
    CloseHandle(h);
    return wr == WAIT_TIMEOUT;
}

static bool IsJavaProcessImage(DWORD pid) {
    if (!pid) return false;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    WCHAR path[MAX_PATH] = { 0 };
    DWORD len = MAX_PATH;
    bool ok = false;
    if (QueryFullProcessImageNameW(h, 0, path, &len)) {
        std::wstring name = StrLower(FileNameOf(std::wstring(path, len)));
        ok = (name == L"java.exe" || name == L"javaw.exe");
    }
    CloseHandle(h);
    return ok;
}


static BOOL CALLBACK FindGameWindowProc(HWND hwnd, LPARAM lParam) {
    GameWindowHit* hit = (GameWindowHit*)lParam;
    if (hit->hwnd) return FALSE;

    WCHAR title[512] = { 0 };
    WCHAR cls[256] = { 0 };
    GetWindowTextW(hwnd, title, 511);
    GetClassNameW(hwnd, cls, 255);
    std::wstring t(title);
    if (t.empty()) return TRUE;                                    // GLFW/LWJGL 的隐藏消息窗口没有标题

    std::wstring c = StrLower(std::wstring(cls));
    if (c.find(L"lwjgl") == std::wstring::npos && c.find(L"glfw") == std::wstring::npos)
        return TRUE;                                               // 类名必须是 LWJGL/GLFW

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!IsJavaProcessImage(pid)) return TRUE;                     // 进程必须是 java/javaw

    hit->hwnd = hwnd;
    hit->pid = pid;
    return FALSE;
}

// 后台进程直接 SetForegroundWindow 常被系统拦下：先 attach 到目标 UI 线程再抢前台
void ForceForegroundWindow(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    else ShowWindow(hwnd, SW_SHOW);

    DWORD targetThread = GetWindowThreadProcessId(hwnd, NULL);
    DWORD curThread = GetCurrentThreadId();
    bool attached = false;
    if (targetThread && targetThread != curThread)
        attached = (AttachThreadInput(curThread, targetThread, TRUE) != FALSE);

    BringWindowToTop(hwnd);
    SetActiveWindow(hwnd);
    SetForegroundWindow(hwnd);

    if (attached) AttachThreadInput(curThread, targetThread, FALSE);

    if (GetForegroundWindow() != hwnd) {   // 仍被前台锁定策略挡住时闪任务栏
        FLASHWINFO fi = { sizeof(fi) };
        fi.hwnd = hwnd;
        fi.dwFlags = FLASHW_ALL | FLASHW_TIMERNOFG;
        fi.uCount = 3;
        FlashWindowEx(&fi);
    }
}

bool FindRunningGameWindow(GameWindowHit& hit) {
    hit.hwnd = NULL;
    hit.pid = 0;
    EnumWindows(FindGameWindowProc, (LPARAM)&hit);
    return hit.hwnd != NULL;
}

