// Launcher.Main.cpp
// SimpleCraft Launcher 1.6.0.0
#include "Launcher.Common.h"
#include "UI.Internal.h"
#include "Mod.Internal.h"

AppContext g_App = {};

static bool RunInitialization() {
    if (!System_IsWin7OrGreater()) {
        MessageBoxW(NULL, L"本启动器需要 Windows 7 SP1 或更高版本。", L"系统不受支持", MB_OK | MB_ICONERROR);
        return false;
    }
    if (!System_Is64BitOS()) {
        MessageBoxW(NULL, L"本启动器是 64 位程序，需要 64 位 Windows 7 SP1 及以上系统。", L"系统不受支持", MB_OK | MB_ICONERROR);
        return false;
    }
    if (!System_CanWriteExeDir()) {
        std::wstring msg = L"启动器所在目录不可写：\n\n" + GetExeDir() +
                           L"\n\n请不要放在 C:\\Program Files 等受保护目录，\n"
                           L"请把整个启动器文件夹移动到桌面或 D 盘等普通目录后重试。";
        MessageBoxW(NULL, msg.c_str(), L"目录不可写", MB_OK | MB_ICONERROR);
        return false;
    }

    // 1.6.1.1：必须在日志文件打开前统一文件夹大小写，否则 log 目录被占用无法重命名。
    System_MigrateLegacyFolders();

    if (!LauncherLog_Init()) {
        LauncherLog_ShowError(L"启动失败", L"无法初始化日志系统。");
        return false;
    }
    LauncherLog_InfoM(L"Application", L"启动阶段：开始检查运行环境");
    if (System_IsWin7()) {
        LauncherLog_Warn(L"Windows 7 环境：请确认已安装 KB3140245 并启用 TLS 1.2；"
                         L"自动下载的 Adoptium JDK 不支持 Win7，建议手动安装 Liberica JDK 8/17。");
    }

    LauncherLog_InfoM(L"Application", L"启动阶段：创建目录结构");
    if (!InitLauncherEnvironment()) {
        LauncherLog_ShowError(L"启动失败", L"无法创建启动器目录结构。");
        return false;
    }

    Settings_Load();
    Settings_EnsureUnicode();
    LauncherLog_InfoM(L"Settings", L"已加载设置：版本=%ls，内存=%d MB，隔离=%d，可见性=%d，下载线程=%d",
                      g_Settings.selectedVersion.empty() ? L"(未选择)" : g_Settings.selectedVersion.c_str(),
                      g_Settings.memoryMB, g_Settings.versionIsolation,
                      g_Settings.launcherVisibility, g_Settings.downloadThreads);

    LauncherLog_InfoM(L"Application", L"启动阶段：检查启动器文件");
    if (!CheckLauncherFiles()) {
        LauncherLog_ShowError(L"启动失败", L"启动器文件检查失败。");
        return false;
    }
    if (!CheckMinecraftFiles()) {
        LauncherLog_ShowError(L"启动失败", L"Minecraft 文件检查失败。");
        return false;
    }
    EnsureLauncherProfiles(L"latest-release");

    LauncherLog_InfoM(L"Application", L"启动阶段：初始化下载器");
    if (!Downloader_Init()) {
        LauncherLog_ShowError(L"启动失败", L"下载器初始化失败。");
        return false;
    }
    return true;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    (void)hPrevInstance; (void)pCmdLine; (void)nCmdShow;

    HANDLE hMutex = CreateMutexW(NULL, TRUE, L"SimpleCraftLauncher_SingleInstance_Mutex_156");
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND hwnd = FindWindowW(MAIN_CLASS_NAME, NULL);
        if (hwnd) {
            if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
        }
        CloseHandle(hMutex);
        return 0;
    }

    SetCurrentDirectoryW(GetExeDir().c_str());
    SetProcessDPIAware();

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);

    ZeroMemory(&g_App, sizeof(g_App));
    g_App.hInstance = hInstance;
    InitializeCriticalSection(&g_App.cs);
    InitializeCriticalSection(&g_Progress.cs);

    g_App.bInitSuccess = RunInitialization() ? TRUE : FALSE;
    if (!g_App.bInitSuccess) {
        DeleteCriticalSection(&g_Progress.cs);
        DeleteCriticalSection(&g_App.cs);
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    if (!UIRegisterMainClass(hInstance)) {
        MessageBoxW(NULL, L"无法注册主窗口类。", L"错误", MB_OK | MB_ICONERROR);
        DeleteCriticalSection(&g_Progress.cs);
        DeleteCriticalSection(&g_App.cs);
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }
    LauncherLog_InfoM(L"Application", L"启动阶段：创建主窗口");
    g_App.hMain = UICreateMainWindow(hInstance);
    if (!g_App.hMain) {
        MessageBoxW(NULL, L"无法创建主窗口。", L"错误", MB_OK | MB_ICONERROR);
        DeleteCriticalSection(&g_Progress.cs);
        DeleteCriticalSection(&g_App.cs);
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }
    ShowWindow(g_App.hMain, SW_SHOW);
    SetFocus(g_App.hMain);
    UpdateWindow(g_App.hMain);
    {
        RECT rc; GetClientRect(g_App.hMain, &rc);
        LauncherLog_InfoM(L"FormMain", L"主窗口已显示：%d x %d，缩放 %.2f",
                          (int)rc.right, (int)rc.bottom, g_scale);
    }
    // 窗口显示后重新写入账号文本，避免组合框首次获得焦点时整段选中。
    FillAccountCombo();
    SetFocus(g_App.hMain);
    Downloader_FetchVersionManifestAsync();
    Mod_PreloadAsync();   // 1.6.2.2：启动即后台预载社区列表并落盘缓存

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    LauncherLog_Close();
    DeleteCriticalSection(&g_Progress.cs);
    DeleteCriticalSection(&g_App.cs);
    if (hMutex) CloseHandle(hMutex);
    return (int)msg.wParam;
}




