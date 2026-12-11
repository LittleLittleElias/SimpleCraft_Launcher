// Game.Args.cpp
// SimpleCraft Launcher 1.6.0.0 - 参数 / UUID / 继承合并 / natives / 启动脚本
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "Version.Merge.h"
#include <cstdio>
#include <algorithm>
#include <set>
// 1.6.2.6：由启动前解析到的实际 Java 决定 natives 架构。
bool g_Java32 = false;
// ---------------------------------------------------------------------------
// Offline UUID (MD5 of "OfflinePlayer:<name>")
// ---------------------------------------------------------------------------
struct MD5State { unsigned int s[4]; size_t n; unsigned char buf[64]; };

unsigned int Rol(unsigned int x, int c) { return (x << c) | (x >> (32 - c)); }

void Md5Block(MD5State& st, const unsigned char* p) {
    static const unsigned int K[64] = {
        0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
        0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
        0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
        0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
        0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
        0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
        0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
        0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391
    };
    static const int R[64] = {
        7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
        5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
        4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
        6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
    };
    unsigned int a = st.s[0], b = st.s[1], c = st.s[2], d = st.s[3];
    unsigned int M[16];
    for (int i = 0; i < 16; ++i)
        M[i] = p[i * 4] | (p[i * 4 + 1] << 8) | (p[i * 4 + 2] << 16) | (p[i * 4 + 3] << 24);
    for (int i = 0; i < 64; ++i) {
        unsigned int f; int g;
        if (i < 16)      { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) % 16; }
        else if (i < 48) { f = b ^ c ^ d;          g = (3 * i + 5) % 16; }
        else             { f = c ^ (b | ~d);       g = (7 * i) % 16; }
        unsigned int tmp = d; d = c; c = b;
        b = b + Rol(a + f + K[i] + M[g], R[i]);
        a = tmp;
    }
    st.s[0] += a; st.s[1] += b; st.s[2] += c; st.s[3] += d;
}

void Md5Bytes(const unsigned char* data, size_t n, unsigned char out[16]) {
    MD5State st;
    st.s[0] = 0x67452301; st.s[1] = 0xefcdab89; st.s[2] = 0x98badcfe; st.s[3] = 0x10325476;
    st.n = 0;
    for (size_t i = 0; i < n; ++i) {
        st.buf[st.n++] = data[i];
        if (st.n == 64) { Md5Block(st, st.buf); st.n = 0; }
    }
    unsigned long long bits = (unsigned long long)n * 8;
    unsigned char pad[72];
    size_t padLen = 0;
    pad[padLen++] = 0x80;
    while ((st.n + padLen) % 64 != 56) pad[padLen++] = 0;
    for (int i = 0; i < 8; ++i) pad[padLen++] = (unsigned char)(bits >> (8 * i));
    for (size_t i = 0; i < padLen; ++i) {
        st.buf[st.n++] = pad[i];
        if (st.n == 64) { Md5Block(st, st.buf); st.n = 0; }
    }
    for (int i = 0; i < 4; ++i) {
        out[i * 4]     = (unsigned char)(st.s[i]);
        out[i * 4 + 1] = (unsigned char)(st.s[i] >> 8);
        out[i * 4 + 2] = (unsigned char)(st.s[i] >> 16);
        out[i * 4 + 3] = (unsigned char)(st.s[i] >> 24);
    }
}

std::wstring OfflineUuid(const std::wstring& name) {
    std::string s = "OfflinePlayer:" + W2U8(name);
    unsigned char h[16];
    Md5Bytes((const unsigned char*)s.data(), s.size(), h);
    h[6] = (h[6] & 0x0F) | 0x30;
    h[8] = (h[8] & 0x3F) | 0x80;
    WCHAR buf[40];
    FormatBuf(buf, 40, L"%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x",
              h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7],
              h[8], h[9], h[10], h[11], h[12], h[13], h[14], h[15]);
    return std::wstring(buf);
}

// ---------------------------------------------------------------------------
// Quoting / tokenising
// ---------------------------------------------------------------------------
std::wstring Game_QuoteArg(const std::wstring& s) {
    if (s.empty()) return L"\"\"";
    if (s.find_first_of(L" \t\"") == std::wstring::npos) return s;
    std::wstring out = L"\"";
    int backslashes = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        WCHAR c = s[i];
        if (c == L'\\') { ++backslashes; continue; }
        if (c == L'"') {
            out.append((size_t)backslashes * 2 + 1, L'\\');
            out += L'"';
        } else {
            out.append((size_t)backslashes, L'\\');
            out += c;
        }
        backslashes = 0;
    }
    out.append((size_t)backslashes * 2, L'\\');
    out += L'"';
    return out;
}

std::vector<std::wstring> Tokenize(const std::wstring& s) {
    std::vector<std::wstring> out;
    std::wstring cur;
    bool inQuote = false, has = false;
    for (size_t i = 0; i < s.size(); ++i) {
        WCHAR c = s[i];
        if (c == L'"') { inQuote = !inQuote; has = true; continue; }
        if (!inQuote && (c == L' ' || c == L'\t')) {
            if (has || !cur.empty()) { out.push_back(cur); cur.clear(); has = false; }
        } else {
            cur += c;
            has = true;
        }
    }
    if (has || !cur.empty()) out.push_back(cur);
    return out;
}

// ---------------------------------------------------------------------------
// Arguments
// ---------------------------------------------------------------------------
void ExtractArg(const mj::Value& v, const RuleContext& ctx, std::vector<std::wstring>& out) {
    if (v.type == mj::Value::STRING) {
        out.push_back(U82W(v.str));
        return;
    }
    if (v.type != mj::Value::OBJECT) return;
    if (!RulesAllow(v, ctx)) return;
    const mj::Value* val = v.find("value");
    if (!val) return;
    if (val->type == mj::Value::STRING) {
        out.push_back(U82W(val->str));
    } else if (val->type == mj::Value::ARRAY) {
        for (size_t i = 0; i < val->arr.size(); ++i) {
            if (val->arr[i].type == mj::Value::STRING) out.push_back(U82W(val->arr[i].str));
        }
    }
}

