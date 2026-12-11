// Check.Mirror.cpp
// SimpleCraft Launcher 1.6.0.0 - 镜像源映射
#include "Launcher.Common.h"

// ---------------------------------------------------------------------------
// Mirror mapping
// 1.6.0.0：
//   - 补上 maven.neoforged.net（NeoForge 安装器写进版本 JSON 的库只挂了这一个源，
//     之前“仅 BMCLAPI”模式下这些库仍会直连国外，校验补全经常卡住）；
//   - 新增 UrlToFallback()，给“镜像优先”的资源对象下载提供官方回落地址。
// ---------------------------------------------------------------------------
static std::wstring MapToMirror(const std::wstring& url) {
    struct PrefixMap { const WCHAR* from; const WCHAR* to; };
    static const PrefixMap map[] = {
        { L"https://launchermeta.mojang.com/",       L"https://bmclapi2.bangbang93.com/" },
        { L"https://piston-meta.mojang.com/",        L"https://bmclapi2.bangbang93.com/" },
        { L"https://piston-data.mojang.com/",        L"https://bmclapi2.bangbang93.com/" },
        { L"https://launcher.mojang.com/",           L"https://bmclapi2.bangbang93.com/" },
        { L"https://libraries.minecraft.net/",       L"https://bmclapi2.bangbang93.com/maven/" },
        { L"https://maven.minecraftforge.net/",      L"https://bmclapi2.bangbang93.com/maven/" },
        { L"https://maven.neoforged.net/releases/",  L"https://bmclapi2.bangbang93.com/maven/" },
        { L"https://maven.neoforged.net/",           L"https://bmclapi2.bangbang93.com/maven/" },
        { L"https://resources.download.minecraft.net/", L"https://bmclapi2.bangbang93.com/assets/" }
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i) {
        std::wstring from = map[i].from;
        if (url.size() >= from.size() && url.compare(0, from.size(), from) == 0) {
            return std::wstring(map[i].to) + url.substr(from.size());
        }
    }
    return std::wstring();
}

// 资源对象专用：bmclapi 的 /assets/ 反查回官方 resources.download.minecraft.net。
// 只处理这一条前缀，避免把其它 maven 库误判成 Mojang 官方地址。
std::wstring UrlToFallback(const std::wstring& url) {
    static const std::wstring mirrorRoot = L"https://bmclapi2.bangbang93.com/assets/";
    if (url.size() > mirrorRoot.size() && url.compare(0, mirrorRoot.size(), mirrorRoot) == 0) {
        return L"https://resources.download.minecraft.net/" + url.substr(mirrorRoot.size());
    }
    return std::wstring();
}

std::wstring UrlToSource(const std::wstring& url) {
    if (g_Settings.downloadSource == DSM_BMCLAPI) {
        std::wstring m = MapToMirror(url);
        if (!m.empty()) return m;
    }
    return url;
}

std::wstring UrlToMirror(const std::wstring& url) {
    std::wstring m = MapToMirror(url);
    return m.empty() ? url : m;
}

// 1.6.0.0：资源对象在“自动 / 仅 BMCLAPI”下镜像优先，减少国内网络等待；
// 镜像失败时由 DownloadWithRetry 通过 UrlToFallback 回官方。
std::wstring UrlToAssetSource(const std::wstring& url) {
    if (g_Settings.downloadSource == DSM_OFFICIAL) return url;
    std::wstring m = MapToMirror(url);
    return m.empty() ? url : m;
}
