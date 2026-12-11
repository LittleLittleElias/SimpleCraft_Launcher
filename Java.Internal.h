// Java.Internal.h
// SimpleCraft Launcher 1.6.0.0 - Java 模块内部声明
#pragma once
#include "Launcher.Common.h"
#include <map>

extern CRITICAL_SECTION g_javaVerCs;
extern INIT_ONCE        g_javaVerCsOnce;
extern std::map<std::wstring, int> g_javaVerCache;
struct JavaVerLock { JavaVerLock(); ~JavaVerLock(); };

int CheckJavaVersion(const std::wstring& exe);
std::wstring JavaKey(const std::wstring& exe);
