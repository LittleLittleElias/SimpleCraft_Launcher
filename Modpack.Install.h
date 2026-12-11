// Modpack.Install.h
// SimpleCraft Launcher 1.6.2.6 - .mrpack 安装入口
#pragma once
#include "Launcher.Common.h"

bool Modpack_InstallFile(const std::wstring& mrpack, std::wstring& outVersionId, std::wstring& err);
std::wstring Modpack_LastInstalledVersion();
