// Check.Files.cpp
// SimpleCraft Launcher 1.6.0.0 - 路径 / 文件 / 目录
#include "Launcher.Common.h"
#include <cstdio>
#include <algorithm>
#include <vector>
// ---------------------------------------------------------------------------
// Path helpers
// ---------------------------------------------------------------------------
std::wstring GetExeDir() {
    static std::wstring cached;
    if (!cached.empty()) return cached;
    std::vector<WCHAR> buf(32768, 0);
    DWORD n = GetModuleFileNameW(NULL, &buf[0], (DWORD)buf.size());
    if (n == 0) { cached = L"."; return cached; }
    std::wstring s(&buf[0], n);
    size_t p = s.find_last_of(L"\\/");
    cached = (p != std::wstring::npos) ? s.substr(0, p) : std::wstring(L".");
    return cached;
}

bool FileExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool DirExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

long long FileSizeOf(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return -1;
    if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return -1;
    return ((long long)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
}

std::wstring FormatSize(long long bytes) {
    if (bytes < 0) return L"?";
    if (bytes < 1024) return Format(L"%.0f B", (double)bytes);
    double v = (double)bytes;
    const WCHAR* units[] = { L"KB", L"MB", L"GB", L"TB" };
    for (int i = 0; i < 4; ++i) {
        v /= 1024.0;
        if (v < 1024.0 || i == 3) return Format(L"%.1f %ls", v, units[i]);
    }
    return Format(L"%.0f B", (double)bytes);
}

std::wstring PathJoin(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    if (b.size() >= 2 && b[1] == L':') return b;
    if (b.size() >= 2 && b[0] == L'\\' && b[1] == L'\\') return b;
    std::wstring r = a;
    if (r.back() != L'\\' && r.back() != L'/') r += L'\\';
    return r + b;
}

std::wstring FileNameOf(const std::wstring& path) {
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring::npos ? path : path.substr(p + 1);
}

std::wstring StrLower(const std::wstring& s) {
    std::wstring r = s;
    for (size_t i = 0; i < r.size(); ++i) r[i] = (WCHAR)towlower(r[i]);
    return r;
}

std::wstring AbsPath(const std::wstring& path) {
    // 1.6.1.0：空路径表示启动器根目录，避免“设置 -> 其他”里数据目录显示为空、
    // “打开数据目录”按钮也打不开任何位置。
    if (path.empty()) return GetExeDir();
    if (path.size() >= 2 && path[1] == L':') return path;
    if (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\') return path;
    if (path[0] == L'\\') return path;
    std::wstring combined = PathJoin(GetExeDir(), path);
    std::vector<WCHAR> full(32768, 0);
    DWORD n = GetFullPathNameW(combined.c_str(), (DWORD)full.size(), &full[0], NULL);
    if (n > 0 && n < full.size()) return std::wstring(&full[0], n);
    return combined;
}

// ---------------------------------------------------------------------------
// Directories / files
// ---------------------------------------------------------------------------
static bool CreateDirRecursive(const std::wstring& path) {
    if (path.empty()) return false;
    std::wstring p = path;
    while (p.size() > 1 && (p.back() == L'\\' || p.back() == L'/')) {
        if (p.size() == 3 && p[1] == L':') break;
        p.pop_back();
    }
    if (p.empty()) return false;
    DWORD a = GetFileAttributesW(p.c_str());
    if (a != INVALID_FILE_ATTRIBUTES) return (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
    size_t pos = p.find_last_of(L"\\/");
    if (pos != std::wstring::npos) {
        std::wstring parent = p.substr(0, pos);
        if (!parent.empty() && !(parent.size() == 2 && parent[1] == L':'))
            CreateDirRecursive(parent);
    }
    if (CreateDirectoryW(p.c_str(), NULL)) return true;
    // 注意：GetFileAttributesW 失败时返回 INVALID_FILE_ATTRIBUTES(0xFFFFFFFF)，
    // 直接与 FILE_ATTRIBUTE_DIRECTORY 做位与会得到非零值，被误判成“目录已存在”
    DWORD attr = GetFileAttributesW(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool EnsureFolder(const std::wstring& path) { return CreateDirRecursive(path); }

bool EnsureFile(const std::wstring& path, const std::wstring& content) {
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    FILE* fp = _wfopen(path.c_str(), L"wb");
    if (!fp) return false;
    std::string u = W2U8(content);
    if (!u.empty()) fwrite(u.data(), 1, u.size(), fp);
    fclose(fp);
    return true;
}

// ---------------------------------------------------------------------------
// 1.6.2.1：文件夹统一为 Launcher / Minecraft（1.6.1.1 曾统一为小写）
// Windows 文件系统不区分大小写，仅改常量不会改变资源管理器里显示的名字，
// 因此这里用“旧名 -> 临时名 -> 新名”的方式做一次大小写重命名。
// ---------------------------------------------------------------------------
static std::wstring ParentDirOf(const std::wstring& path) {
    size_t p = path.find_last_of(L"\\/");
    return (p == std::wstring::npos) ? std::wstring() : path.substr(0, p);
}

static bool RenameDirCase(const std::wstring& path, const std::wstring& desiredName) {
    if (!DirExists(path)) return false;
    // 常量本身已是小写，不能拿 FileNameOf(path) 判断；必须读取磁盘上的真实文件名。
    WIN32_FIND_DATAW fd = {};
    HANDLE hFind = FindFirstFileW(path.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return false;
    std::wstring current = fd.cFileName;
    FindClose(hFind);
    if (current == desiredName) return true;

    std::wstring parent = ParentDirOf(path);
    std::wstring target = parent.empty() ? desiredName : (parent + L"\\" + desiredName);
    DWORD ta = GetFileAttributesW(target.c_str());
    if (ta != INVALID_FILE_ATTRIBUTES && !(ta & FILE_ATTRIBUTE_DIRECTORY)) return false;

    std::wstring tmp = target + L".__case_tmp";
    for (int i = 0; i < 100 && DirExists(tmp); ++i) tmp += L"x";
    if (!MoveFileW(path.c_str(), tmp.c_str())) return false;
    if (!MoveFileW(tmp.c_str(), target.c_str())) {
        MoveFileW(tmp.c_str(), path.c_str());
        return false;
    }
    LauncherLog_Info(L"文件夹大小写已调整：%ls -> %ls", current.c_str(), desiredName.c_str());
    return true;
}

void System_MigrateLegacyFolders() {
    // 根目录优先，内部目录随后；失败不阻断启动，后续 EnsureFolder 会按新名字创建。
    RenameDirCase(FOLDER_LAUNCHER, L"Launcher");
    RenameDirCase(FOLDER_MINECRAFT, L"Minecraft");
    RenameDirCase(FOLDER_LOG, L"log");
    RenameDirCase(FOLDER_LIB, L"lib");
    RenameDirCase(FOLDER_CACHE, L"cache");
}

