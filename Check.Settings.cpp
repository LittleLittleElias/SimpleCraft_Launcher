// Check.Settings.cpp
// SimpleCraft Launcher 1.6.0.0 - 设置读写 / 启动器环境
#include "Launcher.Common.h"
#include "Check.Json.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>

LauncherSettings g_Settings;
std::wstring g_LastLaunchedVersion;
// ---------------------------------------------------------------------------
// Settings (UTF-16 INI)
// ---------------------------------------------------------------------------
void Settings_SetDefaults() {
    g_Settings.playerName          = L"Steve";
    g_Settings.javaPath            = L"";
    g_Settings.java8Path           = L"";
    g_Settings.java17Path          = L"";
    g_Settings.java21Path          = L"";
    g_Settings.memoryMB            = 2048;
    g_Settings.versionIsolation    = VIM_ALL;
    g_Settings.launcherVisibility  = LVM_MINIMIZE;
    g_Settings.jvmArgs             = L"-Xss4M -XX:-OmitStackTraceInFastThrow -Dfml.ignoreInvalidMinecraftCertificates=True -Dfml.ignorePatchDiscrepancies=True";
    g_Settings.javaPriority        = JP_NORMAL;
    g_Settings.downloadSource      = DSM_AUTO;
    g_Settings.communitySource     = DSM_AUTO;
    g_Settings.selectedVersion     = L"";
    g_Settings.downloadThreads     = DOWNLOAD_THREADS_DEFAULT;
    g_Settings.homeNewsMode        = 0;
    // 1.6.2.0
    g_Settings.skinMode            = 0;
    g_Settings.skinName            = L"";
    g_Settings.skinList.clear();
    g_Settings.gameWidth           = 854;
    g_Settings.gameHeight          = 480;
    g_Settings.gameFullscreen      = 0;
    g_Settings.modSource           = 0;
    g_Settings.customInfo          = L"SimpleCraft Launcher";
}

void Settings_ResetDefaults() {
    // 1.6.3.0：恢复默认设置，但保留“当前选中的版本”和已导入的皮肤文件列表。
    // 这两个属于用户已有内容/当前状态，不应该因为重置设置而消失。
    std::wstring keepVersion = g_Settings.selectedVersion;
    std::vector<std::wstring> keepSkins = g_Settings.skinList;

    Settings_SetDefaults();
    g_Settings.selectedVersion = keepVersion;
    g_Settings.skinList.swap(keepSkins);

    Settings_Save();
    LauncherLog_InfoM(L"Settings", L"已恢复默认设置（保留当前版本与 %d 个皮肤文件）",
                      (int)g_Settings.skinList.size());
}

static void EnsureUtf16BomFile(const WCHAR* path) {
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) return;
    FILE* fp = _wfopen(path, L"wb");
    if (!fp) return;
    const unsigned char bom[2] = { 0xFF, 0xFE };
    fwrite(bom, 1, 2, fp);
    fclose(fp);
}

