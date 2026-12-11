// UI.Progress.cpp
// SimpleCraft Launcher 1.6.0.0 - UI 模块
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "UI.Internal.h"
#include <cstdio>
#include <algorithm>

static const WCHAR* LoaderLabel() {
    int t = g_UI.pendingLoaderType;
    std::wstring id = StrLower(g_UI.progressTaskId);
    if (t == PL_FORGE || (t == 0 && id.find(L"forge") != std::wstring::npos && id.find(L"neoforge") == std::wstring::npos)) return L"Forge";
    if (t == PL_FABRIC || (t == 0 && id.find(L"fabric") != std::wstring::npos)) return L"Fabric";
    if (t == PL_NEOFORGE || (t == 0 && id.find(L"neoforge") != std::wstring::npos)) return L"NeoForge";
    if (t == PL_OPTIFINE || (t == 0 && id.find(L"optifine") != std::wstring::npos)) return L"OptiFine";
    return L"加载器";
}

static std::wstring StageLabel(int stage) {
    switch (stage) {
        case STAGE_JAVA:           return L"检查 Java Runtime";
        case STAGE_VERSION_JSON:   return L"下载原版 json 文件";
        case STAGE_VERSION_LIBS:   return L"下载原版支持库文件";
        case STAGE_ASSETS:         return L"下载原版资源文件";
        case STAGE_LOADER_MAIN:    return Format(L"下载 %ls 主文件", LoaderLabel());
        case STAGE_LOADER_ANALYZE: return Format(L"分析 %ls 支持库文件", LoaderLabel());
        case STAGE_LOADER_LIBS:    return Format(L"下载 %ls 支持库文件", LoaderLabel());
        case STAGE_LOADER_INSTALL: return Format(L"安装 %ls", LoaderLabel());
        case STAGE_GAME_INSTALL:   return L"安装游戏";
        case STAGE_GAME_LIBS:      return L"下载游戏支持库文件";
        case STAGE_LAUNCH:         return L"启动游戏";
        case STAGE_MOD_FILE:
            if (g_UI.modDetailKind == MK_MODPACK) return L"下载整合包文件";
            if (g_UI.modDetailKind == MK_MOD) return L"下载 Mod 文件";
            if (g_UI.modDetailKind == MK_RESOURCEPACK) return L"下载资源包文件";
            if (g_UI.modDetailKind == MK_SHADER) return L"下载光影文件";
            return L"下载文件";
        case STAGE_MOD_PREPARE:
            if (g_UI.modDetailKind == MK_MODPACK) return L"准备安装整合包";
            if (g_UI.modDetailKind == MK_MOD) return L"准备安装 Mod";
            if (g_UI.modDetailKind == MK_RESOURCEPACK) return L"准备安装资源包";
            if (g_UI.modDetailKind == MK_SHADER) return L"准备安装光影";
            return L"准备安装内容";
    }
    return L"";
}

int VisibleStages(const ProgressSnapshot& snap, int out[STAGE_COUNT]) {
    int n = 0;
    if (snap.mode == PM_MOD_DOWNLOAD) {
        out[n++] = STAGE_MOD_FILE;
        out[n++] = STAGE_MOD_PREPARE;
    } else if (snap.mode == PM_INSTALL) {
        out[n++] = STAGE_VERSION_JSON;
        out[n++] = STAGE_VERSION_LIBS;
        out[n++] = STAGE_ASSETS;
        out[n++] = STAGE_LOADER_MAIN;
        out[n++] = STAGE_LOADER_ANALYZE;
        out[n++] = STAGE_LOADER_LIBS;
        out[n++] = STAGE_LOADER_INSTALL;
        out[n++] = STAGE_GAME_INSTALL;
        out[n++] = STAGE_GAME_LIBS;
    } else if (snap.mode == PM_LAUNCH) {
        out[n++] = STAGE_VERSION_JSON;
        out[n++] = STAGE_VERSION_LIBS;
        out[n++] = STAGE_ASSETS;
        out[n++] = STAGE_GAME_INSTALL;
        out[n++] = STAGE_LAUNCH;
    } else {
        out[n++] = STAGE_VERSION_JSON;
        out[n++] = STAGE_VERSION_LIBS;
        out[n++] = STAGE_ASSETS;
        out[n++] = STAGE_GAME_INSTALL;
    }
    return n;
}
int OverallPercent(const ProgressSnapshot& snap, const int* stages, int count) {
    if (count <= 0) {
        if (snap.finished && snap.result) return 100;
        return snap.percent;
    }
    if (snap.finished && snap.result) return 100;
    int completed = 0, cur = 0;
    for (int i = 0; i < count; ++i) if (snap.stageStatus[stages[i]] == SS_DONE || snap.stageStatus[stages[i]] == SS_SKIPPED) ++completed;
    if (snap.curStage >= 0 && snap.curStage < STAGE_COUNT && snap.stageStatus[snap.curStage] == SS_RUNNING) cur = snap.percent;
    return (completed * 100 + cur) / count;
}

