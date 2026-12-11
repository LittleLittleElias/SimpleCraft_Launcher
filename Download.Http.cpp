// Download.Http.cpp
// SimpleCraft Launcher 1.6.0.0 - 错误状态 / SHA-1 / HTTP / 单文件下载
#include "Launcher.Common.h"
#include "Download.Internal.h"
#include <cstdio>
#include <algorithm>
// ---------------------------------------------------------------------------
// Locks
// ---------------------------------------------------------------------------
CRITICAL_SECTION g_dlCs;
INIT_ONCE        g_dlCsOnce = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK InitDlCsOnce(PINIT_ONCE, PVOID, PVOID*) {
    InitializeCriticalSection(&g_dlCs);
    return TRUE;
}
DlLock::DlLock() { InitOnceExecuteOnce(&g_dlCsOnce, InitDlCsOnce, NULL, NULL); EnterCriticalSection(&g_dlCs); }
DlLock::~DlLock() { LeaveCriticalSection(&g_dlCs); }

static CRITICAL_SECTION g_errCs;
static INIT_ONCE        g_errCsOnce = INIT_ONCE_STATIC_INIT;
static std::wstring     g_lastError;
static BOOL CALLBACK InitErrCsOnce(PINIT_ONCE, PVOID, PVOID*) {
    InitializeCriticalSection(&g_errCs);
    return TRUE;
}
struct ErrLock {
    ErrLock() { InitOnceExecuteOnce(&g_errCsOnce, InitErrCsOnce, NULL, NULL); EnterCriticalSection(&g_errCs); }
    ~ErrLock() { LeaveCriticalSection(&g_errCs); }
};
void SetLastErrorMsg(const std::wstring& msg) {
    { ErrLock lk; g_lastError = msg; }
    LauncherLog_ErrorM(L"ModNet", L"%ls", msg.c_str());
}
std::wstring Downloader_LastError() {
    ErrLock lk;
    return g_lastError;
}

// ---------------------------------------------------------------------------
// SHA-1
// ---------------------------------------------------------------------------

struct Sha1State {
    unsigned int h[5];
    unsigned long long total;
    unsigned char buf[64];
    size_t n;
};

inline unsigned int Shl32(unsigned int x, int c) { return (x << c) | (x >> (32 - c)); }

void Sha1Block(Sha1State& s, const unsigned char* p) {
    unsigned int w[80];
    for (int i = 0; i < 16; ++i) {
        w[i] = ((unsigned int)p[i * 4] << 24) | ((unsigned int)p[i * 4 + 1] << 16) |
               ((unsigned int)p[i * 4 + 2] << 8) | (unsigned int)p[i * 4 + 3];
    }
    for (int i = 16; i < 80; ++i) w[i] = Shl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

    unsigned int a = s.h[0], b = s.h[1], c = s.h[2], d = s.h[3], e = s.h[4];
    for (int i = 0; i < 80; ++i) {
        unsigned int f, k;
        if (i < 20)      { f = (b & c) | ((~b) & d);        k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDC; }
        else             { f = b ^ c ^ d;                    k = 0xCA62C1D6; }
        unsigned int tmp = Shl32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = Shl32(b, 30); b = a; a = tmp;
    }
    s.h[0] += a; s.h[1] += b; s.h[2] += c; s.h[3] += d; s.h[4] += e;
}

void Sha1Init(Sha1State& s) {
    s.h[0] = 0x67452301; s.h[1] = 0xEFCDAB89; s.h[2] = 0x98BADCFE;
    s.h[3] = 0x10325476; s.h[4] = 0xC3D2E1F0;
    s.total = 0; s.n = 0;
}

void Sha1Update(Sha1State& s, const void* data, size_t len) {
    const unsigned char* p = (const unsigned char*)data;
    s.total += (unsigned long long)len;
    while (len > 0) {
        size_t take = 64 - s.n;
        if (take > len) take = len;
        memcpy(s.buf + s.n, p, take);
        s.n += take; p += take; len -= take;
        if (s.n == 64) { Sha1Block(s, s.buf); s.n = 0; }
    }
}