static void Settings_SaveTo(const WCHAR* path) {
    EnsureUtf16BomFile(path);
    WCHAR buf[64];
    WritePrivateProfileStringW(L"Launcher", L"Version", LAUNCHER_VERSION, path);
    WritePrivateProfileStringW(L"Launcher", L"Language", L"zh_CN", path);
    FormatBuf(buf, 64, L"%d", g_Settings.launcherVisibility);
    WritePrivateProfileStringW(L"Launcher", L"VisibilityMode", buf, path);
    FormatBuf(buf, 64, L"%d", g_Settings.downloadSource);
    WritePrivateProfileStringW(L"Launcher", L"DownloadSourceMode", buf, path);
    FormatBuf(buf, 64, L"%d", g_Settings.communitySource);
    WritePrivateProfileStringW(L"Launcher", L"CommunitySourceMode", buf, path);
    FormatBuf(buf, 64, L"%d", g_Settings.downloadThreads);
    WritePrivateProfileStringW(L"Launcher", L"DownloadThreads", buf, path);
    FormatBuf(buf, 64, L"%d", g_Settings.homeNewsMode);
    WritePrivateProfileStringW(L"Launcher", L"HomeNewsMode", buf, path);
    WritePrivateProfileStringW(L"Launcher", L"CustomInfo", g_Settings.customInfo.c_str(), path);

    WritePrivateProfileStringW(L"Minecraft", L"PlayerName", g_Settings.playerName.c_str(), path);
    WritePrivateProfileStringW(L"Minecraft", L"JavaPath",   g_Settings.javaPath.c_str(), path);
    WritePrivateProfileStringW(L"Minecraft", L"Java8Path",  g_Settings.java8Path.c_str(), path);
    WritePrivateProfileStringW(L"Minecraft", L"Java17Path", g_Settings.java17Path.c_str(), path);
    WritePrivateProfileStringW(L"Minecraft", L"Java21Path", g_Settings.java21Path.c_str(), path);
    FormatBuf(buf, 64, L"%d", g_Settings.memoryMB);
    WritePrivateProfileStringW(L"Minecraft", L"MemoryMB", buf, path);
    FormatBuf(buf, 64, L"%d", g_Settings.versionIsolation);
    WritePrivateProfileStringW(L"Minecraft", L"VersionIsolationMode", buf, path);
    WritePrivateProfileStringW(L"Minecraft", L"JvmArgs", g_Settings.jvmArgs.c_str(), path);
    FormatBuf(buf, 64, L"%d", g_Settings.javaPriority);
    WritePrivateProfileStringW(L"Minecraft", L"JavaPriority", buf, path);
    WritePrivateProfileStringW(L"Minecraft", L"SelectedVersion", g_Settings.selectedVersion.c_str(), path);

    // 1.6.2.0：皮肤与显示
    FormatBuf(buf, 64, L"%d", g_Settings.skinMode);
    WritePrivateProfileStringW(L"Minecraft", L"SkinMode", buf, path);
    WritePrivateProfileStringW(L"Minecraft", L"SkinName", g_Settings.skinName.c_str(), path);
    FormatBuf(buf, 64, L"%d", g_Settings.gameWidth);
    WritePrivateProfileStringW(L"Minecraft", L"GameWidth", buf, path);
    FormatBuf(buf, 64, L"%d", g_Settings.gameHeight);
    WritePrivateProfileStringW(L"Minecraft", L"GameHeight", buf, path);
    FormatBuf(buf, 64, L"%d", g_Settings.gameFullscreen);
    WritePrivateProfileStringW(L"Minecraft", L"GameFullscreen", buf, path);
    FormatBuf(buf, 64, L"%d", g_Settings.modSource);
    WritePrivateProfileStringW(L"Launcher", L"ModSource", buf, path);

    FormatBuf(buf, 64, L"%d", (int)g_Settings.skinList.size());
    WritePrivateProfileStringW(L"Skins", L"Count", buf, path);
    for (size_t i = 0; i < g_Settings.skinList.size(); ++i) {
        std::wstring key = Format(L"Item%d", (int)i);
        WritePrivateProfileStringW(L"Skins", key.c_str(), g_Settings.skinList[i].c_str(), path);
    }
    // 清掉上一版多出来的条目，避免 Count 之外残留
    for (size_t i = g_Settings.skinList.size(); i < g_Settings.skinList.size() + 4; ++i) {
        std::wstring key = Format(L"Item%d", (int)i);
        WritePrivateProfileStringW(L"Skins", key.c_str(), NULL, path);
    }
}

void Settings_Save() {
    // 1.6.2.6：文件对话框/外部 Shell 可能改变进程 cwd，保存前拨回 exe 目录。
    SetCurrentDirectoryW(GetExeDir().c_str());
    Settings_SaveTo(FILE_SETTINGS);
}

static std::wstring IniGet(const WCHAR* sec, const WCHAR* key, const WCHAR* def) {
    WCHAR buf[4096] = { 0 };
    GetPrivateProfileStringW(sec, key, def, buf, 4096, FILE_SETTINGS);
    return std::wstring(buf);
}

