// Logger.Launcher.cpp
// SimpleCraft Launcher 1.6.0.0
#include "Launcher.Common.h"
#include <cstdio>
#include <cstdarg>
#include <shellapi.h>
#include <shlobj.h>

#ifndef PROCESSOR_ARCHITECTURE_ARM64
#define PROCESSOR_ARCHITECTURE_ARM64 12
#endif

static FILE*            g_pLogFile   = NULL;
static CRITICAL_SECTION g_logCs;
static BOOL             g_bLogInited = FALSE;
static std::wstring     g_logPath;

static std::wstring MakeLogPath() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    // 1.6.3.0：用户指定的日志名，例如 2026.12.9-18.01.log
    // 月/日/时不补零，分钟补零，便于按时间排序。
    return Format(L"%ls\\%04d.%d.%d-%d.%02d.log", FOLDER_LOG,
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
}

static unsigned long long ProcessUptimeMs() {
    FILETIME create, exit, kernel, user, now;
    if (!GetProcessTimes(GetCurrentProcess(), &create, &exit, &kernel, &user)) return 0;
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER c, n;
    c.LowPart = create.dwLowDateTime; c.HighPart = create.dwHighDateTime;
    n.LowPart = now.dwLowDateTime;    n.HighPart = now.dwHighDateTime;
    if (n.QuadPart <= c.QuadPart) return 0;
    return (unsigned long long)((n.QuadPart - c.QuadPart) / 10000ULL);
}

static const WCHAR* ModuleOrLauncher(const WCHAR* module) {
    return (module && module[0]) ? module : L"Launcher";
}

static void WriteLogLine(const WCHAR* level, const WCHAR* module, const WCHAR* fmt, va_list args) {
    WCHAR szMsg[2048] = { 0 };
    _vsnwprintf(szMsg, 2047, fmt, args);
    szMsg[2047] = L'\0';

    SYSTEMTIME st;
    GetLocalTime(&st);

    const WCHAR* mod = ModuleOrLauncher(module);
    WCHAR szLine[2600] = { 0 };
    // 仿照 PCL：时间.毫秒 级别 <线程号 · 上下文> [模块] 内容
    _snwprintf(szLine, 2599, L"%02d:%02d:%02d.%03d %ls <%lu · %ls> [%ls] %ls\r\n",
               st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
               level, (unsigned long)GetCurrentThreadId(), mod, mod, szMsg);
    szLine[2599] = L'\0';

    OutputDebugStringW(szLine);
    if (!g_bLogInited || !g_pLogFile) return;

    int nLen = WideCharToMultiByte(CP_UTF8, 0, szLine, -1, NULL, 0, NULL, NULL);
    if (nLen <= 1) return;
    std::vector<char> buf((size_t)nLen);
    WideCharToMultiByte(CP_UTF8, 0, szLine, -1, buf.data(), nLen, NULL, NULL);

    EnterCriticalSection(&g_logCs);
    if (g_pLogFile) {
        fwrite(buf.data(), 1, (size_t)nLen - 1, g_pLogFile);
        fflush(g_pLogFile);
    }
    LeaveCriticalSection(&g_logCs);
}

static void WriteLog(const WCHAR* level, const WCHAR* module, const WCHAR* fmt, ...) {
    va_list ap; va_start(ap, fmt); WriteLogLine(level, module, fmt, ap); va_end(ap);
}