void Sha1Final(Sha1State& s, unsigned char out[20]) {
    unsigned long long bits = s.total * 8;
    unsigned char pad[72];
    size_t padLen = 0;
    pad[padLen++] = 0x80;
    while ((s.n + padLen) % 64 != 56) pad[padLen++] = 0;
    for (int i = 7; i >= 0; --i) pad[padLen++] = (unsigned char)((bits >> (i * 8)) & 0xFF);
    Sha1Update(s, pad, padLen);
    for (int i = 0; i < 5; ++i) {
        out[i * 4]     = (unsigned char)(s.h[i] >> 24);
        out[i * 4 + 1] = (unsigned char)(s.h[i] >> 16);
        out[i * 4 + 2] = (unsigned char)(s.h[i] >> 8);
        out[i * 4 + 3] = (unsigned char)(s.h[i]);
    }
}

std::wstring HexOf(const unsigned char* data, size_t n) {
    static const char* hex = "0123456789abcdef";
    std::string s;
    s.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        s += hex[data[i] >> 4];
        s += hex[data[i] & 0x0F];
    }
    return U82W(s);
}

std::wstring Sha1OfBytes(const void* data, size_t len) {
    Sha1State st;
    Sha1Init(st);
    Sha1Update(st, data, len);
    unsigned char out[20];
    Sha1Final(st, out);
    return HexOf(out, 20);
}

bool Sha1OfFile(const std::wstring& path, std::wstring& out) {
    FILE* fp = _wfopen(path.c_str(), L"rb");
    if (!fp) return false;
    Sha1State st;
    Sha1Init(st);
    std::vector<unsigned char> buf(65536);
    for (;;) {
        size_t rd = fread(buf.data(), 1, buf.size(), fp);
        if (rd > 0) Sha1Update(st, buf.data(), rd);
        if (rd < buf.size()) break;
    }
    bool bad = ferror(fp) != 0;
    fclose(fp);
    if (bad) return false;
    unsigned char outBytes[20];
    Sha1Final(st, outBytes);
    out = HexOf(outBytes, 20);
    return true;
}

bool SameHash(const std::wstring& a, const std::wstring& b) {
    return StrLower(a) == StrLower(b);
}


// ---------------------------------------------------------------------------
// HTTP
// ---------------------------------------------------------------------------

static thread_local HINTERNET t_session = NULL;
static thread_local std::wstring t_autoProxyHost;    // PAC 结果按主机缓存
static thread_local std::wstring t_autoProxyServer;
static thread_local std::wstring t_autoProxyBypass;

// 1.5.7.3：把 IE/WinINET 的代理配置同步到 WinHTTP。
// 浏览器能打开 Modrinth、启动器却连不上，最常见的原因就是代理只配在 IE 里
// （绝大多数 VPN/加速器客户端只改 WinINET，不改 WinHTTP）。
static void ApplyIEProxy(HINTERNET session) {
    if (!session) return;
    WINHTTP_CURRENT_USER_IE_PROXY_CONFIG cfg;
    ZeroMemory(&cfg, sizeof(cfg));
    if (!WinHttpGetIEProxyConfigForCurrentUser(&cfg)) return;

    if (cfg.lpszProxy && cfg.lpszProxy[0]) {
        WINHTTP_PROXY_INFO pi;
        ZeroMemory(&pi, sizeof(pi));
        pi.dwAccessType = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
        pi.lpszProxy = cfg.lpszProxy;
        pi.lpszProxyBypass = cfg.lpszProxyBypass;
        WinHttpSetOption(session, WINHTTP_OPTION_PROXY, &pi, sizeof(pi));
        LauncherLog_InfoM(L"ModNet", L"已同步系统代理: %ls", cfg.lpszProxy);
    } else if (cfg.lpszAutoConfigUrl && cfg.lpszAutoConfigUrl[0]) {
        // PAC 要按具体 URL 解析，留到 OpenRequest 里处理（WinHTTP 没有会话级自动代理选项）
        LauncherLog_InfoM(L"ModNet", L"检测到 PAC 代理脚本: %ls", cfg.lpszAutoConfigUrl);
    } else {
        // IE 里是直连：显式清掉可能残留的 WinHTTP 代理，保持和浏览器一致
        WINHTTP_PROXY_INFO pi;
        ZeroMemory(&pi, sizeof(pi));
        pi.dwAccessType = WINHTTP_ACCESS_TYPE_NO_PROXY;
        WinHttpSetOption(session, WINHTTP_OPTION_PROXY, &pi, sizeof(pi));
        LauncherLog_InfoM(L"ModNet", L"未配置 IE 代理，使用直连");
    }

    if (cfg.lpszProxy) GlobalFree(cfg.lpszProxy);
    if (cfg.lpszProxyBypass) GlobalFree(cfg.lpszProxyBypass);
    if (cfg.lpszAutoConfigUrl) GlobalFree(cfg.lpszAutoConfigUrl);
}

