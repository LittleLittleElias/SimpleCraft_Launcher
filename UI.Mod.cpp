// UI.Mod.cpp
// SimpleCraft Launcher 1.6.0.0 - UI 模块
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "UI.Internal.h"
#include <cstdio>
#include <algorithm>

void PaintModDetailPage(HDC hdc, int W, int H) {
    int top = NAVBAR_HEIGHT;
    FillRectColor(hdc, Px4(0, top, W, top + 70), RGB(245, 248, 252));
    COLORREF backBg = g_UI.hovModBack ? RGB(220, 232, 246) : RGB(235, 242, 250);
    DrawRoundRectColor(hdc, Px(g_UI.rcModBack), backBg, RGB(200, 215, 230), 6);
    DrawTextLine(hdc, L"← 返回", Px(g_UI.rcModBack), RGB(50, 100, 170), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    COLORREF openBg = g_UI.hovModOpenBrowser ? RGB(220, 232, 246) : RGB(235, 242, 250);
    DrawRoundRectColor(hdc, Px(g_UI.rcModOpenBrowser), openBg, RGB(200, 215, 230), 6);
    DrawTextLine(hdc, L"在浏览器打开", Px(g_UI.rcModOpenBrowser), RGB(50, 100, 170), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    std::wstring title = g_UI.modDetailLoading ? L"正在加载..." : g_UI.modDetail.title;
    if (title.empty() && !g_UI.modDetailLoading) title = L"无标题";
    DrawTextLine(hdc, title, Px4(40, top + 80, W - 40, top + 110), RGB(40, 40, 40), g_UI.hFontTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    std::wstring body = g_UI.modDetail.body;
    if (body.empty()) body = g_UI.modDetail.description;
    if (body.empty() && g_UI.modDetailLoading) body = L"正在获取详细描述...";

    // 1.6.2.1：正文区域尺寸不变，内容超出时右侧加滚动条（滚轮 / 拖动 / 点击轨道）
    const int bodyTop = top + 118, bodyH = 142;
    g_UI.rcModBody = { 40, bodyTop, W - 40, bodyTop + bodyH };
    int textW = W - 40 - 40 - 6;          // 右侧留 6px 给滚动条，不改变可视区域外框
    HGDIOBJ oldFont = SelectObject(hdc, g_UI.hFontUI);
    RECT calc = { 0, 0, S(textW), 0 };
    DrawTextW(hdc, body.c_str(), (int)body.size(), &calc, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(hdc, oldFont);
    int contentH = (int)ceil((double)calc.bottom / (double)g_scale);
    if (contentH < bodyH) contentH = bodyH;
    g_UI.modDetailBodyH = contentH;

    int maxScroll = contentH - bodyH;
    if (g_UI.modDetailScroll > maxScroll) g_UI.modDetailScroll = maxScroll;
    if (g_UI.modDetailScroll < 0) g_UI.modDetailScroll = 0;

    int savedDc = SaveDC(hdc);
    RECT clip = Px4(40, bodyTop, W - 40, bodyTop + bodyH);
    IntersectClipRect(hdc, clip.left, clip.top, clip.right, clip.bottom);
    DrawTextLine(hdc, body,
                 Px4(40, bodyTop - g_UI.modDetailScroll, 40 + textW, bodyTop - g_UI.modDetailScroll + contentH + 8),
                 RGB(70, 70, 70), g_UI.hFontUI, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
    RestoreDC(hdc, savedDc);

    g_UI.rcModScrollTrack = { 0, 0, 0, 0 }; g_UI.rcModScrollThumb = { 0, 0, 0, 0 };
    if (maxScroll > 0) {
        RECT track = { W - 40 - 10, bodyTop + 2, W - 40 - 2, bodyTop + bodyH - 2 };
        FillRectColor(hdc, Px(track), RGB(240, 242, 245));
        int thumbH = bodyH * bodyH / contentH;
        if (thumbH < 28) thumbH = 28;
        if (thumbH > bodyH - 4) thumbH = bodyH - 4;
        int travel = bodyH - 4 - thumbH;
        int thumbY = bodyTop + 2 + (maxScroll ? travel * g_UI.modDetailScroll / maxScroll : 0);
        RECT thumb = { W - 40 - 10, thumbY, W - 40 - 2, thumbY + thumbH };
        DrawRoundRectColor(hdc, Px(thumb), g_UI.draggingModScroll ? RGB(150, 170, 195) : RGB(186, 195, 207),
                           g_UI.draggingModScroll ? RGB(140, 160, 185) : RGB(176, 185, 197), 4);
        g_UI.rcModScrollTrack = track;
        g_UI.rcModScrollThumb = thumb;
    }

    const WCHAR* loaderNames[4] = { L"Forge", L"Fabric", L"NeoForge", L"OptiFine" };
    bool has[4] = { g_UI.modDetail.hasForge, g_UI.modDetail.hasFabric, g_UI.modDetail.hasNeoForge, g_UI.modDetail.hasOptiFine };
    const ModrinthVersionInfo* vers[4] = { &g_UI.modDetail.forgeLatest, &g_UI.modDetail.fabricLatest, &g_UI.modDetail.neoforgeLatest, &g_UI.modDetail.optiFineLatest };

    for (int i = 0; i < ((g_UI.modDetailKind == MK_RESOURCEPACK) ? 1 : 4); ++i) {
        RECT r = Px(g_UI.rcModLoaderBtn[i]); bool hover = g_UI.hovModLoaderBtn[i];
        bool rowSupported = has[i] || (g_UI.modDetailKind == MK_RESOURCEPACK && i == 0);
        if (rowSupported) {
            DrawRoundRectColor(hdc, r, RGB(255, 255, 255), RGB(220, 220, 220), 8);
            std::wstring loaderName = loaderNames[i];
            if ((i == 0 && g_UI.modDetail.genericMode) || g_UI.modDetailKind == MK_RESOURCEPACK) loaderName = L"通用版本";
            DrawTextLine(hdc, loaderName, Px4(g_UI.rcModLoaderBtn[i].left + 20, g_UI.rcModLoaderBtn[i].top, g_UI.rcModLoaderBtn[i].left + 200, g_UI.rcModLoaderBtn[i].bottom), RGB(40, 40, 40), g_UI.hFontBtn, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            std::wstring verText = vers[i]->versionNumber;
            if (!vers[i]->gameVersions.empty()) verText += L"  " + vers[i]->gameVersions;
            DrawTextLine(hdc, verText, Px4(g_UI.rcModLoaderBtn[i].left + 200, g_UI.rcModLoaderBtn[i].top, g_UI.rcModLoaderBtn[i].right - 130, g_UI.rcModLoaderBtn[i].bottom), RGB(80, 80, 80), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            RECT rcDl = { r.right - S(116), r.top + S(13), r.right - S(20), r.bottom - S(13) };
            COLORREF btnBg = hover ? RGB(50, 120, 200) : RGB(70, 140, 220);
            DrawRoundRectColor(hdc, rcDl, btnBg, btnBg, 8);
            DrawTextLine(hdc, L"下载", rcDl, RGB(255, 255, 255), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            DrawRoundRectColor(hdc, r, RGB(250, 250, 250), RGB(220, 220, 220), 8);
            DrawTextLine(hdc, loaderNames[i], Px4(g_UI.rcModLoaderBtn[i].left + 20, g_UI.rcModLoaderBtn[i].top, g_UI.rcModLoaderBtn[i].left + 200, g_UI.rcModLoaderBtn[i].bottom), RGB(40, 40, 40), g_UI.hFontBtn, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(hdc, L"该内容不支持此加载器", Px4(g_UI.rcModLoaderBtn[i].left + 200, g_UI.rcModLoaderBtn[i].top, g_UI.rcModLoaderBtn[i].right - 20, g_UI.rcModLoaderBtn[i].bottom), RGB(180, 180, 180), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    }
}

// 1.6.4.0：按“[名称] slug-游戏版本-内容版本.ext”命名下载文件。
std::wstring BuildDownloadDisplayName(const ModrinthProjectDetail& detail,
                                      const ModrinthVersionInfo& ver, int kind) {
    if (kind == MK_MODPACK) return L"";   // 整合包保留原始 .mrpack 名称，安装器会读取
    std::wstring title = detail.title.empty() ? detail.slug : detail.title;
    std::wstring slug = detail.slug.empty() ? detail.id : detail.slug;
    if (title.empty() || slug.empty()) return L"";

    std::wstring ext;
    size_t dot = ver.filename.find_last_of(L'.');
    if (dot != std::wstring::npos) ext = ver.filename.substr(dot);
    if (ext.empty()) {
        if (kind == MK_RESOURCEPACK || kind == MK_SHADER || kind == MK_DATAPACK) ext = L".zip";
        else ext = L".jar";
    }

    std::wstring game = SelectedMcVersion();
    if (game.empty() && !ver.gameVersions.empty()) {
        std::wstring gv = ver.gameVersions;
        size_t pos = gv.find_first_of(L", ");
        game = (pos == std::wstring::npos) ? gv : gv.substr(0, pos);
    }
    if (game.empty()) game = L"通用";

    std::wstring contentVer = ver.versionNumber;
    if (contentVer.empty()) {
        contentVer = ver.filename;
        size_t p = contentVer.find_last_of(L'.');
        if (p != std::wstring::npos) contentVer = contentVer.substr(0, p);
    }
    if (contentVer.empty()) contentVer = L"unknown";

    return L"[" + title + L"] " + slug + L"-" + game + L"-" + contentVer + ext;
}
