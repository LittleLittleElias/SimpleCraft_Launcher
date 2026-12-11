// Logger.Minecraft.cpp
// SimpleCraft Launcher 1.6.0.0
#include "Launcher.Common.h"
#include <shellapi.h>

static std::wstring TrimMessage(std::wstring s) {
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ' || s.back() == L'.'))
        s.pop_back();
    return s;
}

static std::wstring NewestFileIn(const std::wstring& dir, const WCHAR* pattern) {
    std::wstring result;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\" + pattern).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return result;
    FILETIME best = { 0, 0 };
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (result.empty() || CompareFileTime(&fd.ftLastWriteTime, &best) > 0) {
            best = fd.ftLastWriteTime;
            result = dir + L"\\" + fd.cFileName;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return result;
}

static void OpenPath(const std::wstring& path, const std::wstring& title) {
    if (!path.empty() && FileExists(path)) {
        ShellExecuteW(NULL, L"open", path.c_str(), NULL, NULL, SW_SHOWNORMAL);
    } else {
        MessageBoxW(NULL, title.c_str(), L"提示", MB_OK | MB_ICONINFORMATION);
    }
}

// 1.6.2.1：判断这次退出是否真的有崩溃证据。
// 关闭游戏窗口时 Java 可能返回非 0 退出码，但不会产生崩溃报告，也不会在日志里打崩溃头。
bool MinecraftLog_HasCrashEvidence(DWORD withinSeconds) {
    std::wstring ver = g_LastLaunchedVersion;
    if (ver.empty()) ver = g_Settings.selectedVersion;

    // 1) 新生成的 crash-report
    std::vector<std::wstring> dirs;
    if (!ver.empty()) dirs.push_back(std::wstring(FOLDER_VERSIONS) + L"\\" + ver + L"\\crash-reports");
    dirs.push_back(FOLDER_CRASH_REPORTS);
    FILETIME nowFt; GetSystemTimeAsFileTime(&nowFt);
    ULARGE_INTEGER now; now.LowPart = nowFt.dwLowDateTime; now.HighPart = nowFt.dwHighDateTime;
    for (size_t i = 0; i < dirs.size(); ++i) {
        std::wstring f = NewestFileIn(dirs[i], L"crash-*.txt");
        if (f.empty()) continue;
        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (!GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &fad)) continue;
        ULARGE_INTEGER wt; wt.LowPart = fad.ftLastWriteTime.dwLowDateTime; wt.HighPart = fad.ftLastWriteTime.dwHighDateTime;
        unsigned long long window = (unsigned long long)withinSeconds * 10000000ULL;
        if (wt.QuadPart + window + 600000000ULL >= now.QuadPart) return true;   // 允许 1 分钟时钟误差
    }

    // 2) latest.log 尾部是否含崩溃标记
    std::wstring logPath = FILE_MINECRAFT_LOG;
    if (!ver.empty()) {
        std::wstring p = std::wstring(FOLDER_VERSIONS) + L"\\" + ver + L"\\logs\\latest.log";
        if (FileExists(p)) logPath = p;
    }
    HANDLE h = CreateFileW(logPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size = { 0 };
    GetFileSizeEx(h, &size);
    const long long keep = 64 * 1024;
    long long start = size.QuadPart > keep ? size.QuadPart - keep : 0;
    LARGE_INTEGER li; li.QuadPart = start;
    SetFilePointerEx(h, li, NULL, FILE_BEGIN);
    std::string buf;
    buf.resize((size_t)(size.QuadPart - start));
    DWORD got = 0;
    if (!buf.empty()) ReadFile(h, &buf[0], (DWORD)buf.size(), &got, NULL);
    CloseHandle(h);
    buf.resize(got);
    std::wstring text = U82W(buf);
    if (text.find(L"---- Minecraft Crash Report ----") != std::wstring::npos) return true;
    if (text.find(L"A fatal error has been detected by the Java Runtime Environment") != std::wstring::npos) return true;
    return false;
}

void MinecraftLog_ShowCrashWindow(DWORD exitCode) {
    std::wstring msg = L"Minecraft 进程异常退出。\n\n";

    WCHAR codeStr[128];
    FormatBuf(codeStr, 128, L"退出代码：%u (0x%08X)\n", exitCode, exitCode);
    msg += codeStr;

    WCHAR* sysMsg = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                             FORMAT_MESSAGE_IGNORE_INSERTS,
                             NULL, exitCode, 0, (LPWSTR)&sysMsg, 0, NULL);
    msg += L"系统描述：";
    if (n > 0 && sysMsg) msg += TrimMessage(sysMsg);
    else msg += L"未知错误（游戏自身崩溃时通常无系统描述）。";
    if (sysMsg) LocalFree(sysMsg);
    msg += L"\n\n";

    std::wstring ver = g_LastLaunchedVersion;
    if (ver.empty()) ver = g_Settings.selectedVersion;
    std::wstring crashPath, logPath;

    if (!ver.empty()) {
        std::wstring verDir = std::wstring(FOLDER_VERSIONS) + L"\\" + ver;
        crashPath = NewestFileIn(verDir + L"\\crash-reports", L"crash-*.txt");
        std::wstring verLog = verDir + L"\\logs\\latest.log";
        if (FileExists(verLog)) logPath = verLog;
    }

    if (crashPath.empty())
        crashPath = NewestFileIn(FOLDER_CRASH_REPORTS, L"crash-*.txt");
    if (logPath.empty() && FileExists(FILE_MINECRAFT_LOG))
        logPath = FILE_MINECRAFT_LOG;

    std::wstring target = !crashPath.empty() ? crashPath : logPath;

    if (!target.empty()) {
        if (!crashPath.empty()) msg += L"已找到崩溃报告：\n" + crashPath + L"\n\n";
        else if (!logPath.empty()) msg += L"已找到游戏日志：\n" + logPath + L"\n\n";
        msg += L"是否打开日志/崩溃报告？";
        if (MessageBoxW(NULL, msg.c_str(), L"Minecraft 崩溃",
                        MB_YESNO | MB_ICONERROR | MB_TOPMOST) == IDYES) {
            OpenPath(target, L"未找到崩溃日志或游戏日志。");
        }
    } else {
        msg += L"未找到崩溃报告或游戏日志。";
        MessageBoxW(NULL, msg.c_str(), L"Minecraft 崩溃", MB_OK | MB_ICONERROR | MB_TOPMOST);
    }
}

void MinecraftLog_ShowLaunchError(DWORD errCode, const std::wstring& detail) {
    std::wstring msg = L"游戏启动失败。\n\n";

    WCHAR codeStr[128];
    FormatBuf(codeStr, 128, L"错误代码：%u (0x%08X)\n", errCode, errCode);
    msg += codeStr;

    WCHAR* sysMsg = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                             FORMAT_MESSAGE_IGNORE_INSERTS,
                             NULL, errCode, 0, (LPWSTR)&sysMsg, 0, NULL);
    msg += L"系统描述：";
    if (n > 0 && sysMsg) msg += TrimMessage(sysMsg);
    else msg += L"未知错误。";
    if (sysMsg) LocalFree(sysMsg);
    msg += L"\n";

    if (!detail.empty()) msg += L"\n详细信息：\n" + detail + L"\n";
    msg += L"\n启动器日志：\n" + std::wstring(FOLDER_LOG) + L"\n\n是否打开日志目录？";

    if (MessageBoxW(NULL, msg.c_str(), L"启动失败",
                    MB_YESNO | MB_ICONERROR | MB_TOPMOST) == IDYES) {
        ShellExecuteW(NULL, L"open", FOLDER_LOG, NULL, NULL, SW_SHOWNORMAL);
    }
}