HINTERNET TlsSession() {
    if (!t_session) {
        t_session = WinHttpOpen(L"SimpleCraftLauncher/" LAUNCHER_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (t_session) {
            // 1.6.4.0：接收超时从 30 秒降到 5 秒。下载中点击返回时，
            // 工作线程最多卡在一次 ReadData 上 5 秒，而不是 30 秒。
            WinHttpSetTimeouts(t_session, 10000, 10000, 10000, 5000);
            // 1.5.7.3：Win7/8 的 WinHTTP 默认可能只协商 TLS 1.0，
            // 访问 api.modrinth.com（Cloudflare，要求 TLS 1.2+）会直接握手失败。
            DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1 |
                              WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1 |
                              WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
            WinHttpSetOption(t_session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
            ApplyIEProxy(t_session);
        }
    }
    return t_session;
}

// 按请求 URL 解析 PAC/WPAD 并设到该请求上（WinHTTP 没有会话级自动代理选项，
// 官方做法就是 WinHttpGetProxyForUrl + 对请求句柄 WinHttpSetOption）
static void ApplyAutoProxyForRequest(HINTERNET req, const std::wstring& url, const std::wstring& host) {
    if (!req) return;
    if (host == t_autoProxyHost) {
        if (!t_autoProxyServer.empty()) {
            WINHTTP_PROXY_INFO pi;
            ZeroMemory(&pi, sizeof(pi));
            pi.dwAccessType = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
            pi.lpszProxy = const_cast<LPWSTR>(t_autoProxyServer.c_str());
            pi.lpszProxyBypass = t_autoProxyBypass.empty() ? NULL : const_cast<LPWSTR>(t_autoProxyBypass.c_str());
            // 请求级代理要 Win8.1+；老系统上退回到会话级（只影响本线程）
            if (!WinHttpSetOption(req, WINHTTP_OPTION_PROXY, &pi, sizeof(pi)))
                WinHttpSetOption(TlsSession(), WINHTTP_OPTION_PROXY, &pi, sizeof(pi));
        }
        return;
    }

    WINHTTP_CURRENT_USER_IE_PROXY_CONFIG cfg;
    ZeroMemory(&cfg, sizeof(cfg));
    if (!WinHttpGetIEProxyConfigForCurrentUser(&cfg)) return;

    // 只处理显式 PAC 脚本；仅勾选“自动检测设置”时不做 WPAD 探测，
    // 否则在普通家庭网络里每个主机都要等一次 DNS 超时，反而更慢
    bool needAuto = (cfg.lpszAutoConfigUrl && cfg.lpszAutoConfigUrl[0]) != 0;
    if (!needAuto || (cfg.lpszProxy && cfg.lpszProxy[0])) {
        if (cfg.lpszProxy) GlobalFree(cfg.lpszProxy);
        if (cfg.lpszProxyBypass) GlobalFree(cfg.lpszProxyBypass);
        if (cfg.lpszAutoConfigUrl) GlobalFree(cfg.lpszAutoConfigUrl);
        t_autoProxyHost = host;
        t_autoProxyServer.clear();
        t_autoProxyBypass.clear();
        return;
    }

    WINHTTP_AUTOPROXY_OPTIONS ac;
    ZeroMemory(&ac, sizeof(ac));
    ac.dwFlags = WINHTTP_AUTOPROXY_CONFIG_URL;
    ac.lpszAutoConfigUrl = cfg.lpszAutoConfigUrl;
    ac.fAutoLogonIfChallenged = TRUE;

    WINHTTP_PROXY_INFO pi;
    ZeroMemory(&pi, sizeof(pi));
    if (WinHttpGetProxyForUrl(TlsSession(), url.c_str(), &ac, &pi)) {
        t_autoProxyHost = host;
        t_autoProxyServer = (pi.lpszProxy ? pi.lpszProxy : L"");
        t_autoProxyBypass = (pi.lpszProxyBypass ? pi.lpszProxyBypass : L"");
        if (!t_autoProxyServer.empty()) {
            if (!WinHttpSetOption(req, WINHTTP_OPTION_PROXY, &pi, sizeof(pi)))
                WinHttpSetOption(TlsSession(), WINHTTP_OPTION_PROXY, &pi, sizeof(pi));
            LauncherLog_InfoM(L"ModNet", L"PAC 解析到代理: %ls（%ls）", t_autoProxyServer.c_str(), host.c_str());
        }
        if (pi.lpszProxy) GlobalFree(pi.lpszProxy);
        if (pi.lpszProxyBypass) GlobalFree(pi.lpszProxyBypass);
    } else {
        LauncherLog_WarnM(L"ModNet", L"PAC/WPAD 解析失败（错误 %u），按直连处理", GetLastError());
        t_autoProxyHost = host;
        t_autoProxyServer.clear();
        t_autoProxyBypass.clear();
    }

    if (cfg.lpszProxy) GlobalFree(cfg.lpszProxy);
    if (cfg.lpszProxyBypass) GlobalFree(cfg.lpszProxyBypass);
    if (cfg.lpszAutoConfigUrl) GlobalFree(cfg.lpszAutoConfigUrl);
}


static thread_local HINTERNET     t_conn = NULL;
static thread_local std::wstring  t_connKey;

void DropCachedConnection() {
    if (t_conn) {
        WinHttpCloseHandle(t_conn);
        t_conn = NULL;
    }
    t_connKey.clear();
}

bool OpenRequest(const std::wstring& rawUrl, HttpHandle& h, std::wstring& err) {
    std::wstring url = UrlToSource(rawUrl);
    std::vector<WCHAR> mut(url.begin(), url.end());
    mut.push_back(L'\0');

    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof(uc);
    uc.dwSchemeLength = uc.dwHostNameLength = uc.dwUrlPathLength = uc.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(&mut[0], (DWORD)url.size(), 0, &uc)) {
        err = L"URL 解析失败: " + url;
        return false;
    }
    std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
    std::wstring path(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (uc.dwExtraInfoLength) path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);

    HINTERNET s = TlsSession();
    if (!s) { err = L"WinHTTP 初始化失败"; return false; }

    std::wstring key = host + L":" + Format(L"%u", (unsigned)uc.nPort);
    if (t_conn && t_connKey == key) {
        h.conn = t_conn;
    } else {
        DropCachedConnection();
        t_conn = WinHttpConnect(s, host.c_str(), uc.nPort, 0);
        if (!t_conn) { err = L"无法连接: " + host; return false; }
        t_connKey = key;
        h.conn = t_conn;
    }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    h.req = WinHttpOpenRequest(h.conn, L"GET", path.c_str(), NULL, WINHTTP_NO_REFERER,
                               WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!h.req) { err = L"创建 HTTP 请求失败"; DropCachedConnection(); return false; }

    // 1.5.7.3：Modrinth 会拒绝没有可识别 User-Agent 的请求（403 / 限流），
    // 而 WinHTTP 默认不带 UA，浏览器能打开、启动器报错多半就是这里。
    std::wstring defaultHeaders =
        L"User-Agent: " LAUNCHER_NAME L"/" LAUNCHER_VERSION L" (Windows NT; SimpleCraft)\r\n"
        L"Accept: */*\r\n"
        L"Accept-Language: zh-CN,zh;q=0.9,en;q=0.8\r\n";
    WinHttpAddRequestHeaders(h.req, defaultHeaders.c_str(), (DWORD)-1,
                             WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    ApplyAutoProxyForRequest(h.req, url, host);
    return true;
}

bool SendRequest(HttpHandle& h, const std::wstring& extraHeaders, DWORD& status, std::wstring& err) {
    LPCWSTR headers = extraHeaders.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : extraHeaders.c_str();
    DWORD headerLen = extraHeaders.empty() ? 0 : (DWORD)-1L;
    if (!WinHttpSendRequest(h.req, headers, headerLen, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        err = Format(L"发送请求失败 (错误 %u)", GetLastError());
        if (h.req) { WinHttpCloseHandle(h.req); h.req = NULL; }
        DropCachedConnection();
        return false;
    }
    if (!WinHttpReceiveResponse(h.req, NULL)) {
        err = Format(L"接收响应失败 (错误 %u)", GetLastError());
        if (h.req) { WinHttpCloseHandle(h.req); h.req = NULL; }
        DropCachedConnection();
        return false;
    }
    status = 0;
    DWORD sz = sizeof(status);
    if (!WinHttpQueryHeaders(h.req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX)) {
        err = L"读取 HTTP 状态码失败";
        return false;
    }
    return true;
}

bool QueryContentLength(HINTERNET req, long long& len) {
    DWORD v = 0, sz = sizeof(v);
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &v, &sz, WINHTTP_NO_HEADER_INDEX)) {
        len = -1;
        return false;
    }
    len = (long long)v;
    return true;
}

bool ReadTextResponse(HINTERNET req, std::string& out, std::wstring& err) {
    out.clear();
    char buf[16384];
    const size_t kMax = 128u * 1024u * 1024u;
    for (;;) {
        DWORD rd = 0;
        if (!WinHttpReadData(req, buf, sizeof(buf), &rd)) {
            err = Format(L"读取数据失败 (错误 %u)", GetLastError());
            return false;
        }
        if (rd == 0) break;
        if (out.size() + rd > kMax) { err = L"响应内容过大"; return false; }
        out.append(buf, rd);
    }
    return true;
}

bool GetTextOnce(const std::wstring& url, std::string& body, std::wstring& err) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        HttpHandle h;
        if (!OpenRequest(url, h, err)) return false;
        DWORD status = 0;
        if (!SendRequest(h, L"", status, err)) continue;
        if (status != 200) {
            // 1.5.7.3：把服务端返回的错误体写进日志，403/429 时能直接看到原因
            std::string detail;
            std::wstring readErr;
            ReadTextResponse(h.req, detail, readErr);
            if (!detail.empty()) {
                if (detail.size() > 300) detail.resize(300);
                LauncherLog_WarnM(L"ModNet", L"HTTP %u %ls → %hs", status, url.c_str(), detail.c_str());
            }
            err = Format(L"HTTP %u: %ls", status, url.c_str());
            if ((status == 429 || status == 503) && attempt == 0) { Sleep(1500); continue; }
            return false;
        }
        return ReadTextResponse(h.req, body, err);
    }
    return false;
}

