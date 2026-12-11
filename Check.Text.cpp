// Check.Text.cpp
// SimpleCraft Launcher 1.6.0.0 - 编码 / 格式化 / URL 编码
#include "Launcher.Common.h"
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cwchar>
#include <cwctype>
#include <algorithm>
#include <vector>
// ---------------------------------------------------------------------------
// Encoding helpers
// ---------------------------------------------------------------------------
std::string W2U8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    if (n <= 0) return std::string();
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, NULL, NULL);
    return s;
}

std::wstring U82W(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

std::wstring ReadFileUtf8W(const std::wstring& path) {
    FILE* fp = _wfopen(path.c_str(), L"rb");
    if (!fp) return std::wstring();
    _fseeki64(fp, 0, SEEK_END);
    long long sz = _ftelli64(fp);
    _fseeki64(fp, 0, SEEK_SET);
    if (sz < 0) { fclose(fp); return std::wstring(); }
    std::string buf((size_t)sz, '\0');
    size_t got = sz > 0 ? fread(&buf[0], 1, (size_t)sz, fp) : 0;
    fclose(fp);
    buf.resize(got);
    if (buf.size() >= 3 && (unsigned char)buf[0] == 0xEF &&
        (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF)
        buf.erase(0, 3);
    return U82W(buf);
}

bool ReplaceVarsInPlace(std::wstring& s, const std::map<std::wstring, std::wstring>& vars) {
    bool any = false;
    for (std::map<std::wstring, std::wstring>::const_iterator it = vars.begin(); it != vars.end(); ++it) {
        const std::wstring token = L"${" + it->first + L"}";
        size_t pos = 0;
        while ((pos = s.find(token, pos)) != std::wstring::npos) {
            s.replace(pos, token.size(), it->second);
            pos += it->second.size();
            any = true;
        }
    }
    return any;
}

// ---------------------------------------------------------------------------
// Formatting
// ---------------------------------------------------------------------------
std::wstring Format(const WCHAR* fmt, ...) {
    std::wstring s(1024, L'\0');
    for (int attempt = 0; attempt < 8; ++attempt) {
        s[s.size() - 1] = L'\0';
        va_list ap;
        va_start(ap, fmt);
        int n = _vsnwprintf(&s[0], s.size() - 1, fmt, ap);
        va_end(ap);
        if (n >= 0 && (size_t)n < s.size() - 1) {
            s.resize((size_t)n);
            return s;
        }
        s.resize(s.size() * 2);
    }
    return s;
}

void FormatBuf(WCHAR* buf, size_t cch, const WCHAR* fmt, ...) {
    if (!buf || cch == 0) return;
    buf[0] = L'\0';
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(buf, cch - 1, fmt, ap);
    va_end(ap);
    buf[cch - 1] = L'\0';
}

std::wstring UrlEncode(const std::wstring& text) {
    static const char* hex = "0123456789ABCDEF";
    std::string in = W2U8(text);
    std::string out;
    out.reserve(in.size() * 3);
    for (size_t i = 0; i < in.size(); ++i) {
        unsigned char c = (unsigned char)in[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out += (char)c;
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0x0F];
        }
    }
    return U82W(out);
}