void Settings_Load() {
    Settings_SetDefaults();
    g_Settings.playerName         = IniGet(L"Minecraft", L"PlayerName", L"Steve");
    g_Settings.javaPath           = IniGet(L"Minecraft", L"JavaPath", L"");
    g_Settings.java8Path          = IniGet(L"Minecraft", L"Java8Path", L"");
    g_Settings.java17Path         = IniGet(L"Minecraft", L"Java17Path", L"");
    g_Settings.java21Path         = IniGet(L"Minecraft", L"Java21Path", L"");
    g_Settings.memoryMB           = _wtoi(IniGet(L"Minecraft", L"MemoryMB", L"2048").c_str());
    g_Settings.versionIsolation   = _wtoi(IniGet(L"Minecraft", L"VersionIsolationMode", L"0").c_str());
    g_Settings.launcherVisibility = _wtoi(IniGet(L"Launcher",  L"VisibilityMode", L"0").c_str());
    g_Settings.jvmArgs            = IniGet(L"Minecraft", L"JvmArgs",
        L"-Xss4M -XX:-OmitStackTraceInFastThrow -Dfml.ignoreInvalidMinecraftCertificates=True -Dfml.ignorePatchDiscrepancies=True");
    g_Settings.javaPriority       = _wtoi(IniGet(L"Minecraft", L"JavaPriority", L"2").c_str());
    g_Settings.downloadSource     = _wtoi(IniGet(L"Launcher",  L"DownloadSourceMode", L"0").c_str());
    g_Settings.communitySource    = _wtoi(IniGet(L"Launcher",  L"CommunitySourceMode", L"0").c_str());
    g_Settings.selectedVersion    = IniGet(L"Minecraft", L"SelectedVersion", L"");
    g_Settings.downloadThreads    = _wtoi(IniGet(L"Launcher",  L"DownloadThreads", L"64").c_str());
    // 1.6.4.0：旧版默认值是 4；升级后没手动改过线程数的用户自动切到新的默认 64。
    std::wstring settingsVersion = IniGet(L"Launcher", L"Version", L"");
    if (settingsVersion != LAUNCHER_VERSION && g_Settings.downloadThreads == 4)
        g_Settings.downloadThreads = DOWNLOAD_THREADS_DEFAULT;
    g_Settings.homeNewsMode       = _wtoi(IniGet(L"Launcher",  L"HomeNewsMode", L"0").c_str());
    g_Settings.customInfo         = IniGet(L"Launcher", L"CustomInfo", L"SimpleCraft Launcher");

    if (!IsValidPlayerName(g_Settings.playerName)) g_Settings.playerName = L"Steve";
    if (g_Settings.memoryMB < 512)   g_Settings.memoryMB = 512;
    if (g_Settings.memoryMB > 65536) g_Settings.memoryMB = 65536;
    if (g_Settings.javaPriority < 0 || g_Settings.javaPriority > 4) g_Settings.javaPriority = JP_NORMAL;
    if (g_Settings.versionIsolation < 0 || g_Settings.versionIsolation > 1) g_Settings.versionIsolation = VIM_ALL;
    if (g_Settings.launcherVisibility < 0 || g_Settings.launcherVisibility > 2) g_Settings.launcherVisibility = LVM_MINIMIZE;
    if (g_Settings.downloadSource < 0 || g_Settings.downloadSource > 2) g_Settings.downloadSource = DSM_AUTO;
    if (g_Settings.communitySource < 0 || g_Settings.communitySource > 2) g_Settings.communitySource = DSM_AUTO;
    if (g_Settings.downloadThreads < 1)  g_Settings.downloadThreads = DOWNLOAD_THREADS_DEFAULT;
    if (g_Settings.downloadThreads > DOWNLOAD_THREADS_MAX) g_Settings.downloadThreads = DOWNLOAD_THREADS_MAX;
    if (g_Settings.homeNewsMode < 0 || g_Settings.homeNewsMode > 1) g_Settings.homeNewsMode = 0;

    // 1.6.2.0：皮肤与显示
    g_Settings.skinMode       = _wtoi(IniGet(L"Minecraft", L"SkinMode", L"0").c_str());
    g_Settings.skinName       = IniGet(L"Minecraft", L"SkinName", L"");
    g_Settings.gameWidth      = _wtoi(IniGet(L"Minecraft", L"GameWidth", L"854").c_str());
    g_Settings.gameHeight     = _wtoi(IniGet(L"Minecraft", L"GameHeight", L"480").c_str());
    g_Settings.gameFullscreen = _wtoi(IniGet(L"Minecraft", L"GameFullscreen", L"0").c_str());
    g_Settings.modSource      = _wtoi(IniGet(L"Launcher",  L"ModSource", L"0").c_str());

    g_Settings.skinList.clear();
    int skinCount = _wtoi(IniGet(L"Skins", L"Count", L"0").c_str());
    for (int i = 0; i < skinCount && i < 64; ++i) {
        std::wstring key = Format(L"Item%d", i);
        std::wstring name = IniGet(L"Skins", key.c_str(), L"");
        if (!name.empty()) g_Settings.skinList.push_back(name);
    }
    // 以磁盘为准：launcher\skins 里手动放进去的皮肤也要能列出来
    std::vector<std::wstring> onDisk;
    Skin_ScanList(onDisk);
    for (size_t i = 0; i < onDisk.size(); ++i) {
        bool found = false;
        for (size_t k = 0; k < g_Settings.skinList.size(); ++k)
            if (StrLower(g_Settings.skinList[k]) == StrLower(onDisk[i])) { found = true; break; }
        if (!found) g_Settings.skinList.push_back(onDisk[i]);
    }

    if (g_Settings.skinMode < 0 || g_Settings.skinMode > 1) g_Settings.skinMode = 0;
    if (g_Settings.skinMode == 1 && g_Settings.skinName.empty() && !g_Settings.skinList.empty())
        g_Settings.skinName = g_Settings.skinList[0];
    if (g_Settings.skinMode == 1 && g_Settings.skinName.empty()) g_Settings.skinMode = 0;
    if (g_Settings.gameWidth  < 320)  g_Settings.gameWidth  = 854;
    if (g_Settings.gameWidth  > 7680) g_Settings.gameWidth  = 7680;
    if (g_Settings.gameHeight < 240)  g_Settings.gameHeight = 480;
    if (g_Settings.gameHeight > 4320) g_Settings.gameHeight = 4320;
    if (g_Settings.gameFullscreen < 0 || g_Settings.gameFullscreen > 1) g_Settings.gameFullscreen = 0;
    if (g_Settings.modSource < 0 || g_Settings.modSource > 1) g_Settings.modSource = 0;
}

