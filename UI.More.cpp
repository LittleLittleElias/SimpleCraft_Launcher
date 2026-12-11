// UI.More.cpp
// SimpleCraft Launcher 1.6.0.0 - UI 模块
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "UI.Internal.h"
#include <cstdio>
#include <algorithm>

const HelpEntry kHelpEntries[HOME_HELP_COUNT] = {
    { L"Minecraft 新手教程", L"中文 Wiki 教程：从第一天生存到通关",        L"https://zh.minecraft.wiki/w/%E6%95%99%E7%A8%8B" },
    { L"游戏指南",           L"中文 Wiki：方块、生物、红石、附魔全资料",    L"https://zh.minecraft.wiki/" },
    { L"Minecraft 下载",     L"官方 Java 版与基岩版下载页",                 L"https://www.minecraft.net/zh-hans/download" },
    { L"启动游戏",           L"Java 环境、内存分配与常见启动问题",          L"https://zh.minecraft.wiki/w/%E5%90%AF%E5%8A%A8%E5%99%A8" },
    { L"社区资源",           L"Modrinth：模组、整合包、资源包与光影",       L"https://modrinth.com/" },
    { L"Minecraft 官网",     L"新闻、更新日志与活动",                       L"https://www.minecraft.net/zh-hans" },
};

// ===========================================================================
// 状态栏接口
// ===========================================================================
void PaintMorePage(HDC hdc, int W, int H) {
    int top = NAVBAR_HEIGHT;
    FillRectColor(hdc, Px4(0, top, 210, H), RGB(247, 248, 250));
    FillRectColor(hdc, Px4(210, top, 211, H), RGB(230, 230, 230));

    const WCHAR* tabs[MORE_TAB_COUNT] = { L"帮助", L"关于" };
    for (int i = 0; i < MORE_TAB_COUNT; ++i) {
        bool active = (g_UI.moreTab == i);
        RECT r = Px(g_UI.rcMoreTab[i]);
        if (active) FillRectColor(hdc, r, RGB(220, 234, 250));
        r.left += S(15);
        DrawTextLine(hdc, tabs[i], r, active ? RGB(30, 90, 160) : RGB(60, 60, 60), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    if (g_UI.moreTab == MORE_TAB_HELP) {
        DrawTextLine(hdc, L"帮助", Px4(218, top + 18, W - 40, top + 50), RGB(40, 40, 40), g_UI.hFontTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        for (int i = 0; i < HOME_HELP_COUNT; ++i) {
            RECT r = Px(g_UI.rcHelpItem[i]);
            bool hv = (g_UI.hovHelpItem == i);
            DrawRoundRectColor(hdc, r, hv ? RGB(243, 247, 252) : RGB(252, 252, 252), hv ? RGB(190, 214, 240) : RGB(226, 229, 233), 8);
            DrawTextLine(hdc, kHelpEntries[i].title, Px4(g_UI.rcHelpItem[i].left + 18, g_UI.rcHelpItem[i].top, g_UI.rcHelpItem[i].right - 18, g_UI.rcHelpItem[i].bottom),
                         RGB(35, 35, 35), g_UI.hFontBtn, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    } else {
        DrawTextLine(hdc, LAUNCHER_NAME, Px4(218, top + 30, W - 40, top + 60), RGB(40, 40, 40), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextLine(hdc, L"版本：" LAUNCHER_VERSION, Px4(218, top + 64, W - 40, top + 90), RGB(60, 60, 60), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextLine(hdc, LAUNCHER_AUTHOR, Px4(218, top + 94, W - 40, top + 120), RGB(60, 60, 60), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextLine(hdc, L"本启动器为第三方工具，与 Mojang Studios / Microsoft 无隶属关系。", Px4(218, top + 140, W - 40, top + 166), RGB(150, 150, 150), g_UI.hFontSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}
