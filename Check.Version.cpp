// Check.Version.cpp
// SimpleCraft Launcher 1.6.0.0 - 版本 / 存档扫描
#include "Launcher.Common.h"
#include <cstdio>
#include <cwctype>
#include <algorithm>
#include <vector>
// ---------------------------------------------------------------------------
// Version / world scanning
// ---------------------------------------------------------------------------
static bool NaturalGreater(const std::wstring& a, const std::wstring& b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (iswdigit(a[i]) && iswdigit(b[j])) {
            unsigned long long na = 0, nb = 0;
            while (i < a.size() && iswdigit(a[i])) { na = na * 10 + (a[i] - L'0'); ++i; }
            while (j < b.size() && iswdigit(b[j])) { nb = nb * 10 + (b[j] - L'0'); ++j; }
            if (na != nb) return na > nb;
        } else {
            WCHAR ca = (WCHAR)towlower(a[i]), cb = (WCHAR)towlower(b[j]);
            if (ca != cb) return ca > cb;
            ++i; ++j;
        }
    }
    return a.size() > b.size();
}

void ScanInstalledVersions(std::vector<std::wstring>& out) {
    out.clear();
    std::wstring pat = std::wstring(FOLDER_VERSIONS) + L"\\*";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring n = fd.cFileName;
        std::wstring js = std::wstring(FOLDER_VERSIONS) + L"\\" + n + L"\\" + n + L".json";
        if (FileExists(js)) out.push_back(n);
    } while (FindNextFileW(h, &fd));
    FindClose(h);

    std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b) {
        bool va = !a.empty() && iswdigit(a[0]);
        bool vb = !b.empty() && iswdigit(b[0]);
        if (va != vb) return va;
        return NaturalGreater(a, b);
    });
}

void ScanWorlds(std::vector<std::wstring>& out) {
    out.clear();
    std::vector<std::pair<FILETIME, std::wstring>> tmp;

    auto scanRoot = [&](const std::wstring& root) {
        std::wstring saves = root + L"\\saves";
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((saves + L"\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring path = saves + L"\\" + fd.cFileName;
            if (FileExists(path + L"\\level.dat"))
                tmp.push_back(std::make_pair(fd.ftLastWriteTime, path));
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    };

    scanRoot(FOLDER_MINECRAFT);
    {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((std::wstring(FOLDER_VERSIONS) + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                scanRoot(std::wstring(FOLDER_VERSIONS) + L"\\" + fd.cFileName);
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }

    std::sort(tmp.begin(), tmp.end(), [](const std::pair<FILETIME, std::wstring>& a,
                                         const std::pair<FILETIME, std::wstring>& b) {
        return CompareFileTime(&a.first, &b.first) > 0;
    });
    for (size_t i = 0; i < tmp.size(); ++i) out.push_back(tmp[i].second);
}

std::wstring ExtractMcVersion(const std::wstring& id) {
    for (size_t i = 0; i + 2 < id.size(); ++i) {
        if (id[i] != L'1' || id[i + 1] != L'.') continue;
        if (i > 0) {
            WCHAR prev = id[i - 1];
            if (iswalnum(prev) || prev == L'.') continue;
        }
        size_t j = i;
        int dots = 0;
        while (j < id.size() && (iswdigit(id[j]) || id[j] == L'.')) {
            if (id[j] == L'.') ++dots;
            ++j;
        }
        if (dots < 1) continue;
        std::wstring v = id.substr(i, j - i);
        while (!v.empty() && v.back() == L'.') v.pop_back();
        if (v.size() >= 3) return v;
    }

    // 1.5.7.4：26.x 起官方改用「年.次」编号（26.4 / 26.4-pre-1 / 26.4-snapshot-10）。
    // 旧实现只找 "1."，这类版本会返回空，连带 Java 需求、模组/加载器匹配全部失准。
    if (id.size() >= 4 && iswdigit(id[0]) && iswdigit(id[1]) && id[2] == L'.') {
        size_t j = 0; int dots = 0;
        while (j < id.size() && (iswdigit(id[j]) || id[j] == L'.')) {
            if (id[j] == L'.') ++dots;
            ++j;
        }
        std::wstring v = id.substr(0, j);
        while (!v.empty() && v.back() == L'.') v.pop_back();
        if (dots >= 1 && v.size() >= 4) return v;
    }
    return std::wstring();
}

// ---------------------------------------------------------------------------
// Validation
// ---------------------------------------------------------------------------
bool IsValidPlayerName(const std::wstring& name) {
    if (name.empty() || name.size() > 16) return false;
    for (size_t i = 0; i < name.size(); ++i) {
        WCHAR c = name[i];
        if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
              (c >= L'0' && c <= L'9') || c == L'_'))
            return false;
    }
    return true;
}

int VersionCategoryOf(const std::wstring& id) {
    std::wstring lower = StrLower(id);
    if (lower.find(L"neoforge") != std::wstring::npos) return VC_NEOFORGE;
    if (lower.find(L"fabric") != std::wstring::npos)   return VC_FABRIC;
    if (lower.find(L"forge") != std::wstring::npos)    return VC_FORGE;
    if (lower.find(L"optifine") != std::wstring::npos) return VC_OPTIFINE;
    return VC_VANILLA;
}

const WCHAR* VersionCategoryName(int cat) {
    switch (cat) {
        case VC_VANILLA:  return L"原版游戏";
        case VC_FORGE:    return L"Forge";
        case VC_FABRIC:   return L"Fabric";
        case VC_NEOFORGE: return L"NeoForge";
        case VC_OPTIFINE: return L"OptiFine";
        default:          return L"其他";
    }
}

void CollectVersionsByCategory(int cat, const std::vector<std::wstring>& all,
                               std::vector<std::wstring>& out) {
    out.clear();
    for (size_t i = 0; i < all.size(); ++i)
        if (VersionCategoryOf(all[i]) == cat) out.push_back(all[i]);
}