// ---------------------------------------------------------------------------
// inheritsFrom
// ---------------------------------------------------------------------------
bool MergeInherits(mj::Value& root, const std::wstring& versionId) {
    return MergeVersionJson(root, versionId, 12, true);
}

// ---------------------------------------------------------------------------
// Natives
// ---------------------------------------------------------------------------
long long FileStamp(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return 0;
    long long size = ((long long)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
    // 1.6.2.6：只取大小会让“同尺寸替换”的 natives 缓存永远不重解压，把时间也并进指纹。
    long long ticks = ((long long)fad.ftLastWriteTime.dwHighDateTime << 32) |
                      fad.ftLastWriteTime.dwLowDateTime;
    unsigned long long sig = (unsigned long long)size * 1099511628211ULL ^ (unsigned long long)ticks;
    return (long long)sig;
}

void DeleteDirRecursive(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring p = dir + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) DeleteDirRecursive(p);
            else { SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(p.c_str()); }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}

bool ExtractNatives(const std::wstring& jar, const std::wstring& dir) {
    if (!FileExists(jar)) {
        LauncherLog_Warn(L"缺少 natives 文件: %ls", jar.c_str());
        return false;
    }
    EnsureFolder(dir);
    if (!Zip_ExtractTo(jar, dir, true)) {
        LauncherLog_Error(L"解压 natives 失败: %ls", jar.c_str());
        return false;
    }
    std::wstring metaInf = dir + L"\\META-INF";
    if (DirExists(metaInf)) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((metaInf + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                std::wstring p = metaInf + L"\\" + fd.cFileName;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) DeleteDirRecursive(p);
                else { SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(p.c_str()); }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        RemoveDirectoryW(metaInf.c_str());
    }
    return true;
}

std::wstring NativeClassifier(const mj::Value& lib) {
    const mj::Value* d = lib.find("downloads");
    const mj::Value* cls = d ? d->find("classifiers") : nullptr;
    if (!cls || cls->type != mj::Value::OBJECT) return std::wstring();

    // 1.6.2.6：按实际选中的 Java 位数选 natives，而不是按启动器自己是 64 位。
    bool is64 = !g_Java32;
    const char* keys64[] = { "natives-windows-64", "natives-windows-x86_64", "natives-windows" };
    const char* keys32[] = { "natives-windows-32", "natives-windows-x86", "natives-windows" };
    const char** keys = is64 ? keys64 : keys32;
    for (int i = 0; i < 3; ++i) {
        if (cls->find(keys[i])) return U82W(keys[i]);
    }
    const mj::Value* natives = lib.find("natives");
    if (natives && natives->type == mj::Value::OBJECT) {
        const mj::Value* win = natives->find("windows");
        if (win && win->type == mj::Value::STRING) {
            std::string name = win->str;
            size_t p = name.find("${arch}");
            if (p != std::string::npos) name.replace(p, 7, is64 ? "64" : "32");
            if (cls->find(name.c_str())) return U82W(name);
        }
    }
    return std::wstring();
}

// ---------------------------------------------------------------------------
// LatestLaunch.bat
// ---------------------------------------------------------------------------
std::string W2CodePage(const std::wstring& w, UINT cp) {
    if (w.empty()) return std::string();
    // 1.6.2.6：GBK 遇到 emoji 等不可表示字符时不能静默替换成 '?'，
    // 否则 WriteLatestLaunch 永远认为 GBK 成功，UTF-8 回退分支成死代码。
    DWORD flags = 0;
    BOOL usedDefault = FALSE;
    if (cp != CP_UTF8 && cp != 65001 && cp != 1200) flags = WC_NO_BEST_FIT_CHARS;
    int n = WideCharToMultiByte(cp, flags, w.c_str(), (int)w.size(), NULL, 0, NULL,
                                flags ? &usedDefault : NULL);
    if (n <= 0 || usedDefault) return std::string();
    std::string s((size_t)n, '\0');
    usedDefault = FALSE;
    int m = WideCharToMultiByte(cp, flags, w.c_str(), (int)w.size(), &s[0], n, NULL,
                                flags ? &usedDefault : NULL);
    if (m <= 0 || usedDefault) return std::string();
    s.resize((size_t)m);
    return s;
}

void WriteLatestLaunch(const std::wstring& javaExe, const std::wstring& args,
                       const std::wstring& gameDir, const std::wstring& versionId) {
    std::wstring bat = L"@echo off\r\n";
    bat += L"title SimpleCraft - " + versionId + L"\r\n";
    bat += L"echo 游戏正在启动，请稍候...\r\n";
    bat += L"cd /D \"" + gameDir + L"\"\r\n\r\n";
    bat += L"\"" + javaExe + L"\"" + args + L"\r\n\r\n";
    bat += L"echo 游戏已退出。\r\npause\r\n";

    std::string bytes = W2CodePage(bat, 936);
    std::string prefix = "chcp 936>nul\r\n";
    if (bytes.empty()) {
        bytes = W2CodePage(bat, CP_UTF8);
        prefix = "chcp 65001>nul\r\n";
    }
    FILE* fp = _wfopen(FILE_LATEST_LAUNCH, L"wb");
    if (fp) {
        fwrite(prefix.data(), 1, prefix.size(), fp);
        fwrite(bytes.data(), 1, bytes.size(), fp);
        fclose(fp);
    }
}