void Settings_EnsureUnicode() {
    FILE* fp = _wfopen(FILE_SETTINGS, L"rb");
    if (!fp) { Settings_Save(); return; }
    unsigned char bom[2] = { 0, 0 };
    size_t got = fread(bom, 1, 2, fp);
    fclose(fp);
    if (got == 2 && bom[0] == 0xFF && bom[1] == 0xFE) return;

    std::wstring tmp = std::wstring(FILE_SETTINGS) + L".new";
    DeleteFileW(tmp.c_str());
    Settings_SaveTo(tmp.c_str());
    if (MoveFileExW(tmp.c_str(), FILE_SETTINGS, MOVEFILE_REPLACE_EXISTING)) {
        LauncherLog_Info(L"设置文件已升级为 UTF-16 编码");
    } else {
        DeleteFileW(tmp.c_str());
        LauncherLog_Warn(L"设置文件编码升级失败，继续使用原文件");
    }
}

bool InitLauncherEnvironment() {
    const std::wstring dirs[] = {
        FOLDER_LAUNCHER, FOLDER_LOG, FOLDER_LIB, FOLDER_CACHE,
        FOLDER_MINECRAFT, FOLDER_VERSIONS, FOLDER_LIBRARIES, FOLDER_ASSETS,
        std::wstring(FOLDER_ASSETS) + L"\\indexes", std::wstring(FOLDER_ASSETS) + L"\\objects",
        FOLDER_MODS, FOLDER_MODPACKS, FOLDER_RESOURCEPACKS, FOLDER_SHADERPACKS,
        FOLDER_SAVES, std::wstring(FOLDER_MINECRAFT) + L"\\logs", FOLDER_CRASH_REPORTS
    };
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); ++i) {
        if (!EnsureFolder(dirs[i])) return false;
    }
    if (GetFileAttributesW(FILE_SETTINGS) == INVALID_FILE_ATTRIBUTES) {
        Settings_SetDefaults();
        Settings_SaveTo(FILE_SETTINGS);
    }
    return true;
}