std::wstring QuoteArg(const std::wstring& s) {
    if (s.empty()) return L"\"\"";
    bool need = s.find_first_of(L" \t\"") != std::wstring::npos;
    if (!need) return s;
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

bool DownloadOnce(const std::wstring& url, const std::wstring& file,
                  int pctStart, int pctEnd,
                  const std::wstring& sha1, long long expectedSize,
                  std::wstring& err) {
    std::wstring part = file + L".part";
    long long offset = FileSizeOf(part);
    if (offset < 0) offset = 0;

    HttpHandle h;
    if (!OpenRequest(url, h, err)) return false;

    std::wstring range;
    if (offset > 0) range = L"Range: bytes=" + std::to_wstring(offset) + L"-\r\n";
    DWORD status = 0;
    if (!SendRequest(h, range, status, err)) return false;

    bool append = false;
    if (status == 206) {
        append = true;
    } else if (status == 200) {
        offset = 0;
        append = false;
    } else if (status == 416) {
        // .part 比服务器上的文件还大（上次下载被截断/换了镜像），删掉重下，避免死循环
        DeleteFileW(part.c_str());
        err = L"续传位置无效（HTTP 416），已删除残留的 .part 文件，将重新下载";
        return false;
    } else {
        err = Format(L"HTTP %u: %ls", status, url.c_str());
        return false;
    }

    long long contentLen = -1;
    QueryContentLength(h.req, contentLen);
    long long total = -1;
    if (contentLen >= 0) total = offset + contentLen;

    FILE* fp = _wfopen(part.c_str(), append ? L"ab" : L"wb");
    if (!fp) { err = L"无法写入文件: " + part; return false; }

    std::vector<char> buf(65536);
    long long written = 0;
    bool ok = true;
    for (;;) {
        if (Progress_IsCancelled()) { err = L"已取消"; ok = false; break; }
        DWORD rd = 0;
        if (!WinHttpReadData(h.req, buf.data(), (DWORD)buf.size(), &rd)) {
            err = Format(L"下载中断 (错误 %u)", GetLastError());
            ok = false;
            break;
        }
        if (rd == 0) break;
        size_t w = fwrite(buf.data(), 1, rd, fp);
        if (w != rd) { err = L"写入磁盘失败"; ok = false; break; }
        written += rd;
        if (total > 0 && pctEnd > pctStart) {
            int pct = pctStart + (int)((long long)(pctEnd - pctStart) * (offset + written) / total);
            Progress_SetPercent(pct);
        }
    }
    fclose(fp);
    if (!ok) return false;

    if (contentLen >= 0 && written != contentLen) {
        err = L"下载不完整 (" + std::to_wstring(written) + L"/" + std::to_wstring(contentLen) +
              L" 字节，可重试续传)";
        return false;
    }
    long long finalSize = offset + written;
    if (expectedSize >= 0 && finalSize != expectedSize) {
        err = L"文件大小不符 (" + std::to_wstring(finalSize) + L"/" +
              std::to_wstring(expectedSize) + L")";
        return false;
    }
    if (!sha1.empty()) {
        std::wstring actual;
        if (!Sha1OfFile(part, actual)) { err = L"计算 SHA-1 失败"; return false; }
        if (!SameHash(actual, sha1)) {
            err = L"SHA-1 校验失败";
            DeleteFileW(part.c_str());
            return false;
        }
    }
    if (!MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        err = L"重命名下载文件失败";
        DeleteFileW(part.c_str());
        return false;
    }
    if (pctEnd > pctStart) Progress_SetPercent(pctEnd);
    return true;
}


// 1.6.2.6：Forge/NeoForge/OptiFine/JDK 的安装包常常没有 SHA1 和大小，
// 旧逻辑“文件存在”就直接复用，结果是错误页/半截包被反复拿来解压。
// 这些文件本质都是 ZIP（jar/zip/mrpack），至少检查 ZIP 魔数。
static bool IsArchiveName(const std::wstring& path) {
    std::wstring name = StrLower(FileNameOf(path));
    return name.size() > 4 &&
           (name.compare(name.size() - 4, 4, L".jar") == 0 ||
            name.compare(name.size() - 4, 4, L".zip") == 0 ||
            (name.size() > 7 && name.compare(name.size() - 7, 7, L".mrpack") == 0));
}

static bool LooksLikeZipArchive(const std::wstring& path) {
    FILE* fp = _wfopen(path.c_str(), L"rb");
    if (!fp) return false;
    unsigned char hdr[4] = { 0 };
    size_t got = fread(hdr, 1, 4, fp);
    fclose(fp);
    if (got < 4) return false;
    return hdr[0] == 'P' && hdr[1] == 'K' &&
           ((hdr[2] == 3 && hdr[3] == 4) || (hdr[2] == 5 && hdr[3] == 6));
}

bool DownloadWithRetry(const std::wstring& url, const std::wstring& file,
                       int pctStart, int pctEnd,
                       const std::wstring& sha1, long long expectedSize) {
    if (FileExists(file) && IsArchiveName(file) && !LooksLikeZipArchive(file)) {
        LauncherLog_Warn(L"缓存安装包不是有效 ZIP，删除重下: %ls", file.c_str());
        SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(file.c_str());
    }
    if (Downloader_VerifyFile(file, sha1, expectedSize)) {
        if (pctEnd > pctStart) Progress_SetPercent(pctEnd);
        return true;
    }
    if (FileExists(file)) {
        SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(file.c_str());
    }
    EnsureFolder(AbsPath(std::wstring(FOLDER_MINECRAFT)));

    size_t pos = file.find_last_of(L"\\/");
    if (pos != std::wstring::npos) EnsureFolder(file.substr(0, pos));

    // 1.6.2.6：没有 sha1/size 的安装包（Forge/OptiFine 等）下载成功后也要确认是 ZIP，
    // 否则 404/502 的 HTML 错误页会被当成 jar 缓存下来，解压时才报错。
    auto acceptArchive = [&]() -> bool {
        if (!IsArchiveName(file)) return true;
        if (LooksLikeZipArchive(file)) return true;
        LauncherLog_Warn(L"下载内容不是有效 ZIP，删除: %ls", file.c_str());
        SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(file.c_str());
        return false;
    };

    std::wstring err;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (DownloadOnce(url, file, pctStart, pctEnd, sha1, expectedSize, err)) {
            if (acceptArchive()) return true;
        }
        if (Progress_IsCancelled()) break;
        // 保留 .part：下一次尝试用 Range 续传，删掉就白下了
    }

    if (!Progress_IsCancelled() && g_Settings.downloadSource == DSM_AUTO) {
        // 优先换镜像；若当前已经是镜像地址（资源对象镜像优先），则回落到官方源
        std::wstring mirror = UrlToMirror(url);
        if (mirror == url) mirror = UrlToFallback(url);
        if (!mirror.empty() && mirror != url) {
            if (DownloadOnce(mirror, file, pctStart, pctEnd, sha1, expectedSize, err)) {
                if (acceptArchive()) return true;
            }
        }
    }
    if (Progress_IsCancelled()) {
        // 用户取消：不保留 .part / .part.N / .meta，只留下已经完整的文件。
        Downloader_CleanupPartial(file);
        LauncherLog_InfoM(L"ModDownload", L"下载已取消并清理未完成文件：%ls", FileNameOf(file).c_str());
        return false;
    }
    SetLastErrorMsg(Format(L"下载失败: %ls\n%ls", url.c_str(), err.c_str()));
    return false;
}


