// UI.Common.cpp
// SimpleCraft Launcher 1.6.0.0 - UI 模块
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "UI.Internal.h"
#include <cstdio>
#include <algorithm>

float g_scale = 0.0f;
bool  g_scaleInited = false;

void EnsureScale() {
    if (g_scaleInited) return;
    HDC hdc = GetDC(NULL);
    int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
    if (hdc) ReleaseDC(NULL, hdc);
    g_scale = (float)dpi / 96.0f;
    if (g_scale < 1.0f) g_scale = 1.0f;
    if (g_scale > 3.0f) g_scale = 3.0f;
    g_scaleInited = true;
}
int S(int v) { return (int)lround((double)v * (double)g_scale); }
RECT Px4(int l, int t, int r, int b) {
    RECT x; x.left = S(l); x.top = S(t); x.right = S(r); x.bottom = S(b); return x;
}
RECT Px(const RECT& r) { return Px4(r.left, r.top, r.right, r.bottom); }
POINT ToLogical(POINT p) {
    p.x = (LONG)lround((double)p.x / (double)g_scale);
    p.y = (LONG)lround((double)p.y / (double)g_scale);
    return p;
}
bool PtIn(const RECT& r, POINT p) {
    return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom;
}

HFONT CreateUIFont(int logicalHeight, BOOL bold) {
    LOGFONTW lf;
    NONCLIENTMETRICSW ncm = { sizeof(ncm) };
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) lf = ncm.lfMessageFont;
    else {
        ZeroMemory(&lf, sizeof(lf)); lf.lfCharSet = DEFAULT_CHARSET;
        lstrcpynW(lf.lfFaceName, L"Microsoft YaHei UI", LF_FACESIZE);
    }
    lf.lfHeight = S(logicalHeight); lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    return CreateFontIndirectW(&lf);
}
void FillRectColor(HDC hdc, const RECT& r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c); FillRect(hdc, &r, b); DeleteObject(b);
}
void DrawRoundRectColor(HDC hdc, const RECT& r, COLORREF fill, COLORREF border, int radius) {
    HBRUSH hb = CreateSolidBrush(fill); HPEN hp = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(hdc, hb); HGDIOBJ op = SelectObject(hdc, hp);
    RoundRect(hdc, r.left, r.top, r.right, r.bottom, S(radius), S(radius));
    SelectObject(hdc, ob); SelectObject(hdc, op); DeleteObject(hb); DeleteObject(hp);
}
void DrawTextLine(HDC hdc, const std::wstring& s, const RECT& r, COLORREF color, HFONT font, UINT flags) {
    HGDIOBJ old = SelectObject(hdc, font); SetTextColor(hdc, color);
    RECT rc = r; DrawTextW(hdc, s.c_str(), -1, &rc, flags); SelectObject(hdc, old);
}

// ===========================================================================
// 1.5.8.0：主页资讯（官方启动器同源的 launchercontent 新闻接口）
// ===========================================================================
void UI_SetStatus(const WCHAR* fmt, ...) {
    WCHAR buf[TOAST_MAX_LEN] = { 0 };
    va_list ap; va_start(ap, fmt);
    _vsnwprintf(buf, TOAST_MAX_LEN - 1, fmt, ap);
    va_end(ap); buf[TOAST_MAX_LEN - 1] = L'\0';
    EnterCriticalSection(&g_App.cs); lstrcpynW(g_App.szToast, buf, TOAST_MAX_LEN); LeaveCriticalSection(&g_App.cs);
    if (g_App.hMain && IsWindow(g_App.hMain)) PostMessageW(g_App.hMain, WM_APP_STATUS, 0, 0);
}

std::wstring UI_GetStatus() {
    WCHAR buf[TOAST_MAX_LEN] = { 0 };
    EnterCriticalSection(&g_App.cs); lstrcpynW(buf, g_App.szToast, TOAST_MAX_LEN); LeaveCriticalSection(&g_App.cs);
    return std::wstring(buf);
}

// ===========================================================================
// MainUI 结构体（1.5.7：新增 hVersionSearch 与 versionFilter）
void Place(HWND h, int x, int y, int w, int hgt) {
    if (!h) return;
    SetWindowPos(h, NULL, S(x), S(y), S(w), S(hgt), SWP_NOZORDER | SWP_NOACTIVATE);
}