bool CheckLauncherFiles() {
    if (!FileExists(FILE_SETTINGS)) return false;
    if (!DirExists(FOLDER_LOG)) return false;
    if (!DirExists(FOLDER_LIB)) return false;
    if (!DirExists(FOLDER_CACHE)) return false;
    return true;
}

bool CheckMinecraftFiles() {
    const WCHAR* dirs[] = { FOLDER_MINECRAFT, FOLDER_VERSIONS, FOLDER_LIBRARIES, FOLDER_ASSETS };
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); ++i) {
        if (!DirExists(dirs[i]) && !EnsureFolder(dirs[i])) return false;
    }
    return true;
}

void EnsureLauncherProfiles(const std::wstring& mcver) {
    std::wstring path = AbsPath(std::wstring(FOLDER_MINECRAFT) + L"\\launcher_profiles.json");

    if (FileExists(path)) {
        std::wstring w = ReadFileUtf8W(path);
        if (!w.empty()) {
            mj::Value root;
            if (mj::Parse(W2U8(w), root) && root.find("profiles")) {
                return;
            }
        }
    }

    EnsureFolder(FOLDER_MINECRAFT);

    SYSTEMTIME st;
    GetSystemTime(&st);
    WCHAR timeBuf[64];
    FormatBuf(timeBuf, 64, L"%04d-%02d-%02dT%02d:%02d:%02d.0000Z",
              st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    WCHAR tokenBuf[64];
    srand(GetTickCount());
    FormatBuf(tokenBuf, 64, L"%08x%08x%08x%08x", rand(), rand(), rand(), rand());

    std::wstring verId = mcver.empty() ? L"latest-release" : mcver;

    std::wstring json = L"{\n"
        L"    \"profiles\": {\n"
        L"        \"SimpleCraft\": {\n"
        L"            \"icon\": \"Grass\",\n"
        L"            \"name\": \"SimpleCraft\",\n"
        L"            \"lastVersionId\": \"" + verId + L"\",\n"
        L"            \"type\": \"custom\",\n"
        L"            \"lastUsed\": \"" + timeBuf + L"\"\n"
        L"        }\n"
        L"    },\n"
        L"    \"selectedProfile\": \"SimpleCraft\",\n"
        L"    \"clientToken\": \"" + tokenBuf + L"\",\n"
        L"    \"authenticationDatabase\": {},\n"
        L"    \"launcherVersion\": {\n"
        L"        \"name\": \"" LAUNCHER_VERSION "\",\n"
        L"        \"format\": 21\n"
        L"    }\n"
        L"}\n";

    std::string u = W2U8(json);
    std::wstring tmp = path + L".part";
    FILE* fp = _wfopen(tmp.c_str(), L"wb");
    if (fp) {
        fwrite(u.data(), 1, u.size(), fp);
        fclose(fp);
        if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            LauncherLog_Info(L"已生成 launcher_profiles.json");
        } else {
            DeleteFileW(tmp.c_str());
            LauncherLog_Error(L"重命名 launcher_profiles.json 失败");
        }
    } else {
        LauncherLog_Error(L"无法创建 launcher_profiles.json");
    }
}