// ---------------------------------------------------------------------------
// Public HTTP API
// ---------------------------------------------------------------------------
bool Downloader_HttpGet(const std::wstring& url, std::string& out) {
    std::wstring err;
    if (GetTextOnce(url, out, err)) return true;
    if (g_Settings.downloadSource == DSM_AUTO) {
        std::wstring mirror = UrlToMirror(url);
        if (mirror != url) {
            out.clear();
            if (GetTextOnce(mirror, out, err)) return true;
        }
    }
    // 列表/元数据请求失败只写日志，不覆盖当前下载任务的错误信息；
    // 否则后台的 NeoForge 版本请求 404 会把真正失败的 Forge 安装包错误顶掉。
    LauncherLog_WarnM(L"ModNet", L"请求失败: %ls\n%ls", url.c_str(), err.c_str());
    out.clear();
    return false;
}

bool Downloader_VerifyFile(const std::wstring& path, const std::wstring& sha1, long long size) {
    if (!FileExists(path)) return false;
    long long actual = FileSizeOf(path);
    if (actual < 0) return false;
    if (size >= 0 && actual != size) return false;
    if (sha1.empty()) return true;
    std::wstring hash;
    if (!Sha1OfFile(path, hash)) return false;
    return SameHash(hash, sha1);
}

bool Downloader_HttpGetToFileWithProgress(const std::wstring& url, const std::wstring& file,
                                          int pctStart, int pctEnd,
                                          const std::wstring& sha1, long long size) {
    return DownloadWithRetry(url, file, pctStart, pctEnd, sha1, size);
}

void Downloader_CleanupThread() {
    DropCachedConnection();
    if (t_session) {
        WinHttpCloseHandle(t_session);
        t_session = NULL;
    }
}
