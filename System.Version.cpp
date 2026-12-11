// System.Version.cpp
// SimpleCraft Launcher 1.6.0.0 - Windows 版本检测
#include "Launcher.Common.h"

#ifndef PROCESSOR_ARCHITECTURE_ARM64
#define PROCESSOR_ARCHITECTURE_ARM64 12
#endif

bool System_IsWin7OrGreater() {
    typedef LONG (WINAPI *RtlGetVersionPtr)(PRTL_OSVERSIONINFOW);
    HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
    if (!hNtdll) return true;
    RtlGetVersionPtr p = (RtlGetVersionPtr)GetProcAddress(hNtdll, "RtlGetVersion");
    if (!p) return true;
    RTL_OSVERSIONINFOW osvi = {};
    osvi.dwOSVersionInfoSize = sizeof(osvi);
    if (p(&osvi) != 0) return true;
    if (osvi.dwMajorVersion > 6) return true;
    if (osvi.dwMajorVersion == 6 && osvi.dwMinorVersion >= 1) return true;
    return false;
}

bool System_IsWin10OrGreater() {
    typedef LONG (WINAPI *RtlGetVersionPtr)(PRTL_OSVERSIONINFOW);
    HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
    if (!hNtdll) return false;
    RtlGetVersionPtr p = (RtlGetVersionPtr)GetProcAddress(hNtdll, "RtlGetVersion");
    if (!p) return false;
    RTL_OSVERSIONINFOW osvi = {};
    osvi.dwOSVersionInfoSize = sizeof(osvi);
    if (p(&osvi) != 0) return false;
    return osvi.dwMajorVersion >= 10;
}

bool System_IsWin7() {
    typedef LONG (WINAPI *RtlGetVersionPtr)(PRTL_OSVERSIONINFOW);
    HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
    if (!hNtdll) return false;
    RtlGetVersionPtr p = (RtlGetVersionPtr)GetProcAddress(hNtdll, "RtlGetVersion");
    if (!p) return false;
    RTL_OSVERSIONINFOW osvi = {};
    osvi.dwOSVersionInfoSize = sizeof(osvi);
    if (p(&osvi) != 0) return false;
    return osvi.dwMajorVersion == 6 && osvi.dwMinorVersion == 1;
}

bool System_Is64BitOS() {
    BOOL wow64 = FALSE;
    if (IsWow64Process(GetCurrentProcess(), &wow64) && wow64) return true;
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    return si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ||
           si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64;
}

bool System_CanWriteExeDir() {
    std::wstring probe = AbsPath(FOLDER_LAUNCHER) + L"\\.write_test";
    EnsureFolder(AbsPath(FOLDER_LAUNCHER));
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    DeleteFileW(probe.c_str());
    return true;
}
