// Mod.Download.cpp
// SimpleCraft Launcher 1.6.0.0 - Modrinth 文件下载
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "Mod.Internal.h"
#include "Modpack.Install.h"
#include <cstdio>
#include <algorithm>
#include <vector>
static std::wstring DestinationFolder(int kind, const std::wstring& worldDir, const std::wstring& gameRoot) {
    switch (kind) {
        case MK_MOD:          return gameRoot + L"\\mods";
        case MK_MODPACK:      return FOLDER_MODPACKS;
        case MK_RESOURCEPACK: return gameRoot + L"\\resourcepacks";
        case MK_SHADER:       return gameRoot + L"\\shaderpacks";
        case MK_DATAPACK:     return worldDir + L"\\datapacks";
        default:              return gameRoot + L"\\mods";
    }
}

struct DownloadFileParam { std::wstring downloadUrl, filename, sha1, renameTo; long long size; int kind; std::wstring worldDir, gameRoot; HWND hNotify; };

static DWORD WINAPI DownloadFileThread(LPVOID p) {
    DownloaderThreadScope scope;
    SetCurrentDirectoryW(GetExeDir().c_str());
    DownloadFileParam* param = (DownloadFileParam*)p;
    int kind = param->kind;
    const WCHAR* kindName = Modrinth_KindName(kind);
    std::wstring fileName = SanitizeFileName(param->filename);
    if (fileName.empty()) fileName = L"download";
    if (!param->renameTo.empty()) {
        std::wstring renamed = SanitizeFileName(param->renameTo);
        if (!renamed.empty()) fileName = renamed;
    }

    std::wstring gameRoot = param->gameRoot.empty() ? FOLDER_MINECRAFT : param->gameRoot;
    std::wstring folder = DestinationFolder(kind, param->worldDir, gameRoot);
    EnsureFolder(folder);
    std::wstring dest = folder + L"\\" + fileName;

    // 1.6.4.0：整合包 / Mod / 资源包下载时固定显示两行阶段。
    Progress_SetStage(STAGE_MOD_FILE);
    int threads = Downloader_GetDownloadThreads();
    Progress_SetTask(Format(L"正在下载 %ls: %ls（%d 线程）", kindName, fileName.c_str(), threads).c_str());
    LauncherLog_Info(L"开始下载 %ls: %ls（%lld 字节，%d 线程）", kindName, fileName.c_str(), param->size, threads);
    std::wstring finalUrl = ModrinthCdn(param->downloadUrl);
    bool ok = Downloader_HttpGetToFileMulti(finalUrl, dest, 0, 100, param->sha1, param->size);
    if (!ok && finalUrl != param->downloadUrl && !Progress_IsCancelled()) {
        // 1.5.7.3：镜像 CDN 挂了就用官方地址再下一次，避免“文件明明能下却报失败”
        LauncherLog_Warn(L"社区镜像下载失败，改用官方 CDN 重试: %ls", param->downloadUrl.c_str());
        ok = Downloader_HttpGetToFileMulti(param->downloadUrl, dest, 0, 100, param->sha1, param->size);
    }
    if (!ok) {
        SetModError(Format(L"下载 %ls 失败：%ls", fileName.c_str(), Downloader_LastError().c_str()));
        if (param->hNotify) PostMessageW(param->hNotify, WM_APP_INSTALL_DONE, INSTALL_MSG_MOD_FAIL | kind, 0);
    } else if (kind == MK_MODPACK) {
        Progress_SetStage(STAGE_MOD_PREPARE);
        Progress_SetTask(L"准备安装整合包...");
        // 1.6.2.6：整合包不再只是“下载一个 .mrpack”。下载完直接解析、装加载器、
        // 下载 index 文件、解压 overrides，并生成可启动的隔离版本。
        Progress_SetTask(L"安装整合包...");
        std::wstring vid, perr;
        if (!Modpack_InstallFile(dest, vid, perr)) {
            SetModError(perr.empty() ? L"整合包安装失败" : perr);
            if (param->hNotify) PostMessageW(param->hNotify, WM_APP_INSTALL_DONE, INSTALL_MSG_MOD_FAIL | kind, 0);
        } else {
            // 1.6.2.6：设置写入和切页统一交给 UI 线程的 WM_APP_INSTALL_DONE 处理，
            // 下载线程不再直接改 g_Settings / 调 Settings_Save，避免和设置页同时保存。
            LauncherLog_Info(L"整合包安装完成: %ls", vid.c_str());
            if (param->hNotify) PostMessageW(param->hNotify, WM_APP_INSTALL_DONE, INSTALL_MSG_MOD_OK | kind, 0);
        }
    } else {
        Progress_SetStage(STAGE_MOD_PREPARE);
        Progress_SetTask(Format(L"准备安装 %ls...", kindName).c_str());
        Progress_SetPercent(100);
        UI_SetStatus(L"%ls 已下载：%ls", kindName, dest.c_str());
        LauncherLog_Info(L"%ls 下载完成: %ls", kindName, dest.c_str());
        if (param->hNotify) PostMessageW(param->hNotify, WM_APP_INSTALL_DONE, INSTALL_MSG_MOD_OK | kind, 0);
    }
    delete param;
    return 0;
}

bool Modrinth_DownloadFileAsync(const std::wstring& downloadUrl, const std::wstring& filename, const std::wstring& sha1, long long size, int kind, const std::wstring& worldDir, const std::wstring& gameRoot, HWND hNotify, const std::wstring& renameTo) {
    if (downloadUrl.empty()) return false;
    if (kind == MK_DATAPACK && worldDir.empty()) { SetModError(L"安装数据包前请先选择一个存档"); return false; }
    DownloadFileParam* p = new DownloadFileParam{ downloadUrl, filename, sha1, renameTo, size, kind, worldDir, gameRoot, hNotify };
    HANDLE h = CreateThread(NULL, 0, DownloadFileThread, p, 0, NULL);
    if (h) { CloseHandle(h); return true; }
    delete p;
    return false;
}