bool LauncherLog_Init() {
    EnsureFolder(FOLDER_LOG);
    g_logPath = MakeLogPath();
    g_pLogFile = _wfopen(g_logPath.c_str(), L"ab");
    if (!g_pLogFile) return false;

    _fseeki64(g_pLogFile, 0, SEEK_END);
    if (_ftelli64(g_pLogFile) == 0) {
        fwrite("\xEF\xBB\xBF", 1, 3, g_pLogFile);
        fflush(g_pLogFile);
    }
    InitializeCriticalSection(&g_logCs);
    g_bLogInited = TRUE;

    WriteLog(L"I", L"Logger", L"开始写入日志文件");
    WriteLog(L"I", L"Application", L"程序版本：%ls %ls", LAUNCHER_NAME, LAUNCHER_VERSION);
    WriteLog(L"I", L"Application", L"程序路径：%ls", GetExeDir().c_str());
    WriteLog(L"I", L"Application", L"启动耗时：%llu ms", ProcessUptimeMs());

    OSVERSIONINFOW osvi = { sizeof(osvi) };
    #pragma warning(push)
    #pragma warning(disable: 4996)
    GetVersionExW(&osvi);
    #pragma warning(pop)
    WriteLog(L"I", L"Application", L"操作系统：Windows %u.%u (Build %u)",
             osvi.dwMajorVersion, osvi.dwMinorVersion, osvi.dwBuildNumber);
    WriteLog(L"I", L"Application", L"系统编码：ANSI %u / OEM %u", GetACP(), GetOEMCP());

    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    const WCHAR* arch = L"Unknown";
    if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64) arch = L"x64";
    else if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_INTEL) arch = L"x86";
    else if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64) arch = L"ARM64";
    else if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM) arch = L"ARM";
    WriteLog(L"I", L"Application", L"系统架构：%ls", arch);
    WriteLog(L"I", L"Application", L"管理员权限：%ls", IsUserAnAdmin() ? L"是" : L"否");

    MEMORYSTATUSEX ms = { sizeof(ms) };
    if (GlobalMemoryStatusEx(&ms)) {
        WriteLog(L"I", L"Application", L"物理内存：%llu MB（可用 %llu MB）",
                 (unsigned long long)(ms.ullTotalPhys / (1024ULL * 1024ULL)),
                 (unsigned long long)(ms.ullAvailPhys / (1024ULL * 1024ULL)));
    }

    HDC hdc = GetDC(NULL);
    if (hdc) {
        WriteLog(L"I", L"FormMain", L"系统 DPI：%d", GetDeviceCaps(hdc, LOGPIXELSX));
        ReleaseDC(NULL, hdc);
    }
    WriteLog(L"I", L"Logger", L"日志文件路径：%ls", g_logPath.c_str());
    WriteLog(L"I", L"Application", L"启动阶段：日志系统就绪");
    return true;
}

void LauncherLog_Close() {
    if (!g_bLogInited) return;
    WriteLog(L"I", L"Application", L"启动器退出");
    WriteLog(L"I", L"Application", L"本次运行耗时：%llu ms", ProcessUptimeMs());

    g_bLogInited = FALSE;   // 先关掉写入开关，仍在退出的工作线程会直接返回
    EnterCriticalSection(&g_logCs);
    if (g_pLogFile) { fflush(g_pLogFile); fclose(g_pLogFile); g_pLogFile = NULL; }
    LeaveCriticalSection(&g_logCs);
    // 这里故意不 DeleteCriticalSection：进程退出瞬间仍可能有工作线程调用日志，
    // 删掉临界区会让它们进入已释放的对象而崩溃；进程随即结束，保留没有代价。
}

void LauncherLog_Info(const WCHAR* fmt, ...) {
    va_list ap; va_start(ap, fmt); WriteLogLine(L"I", L"Launcher", fmt, ap); va_end(ap);
}
void LauncherLog_Warn(const WCHAR* fmt, ...) {
    va_list ap; va_start(ap, fmt); WriteLogLine(L"W", L"Launcher", fmt, ap); va_end(ap);
}
void LauncherLog_Error(const WCHAR* fmt, ...) {
    va_list ap; va_start(ap, fmt); WriteLogLine(L"E", L"Launcher", fmt, ap); va_end(ap);
}
void LauncherLog_InfoM(const WCHAR* module, const WCHAR* fmt, ...) {
    va_list ap; va_start(ap, fmt); WriteLogLine(L"I", module, fmt, ap); va_end(ap);
}
void LauncherLog_WarnM(const WCHAR* module, const WCHAR* fmt, ...) {
    va_list ap; va_start(ap, fmt); WriteLogLine(L"W", module, fmt, ap); va_end(ap);
}
void LauncherLog_ErrorM(const WCHAR* module, const WCHAR* fmt, ...) {
    va_list ap; va_start(ap, fmt); WriteLogLine(L"E", module, fmt, ap); va_end(ap);
}

std::wstring LauncherLog_GetPath() {
    return g_logPath;
}

std::wstring LauncherLog_GetGameConsolePath() {
    if (g_logPath.empty()) return std::wstring(FOLDER_LOG) + L"\\game-console.log";
    size_t slash = g_logPath.find_last_of(L"\\/");
    size_t dot = g_logPath.find_last_of(L'.');
    std::wstring base = (dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash))
        ? g_logPath.substr(0, dot) : g_logPath;
    return base + L"-game.log";
}

void LauncherLog_ShowError(const WCHAR* title, const WCHAR* msg) {
    LauncherLog_Error(L"%ls: %ls", title ? title : L"错误", msg ? msg : L"");
    MessageBoxW(NULL, msg, title, MB_OK | MB_ICONERROR | MB_TOPMOST);
}