// ===========================================================================
// Paint 各页面
// ===========================================================================
void PaintProgressPage(HDC hdc, int W, int H) {
    ProgressSnapshot snap; Progress_GetSnapshot(snap);
    int stages[STAGE_COUNT], stageCount = VisibleStages(snap, stages), pct = OverallPercent(snap, stages, stageCount);
    const WCHAR* modeText = snap.mode == PM_LAUNCH ? L"启动" : snap.mode == PM_INSTALL ? L"安装" : L"下载";
    std::wstring title;
    if (g_UI.cancelThenReturn) {
        title = Format(L"正在取消 - %ls", g_UI.progressTaskId.c_str());
    } else if (g_UI.waitingForGameWindow) {
        title = Format(L"正在启动 - %ls", g_UI.progressTaskId.c_str());
    } else if (snap.finished) {
        if (snap.cancelRequested) title = L"已取消 - " + g_UI.progressTaskId;
        else title = Format(L"%ls%ls - %ls", modeText, snap.result ? L"完成" : L"失败", g_UI.progressTaskId.c_str());
    } else title = Format(L"正在%ls %ls", modeText, g_UI.progressTaskId.c_str());

    COLORREF titleColor = RGB(40, 40, 40);
    if (g_UI.cancelThenReturn) titleColor = RGB(160, 120, 60);
    else if (g_UI.waitingForGameWindow) titleColor = RGB(60, 130, 200);
    else if (snap.finished) titleColor = snap.result ? RGB(60, 160, 60) : (snap.cancelRequested ? RGB(120, 120, 120) : RGB(200, 60, 60));
    DrawTextLine(hdc, title, Px4(40, NAVBAR_HEIGHT + 18, W - 40, NAVBAR_HEIGHT + 58), titleColor, g_UI.hFontTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    DrawRoundRectColor(hdc, Px(g_UI.rcProgressLeft), RGB(255, 255, 255), RGB(220, 220, 220), 10);
    int lx = g_UI.rcProgressLeft.left + 24, ly = g_UI.rcProgressLeft.top + 24, lw = g_UI.rcProgressLeft.right - lx - 24;
    DrawTextLine(hdc, L"当前阶段：", Px4(lx, ly, lx + 200, ly + 22), RGB(100, 100, 100), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE); ly += 26;

    std::wstring stageText = L"准备中...";
    if (g_UI.cancelThenReturn) stageText = L"正在停止任务...";
    else if (g_UI.waitingForGameWindow) stageText = L"等待游戏窗口出现...";
    else if (snap.finished) stageText = snap.cancelRequested ? L"已取消" : (snap.result ? L"全部完成" : L"任务失败");
    else if (snap.curStage >= 0 && snap.curStage < STAGE_COUNT) stageText = StageLabel(snap.curStage);
    else if (snap.mode == PM_MOD_DOWNLOAD) stageText = L"下载内容";
    DrawTextLine(hdc, stageText.c_str(), Px4(lx, ly, lx + lw, ly + 30), g_UI.waitingForGameWindow ? RGB(60, 130, 200) : RGB(40, 40, 40), g_UI.hFontBtn, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); ly += 40;

    DrawTextLine(hdc, L"详细信息：", Px4(lx, ly, lx + lw, ly + 22), RGB(100, 100, 100), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE); ly += 26;
    std::wstring task = snap.taskText;
    if (g_UI.cancelThenReturn) task = L"正在停止任务并清理未完成文件...";
    else if (g_UI.waitingForGameWindow) task = L"游戏进程已启动，正在等待游戏窗口出现...";
    if (task.empty()) task = snap.finished ? (snap.result ? L"完成" : L"未完成") : L"准备中...";
    DrawTextLine(hdc, task, Px4(lx, ly, lx + lw, ly + 66), RGB(70, 70, 70), g_UI.hFontUI, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS); ly += 76;

    WCHAR pctStr[32]; FormatBuf(pctStr, 32, L"%d%%", pct);
    DrawTextLine(hdc, pctStr, Px4(lx, ly, lx + lw, ly + 55), (snap.finished && !snap.result) ? RGB(180, 90, 90) : RGB(60, 130, 200), g_UI.hFontBig, DT_LEFT | DT_VCENTER | DT_SINGLELINE); ly += 60;

    RECT rBar = Px4(lx, ly, lx + lw, ly + 10);
    FillRectColor(hdc, rBar, RGB(230, 230, 230));
    if (pct > 0) {
        RECT rFill = rBar; rFill.right = rBar.left + (rBar.right - rBar.left) * pct / 100;
        FillRectColor(hdc, rFill, (snap.finished && !snap.result) ? RGB(200, 90, 90) : RGB(60, 130, 200));
    }

    DrawRoundRectColor(hdc, Px(g_UI.rcProgressRight), RGB(255, 255, 255), RGB(220, 220, 220), 10);
    int drawIdx = 0;
    for (int i = 0; i < stageCount; ++i) {
        int stage = stages[i]; if (snap.stageStatus[stage] == SS_SKIPPED) continue;
        if (drawIdx >= MAX_PROGRESS_ROWS) break;
        RECT rItem = Px(g_UI.rcProgressStage[drawIdx]);
        if (!snap.finished && stage == snap.curStage) DrawRoundRectColor(hdc, rItem, RGB(235, 244, 254), RGB(200, 220, 245), 8);
        else if (snap.finished && snap.result && snap.stageStatus[stage] == SS_DONE) DrawRoundRectColor(hdc, rItem, RGB(240, 250, 240), RGB(210, 235, 210), 8);
        COLORREF nameColor = RGB(120, 120, 120);
        if (snap.stageStatus[stage] == SS_DONE) nameColor = RGB(60, 160, 60);
        else if (snap.stageStatus[stage] == SS_FAILED) nameColor = RGB(200, 60, 60);
        else if (!snap.finished && stage == snap.curStage) nameColor = RGB(40, 40, 40);

        std::wstring stageName = StageLabel(stage);
        DrawTextLine(hdc, stageName, Px4(rItem.left + 20, rItem.top, rItem.right - 110, rItem.bottom), nameColor, g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        std::wstring statusText = L"...";
        switch (snap.stageStatus[stage]) {
            case SS_DONE: statusText = L"已完成"; break; case SS_FAILED: statusText = L"失败"; break;
            case SS_RUNNING: statusText = Format(L"进行中 %d%%", snap.percent); break; default: statusText = L"等待中"; break;
        }
        DrawTextLine(hdc, statusText, Px4(rItem.right - 120, rItem.top, rItem.right - 16, rItem.bottom), nameColor, g_UI.hFontSmall, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        ++drawIdx;
    }
    COLORREF backBg = g_UI.hovProgressBack ? RGB(225, 232, 242) : RGB(240, 244, 250);
    DrawRoundRectColor(hdc, Px(g_UI.rcProgressBack), backBg, RGB(205, 215, 225), 8);
    DrawTextLine(hdc, g_UI.cancelThenReturn ? L"正在停止..." : L"返回", Px(g_UI.rcProgressBack),
                 g_UI.cancelThenReturn ? RGB(150, 120, 80) : RGB(60, 100, 160), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
