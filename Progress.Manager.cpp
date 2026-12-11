// Progress.Manager.cpp
// SimpleCraft Launcher 1.6.0.0
#include "Launcher.Common.h"

ProgressContext g_Progress = {};
static volatile LONG g_lastNotifyTick = 0;

void Progress_GetSnapshot(ProgressSnapshot& out) {
    EnterCriticalSection(&g_Progress.cs);
    out.active          = g_Progress.active;
    out.finished        = g_Progress.finished;
    out.result          = g_Progress.result;
    out.cancelRequested = g_Progress.cancelRequested;
    out.mode            = g_Progress.mode;
    out.curStage        = g_Progress.curStage;
    out.percent         = g_Progress.percent;
    for (int i = 0; i < STAGE_COUNT; ++i) out.stageStatus[i] = g_Progress.stageStatus[i];
    lstrcpynW(out.taskText, g_Progress.taskText, 512);
    LeaveCriticalSection(&g_Progress.cs);
}

void Progress_Begin(int mode) {
    EnterCriticalSection(&g_Progress.cs);
    g_Progress.active          = TRUE;
    g_Progress.finished        = FALSE;
    g_Progress.result          = FALSE;
    g_Progress.cancelRequested = FALSE;
    g_Progress.mode            = mode;
    g_Progress.percent         = 0;
    for (int i = 0; i < STAGE_COUNT; ++i) g_Progress.stageStatus[i] = SS_PENDING;

    if (mode == PM_LAUNCH) {
        g_Progress.stageStatus[STAGE_JAVA] = SS_SKIPPED;
        g_Progress.curStage = STAGE_VERSION_JSON;
        g_Progress.stageStatus[STAGE_VERSION_JSON] = SS_RUNNING;
    } else if (mode == PM_INSTALL) {
        // 加载器安装时原版三阶段已经完成，只展示加载器安装到补游戏库这一段。
        g_Progress.stageStatus[STAGE_JAVA]         = SS_SKIPPED;
        g_Progress.stageStatus[STAGE_VERSION_JSON] = SS_DONE;
        g_Progress.stageStatus[STAGE_VERSION_LIBS] = SS_DONE;
        g_Progress.stageStatus[STAGE_ASSETS]       = SS_DONE;
        g_Progress.stageStatus[STAGE_LOADER_MAIN]  = SS_RUNNING;
        g_Progress.curStage = STAGE_LOADER_MAIN;
    } else if (mode == PM_MOD_DOWNLOAD) {
        g_Progress.stageStatus[STAGE_MOD_FILE] = SS_RUNNING;
        g_Progress.curStage = STAGE_MOD_FILE;
    } else {
        g_Progress.stageStatus[STAGE_JAVA] = SS_RUNNING;
        g_Progress.curStage = STAGE_JAVA;
    }
    g_Progress.taskText[0] = L'\0';
    LeaveCriticalSection(&g_Progress.cs);

    InterlockedExchange(&g_lastNotifyTick, 0);
    Progress_NotifyUI();
}

void Progress_SetStage(int stage) {
    if (stage < 0 || stage >= STAGE_COUNT) return;
    EnterCriticalSection(&g_Progress.cs);
    // 整合包/Mod 下载只有“下载文件 / 准备安装”两行，内部补原版或安装加载器时
    // 不允许把阶段列表改成原版安装步骤；任务文字仍然可以继续更新。
    if (g_Progress.mode == PM_MOD_DOWNLOAD &&
        stage != STAGE_MOD_FILE && stage != STAGE_MOD_PREPARE) {
        LeaveCriticalSection(&g_Progress.cs);
        return;
    }
    if (g_Progress.curStage >= 0 && g_Progress.curStage < STAGE_COUNT &&
        g_Progress.curStage != stage &&
        g_Progress.stageStatus[g_Progress.curStage] == SS_RUNNING) {
        g_Progress.stageStatus[g_Progress.curStage] = SS_DONE;
    }
    g_Progress.curStage = stage;
    if (g_Progress.stageStatus[stage] != SS_SKIPPED) {
        g_Progress.stageStatus[stage] = SS_RUNNING;
    }
    g_Progress.percent = 0;
    LeaveCriticalSection(&g_Progress.cs);
    Progress_NotifyUI();
}

void Progress_SkipStage(int stage) {
    if (stage < 0 || stage >= STAGE_COUNT) return;
    EnterCriticalSection(&g_Progress.cs);
    g_Progress.stageStatus[stage] = SS_SKIPPED;
    if (g_Progress.curStage == stage) g_Progress.curStage = -1;
    LeaveCriticalSection(&g_Progress.cs);
    Progress_NotifyUI();
}

void Progress_SetPercent(int percent) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    EnterCriticalSection(&g_Progress.cs);
    BOOL changed = (g_Progress.percent != percent);
    g_Progress.percent = percent;
    LeaveCriticalSection(&g_Progress.cs);
    if (changed) Progress_NotifyUI();
}

void Progress_SetTask(const WCHAR* text) {
    EnterCriticalSection(&g_Progress.cs);
    BOOL changed = (wcscmp(g_Progress.taskText, text ? text : L"") != 0);
    lstrcpynW(g_Progress.taskText, text ? text : L"", 511);
    LeaveCriticalSection(&g_Progress.cs);
    if (changed) Progress_NotifyUI();
}

void Progress_Finish(BOOL success) {
    EnterCriticalSection(&g_Progress.cs);
    if (g_Progress.cancelRequested) success = FALSE;
    if (success) {
        for (int i = 0; i < STAGE_COUNT; ++i) {
            if (g_Progress.stageStatus[i] == SS_RUNNING) g_Progress.stageStatus[i] = SS_DONE;
        }
        g_Progress.percent = 100;
    } else {
        if (g_Progress.curStage >= 0 && g_Progress.curStage < STAGE_COUNT &&
            g_Progress.stageStatus[g_Progress.curStage] != SS_SKIPPED) {
            g_Progress.stageStatus[g_Progress.curStage] = SS_FAILED;
        }
    }
    g_Progress.result   = success;
    g_Progress.finished = TRUE;
    g_Progress.active   = FALSE;
    int mode = g_Progress.mode;
    LeaveCriticalSection(&g_Progress.cs);

    if (g_App.hMain && IsWindow(g_App.hMain))
        PostMessageW(g_App.hMain, WM_APP_PROGRESS_FINISH, success ? 1 : 0, (LPARAM)mode);
}

void Progress_NotifyUI() {
    if (!g_App.hMain || !IsWindow(g_App.hMain)) return;
    DWORD now = GetTickCount();
    for (;;) {
        LONG last = g_lastNotifyTick;
        if (last != 0 && (DWORD)(now - (DWORD)last) < 40) return;
        if (InterlockedCompareExchange(&g_lastNotifyTick, (LONG)now, last) == last) break;
    }
    PostMessageW(g_App.hMain, WM_APP_PROGRESS_UPDATE, 0, 0);
}

BOOL Progress_IsActive() {
    EnterCriticalSection(&g_Progress.cs);
    BOOL a = g_Progress.active;
    LeaveCriticalSection(&g_Progress.cs);
    return a;
}

void Progress_RequestCancel() {
    EnterCriticalSection(&g_Progress.cs);
    g_Progress.cancelRequested = TRUE;
    LeaveCriticalSection(&g_Progress.cs);
    Progress_NotifyUI();
}

BOOL Progress_IsCancelled() {
    EnterCriticalSection(&g_Progress.cs);
    BOOL c = g_Progress.cancelRequested;
    LeaveCriticalSection(&g_Progress.cs);
    return c;
}