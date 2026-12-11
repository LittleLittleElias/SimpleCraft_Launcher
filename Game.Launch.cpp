// Game.Launch.cpp
// SimpleCraft Launcher 1.6.0.0 - 组装命令行并启动游戏
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "Game.Internal.h"
#include "Version.Merge.h"
#include <cstdio>
#include <algorithm>
#include <set>
// ---------------------------------------------------------------------------
// Launch
// ---------------------------------------------------------------------------
static bool HasGameArg(const std::wstring& text, const wchar_t* name) {
    std::vector<std::wstring> toks = Tokenize(text);
    for (size_t i = 0; i < toks.size(); ++i) if (toks[i] == name) return true;
    return false;
}

// 1.6.3.0：Forge 的版本 JSON 只列出引导库，真正的 forge-universal / client-srg
// 是安装器另外放进去的。旧版启动前只检查 JSON 里的库，这两个文件缺失时
// Forge 会在 “No dependencies to load found. Skipping!” 之后直接结束，
// 启动器却看不到任何异常。这里在启动前把它们补齐。
static bool FindFmlGameArg(const mj::Value& root, const wchar_t* name, std::wstring& out) {
    out.clear();
    const mj::Value* args = root.find("arguments");
    if (!args || args->type != mj::Value::OBJECT) return false;
    const mj::Value* game = args->find("game");
    if (!game || game->type != mj::Value::ARRAY) return false;
    for (size_t i = 0; i + 1 < game->arr.size(); ++i) {
        const mj::Value& k = game->arr[i];
        const mj::Value& v = game->arr[i + 1];
        if (k.type == mj::Value::STRING && v.type == mj::Value::STRING &&
            U82W(k.str) == name) {
            out = U82W(v.str);
            return true;
        }
    }
    return false;
}

static bool ForgeRuntimeBad(const std::wstring& path, long long minSize) {
    return !FileExists(path) || FileSizeOf(path) < minSize;
}

static bool EnsureForgeRuntime(const std::wstring& versionId, const mj::Value& root,
                               const std::wstring& mainClass, std::wstring& err) {
    err.clear();
    if (mainClass != L"cpw.mods.bootstraplauncher.BootstrapLauncher") return true;

    std::wstring forgeVer, mcVer, mcpVer, group = L"net.minecraftforge";
    FindFmlGameArg(root, L"--fml.forgeVersion", forgeVer);
    FindFmlGameArg(root, L"--fml.mcVersion", mcVer);
    FindFmlGameArg(root, L"--fml.mcpVersion", mcpVer);
    FindFmlGameArg(root, L"--fml.forgeGroup", group);
    // NeoForge 也使用 BootstrapLauncher，但它的运行库命名不同，交给它自己的安装流程。
    // 整合包版本名不一定含 "-forge-"，只要 FML 参数表明是 Forge 就应该检查。
    if (group != L"net.minecraftforge") return true;
    (void)versionId;
    if (forgeVer.empty() || mcVer.empty()) {
        err = L"Forge 启动参数不完整（缺少 --fml.forgeVersion / --fml.mcVersion），请重新安装 Forge";
        return false;
    }

    std::wstring groupPath = group;
    for (size_t i = 0; i < groupPath.size(); ++i) if (groupPath[i] == L'.') groupPath[i] = L'\\';
    std::wstring verName = mcVer + L"-" + forgeVer;
    std::wstring libRoot = AbsPath(FOLDER_LIBRARIES);
    std::wstring forgeDir = libRoot + L"\\" + groupPath + L"\\forge\\" + verName;
    std::wstring universal = forgeDir + L"\\forge-" + verName + L"-universal.jar";
    // 1.17 起 Forge 才使用 client-srg；1.16.5 及更早版本没有这个文件，
    // 不能因为找不到它就把老版本判成安装损坏。
    bool needsSrg = false;
    {
        size_t p = mcVer.find(L"1.");
        if (p != std::wstring::npos) {
            p += 2;
            int minor = 0;
            while (p < mcVer.size() && iswdigit(mcVer[p])) { minor = minor * 10 + (mcVer[p] - L'0'); ++p; }
            needsSrg = minor >= 17;
        }
    }
    if (needsSrg && mcpVer.empty()) {
        err = L"Forge 启动参数不完整（缺少 --fml.mcpVersion），请重新安装 Forge";
        return false;
    }
    std::wstring srg, extra, patched;
    if (needsSrg) {
        std::wstring clientDir = libRoot + L"\\net\\minecraft\\client\\" + mcVer + L"-" + mcpVer;
        srg = clientDir + L"\\client-" + mcVer + L"-" + mcpVer + L"-srg.jar";
        extra = clientDir + L"\\client-" + mcVer + L"-" + mcpVer + L"-extra.jar";
        patched = forgeDir + L"\\forge-" + verName + L"-client.jar";
    }

    bool repaired = false;
    if (ForgeRuntimeBad(universal, 128 * 1024)) {
        LauncherLog_WarnM(L"ModLoader", L"Forge 运行库缺失，准备补全: %ls", universal.c_str());
        Progress_SetStage(STAGE_GAME_LIBS);
        Progress_SetTask(L"补全 Forge 运行库...");
        EnsureFolder(forgeDir);
        DeleteFileW(universal.c_str());
        std::wstring rel = groupPath + L"/forge/" + verName + L"/forge-" + verName + L"-universal.jar";
        std::wstring url = (g_Settings.downloadSource == DSM_BMCLAPI)
            ? L"https://bmclapi2.bangbang93.com/maven/" + rel
            : L"https://maven.minecraftforge.net/" + rel;
        bool ok = Downloader_HttpGetToFile(url, universal);
        if (!ok && g_Settings.downloadSource == DSM_BMCLAPI) {
            std::wstring official = L"https://maven.minecraftforge.net/" + rel;
            LauncherLog_Warn(L"镜像补全 Forge 运行库失败，改从 Forge 官方源重试");
            ok = Downloader_HttpGetToFile(official, universal);
        }
        if (!ok) {
            LauncherLog_WarnM(L"ModLoader", L"Forge 运行库直接下载失败，改为重新运行 Forge 安装器");
            if (!Downloader_InstallForge(mcVer, forgeVer)) {
                err = L"Forge 运行库缺失，自动补全失败：" + universal;
                return false;
            }
        }
        repaired = true;
    }
    bool badClient = !srg.empty() && (ForgeRuntimeBad(srg, 1024 * 1024) ||
                                      ForgeRuntimeBad(extra, 1024 * 1024) ||
                                      ForgeRuntimeBad(patched, 1024 * 1024));
    if (badClient) {
        LauncherLog_WarnM(L"ModLoader", L"Forge 客户端运行库不完整（srg/extra/client），准备重新运行安装器");
        Progress_SetStage(STAGE_GAME_LIBS);
        Progress_SetTask(L"补全 Forge 运行库...");
        if (!srg.empty()) DeleteFileW(srg.c_str());
        if (!extra.empty()) DeleteFileW(extra.c_str());
        if (!patched.empty()) DeleteFileW(patched.c_str());
        if (!Downloader_InstallForge(mcVer, forgeVer)) {
            err = L"Forge 客户端运行库不完整，自动补全失败：" + srg;
            return false;
        }
        repaired = true;
    }
    if (ForgeRuntimeBad(universal, 128 * 1024) ||
        (!srg.empty() && (ForgeRuntimeBad(srg, 1024 * 1024) ||
                          ForgeRuntimeBad(extra, 1024 * 1024) ||
                          ForgeRuntimeBad(patched, 1024 * 1024)))) {
        err = L"Forge 运行库仍不完整，请重新安装 Forge：" + universal;
        return false;
    }
    if (repaired) {
        LauncherLog_InfoM(L"ModLoader", L"Forge 运行库已补齐，继续启动");
        Progress_SetStage(STAGE_LAUNCH);
        Progress_SetTask(L"准备启动游戏...");
    }
    return true;
}

static bool g_ExportLaunchOnly = false;   // 导出启动脚本时不启动进程

bool Game_LaunchWithJava(const std::wstring& versionId, const std::wstring& javaExe) {
    // 1.6.2.6：只把“本启动器上次启动的那个 PID”当成已在运行。
    // 旧逻辑看到任意 java + LWJGL/GLFW 窗口就拦截，会把官方启动器或其他启动器的
    // Minecraft 当成自己的，点启动只置前别人的窗口，选中版本根本不启动。
    GameWindowHit running;
    bool found = false;
    if (!g_ExportLaunchOnly && g_LastGamePid && IsProcessAlive(g_LastGamePid)) {
        if (FindRunningGameWindow(running) && running.pid == g_LastGamePid) found = true;
        if (!found) {
            LauncherLog_Info(L"游戏进程 (PID %u) 仍在运行，等待窗口出现...", g_LastGamePid);
            for (int i = 0; i < 6 && !found; ++i) {
                Sleep(500);
                if (!IsProcessAlive(g_LastGamePid)) break;
                if (FindRunningGameWindow(running) && running.pid == g_LastGamePid) found = true;
            }
        }
    }

    if (found) {
        ForceForegroundWindow(running.hwnd);
        LauncherLog_Info(L"检测到本启动器启动的游戏进程 (PID %u)，已将窗口恢复并置于最前", running.pid);
        if (g_App.hMain && IsWindow(g_App.hMain))
            PostMessageW(g_App.hMain, WM_APP_GAME_LAUNCHED, 1, 0);   // 1 = 已在运行，已置前
        return true;
    }

    if (g_LastGamePid && IsProcessAlive(g_LastGamePid)) {
        // 进程在、窗口还没建：再启动一次只会变成两个实例，直接返回并提示
        LauncherLog_Warn(L"游戏进程 (PID %u) 仍在运行但尚未创建窗口，跳过本次启动", g_LastGamePid);
        if (g_App.hMain && IsWindow(g_App.hMain))
            PostMessageW(g_App.hMain, WM_APP_GAME_LAUNCHED, 2, 0);   // 2 = 进程在跑，窗口未出
        return true;
    }
    g_LastGamePid = 0;

    std::wstring verDir = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + versionId);
    std::wstring jsonFile = verDir + L"\\" + versionId + L".json";
    if (!FileExists(jsonFile)) {
        FailLaunch(ERROR_FILE_NOT_FOUND, L"版本描述文件缺失: " + jsonFile);
        return false;
    }
    if (!FileExists(javaExe)) {
        FailLaunch(ERROR_FILE_NOT_FOUND, L"Java 不存在: " + javaExe);
        return false;
    }

    g_Java32 = Java_Is32Bit(javaExe);
    mj::Value root;
    if (!mj::Parse(W2U8(ReadFileUtf8W(jsonFile)), root)) {
        FailLaunch(ERROR_BAD_FORMAT, L"版本 JSON 解析失败: " + jsonFile);
        return false;
    }
    if (!MergeInherits(root, versionId)) {
        FailLaunch(ERROR_FILE_NOT_FOUND, L"父版本文件缺失，无法合并 inheritsFrom");
        return false;
    }

    std::wstring clientJar = verDir + L"\\" + versionId + L".jar";
    if (!FileExists(clientJar)) {
        if (const mj::Value* jf = root.find("jar")) {
            if (jf->type == mj::Value::STRING) {
                std::wstring jv = U82W(jf->str);
                clientJar = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + jv + L"\\" + jv + L".jar");
            }
        }
    }
    if (!FileExists(clientJar)) {
        if (const mj::Value* in = root.find("inheritsFrom")) {
            if (in->type == mj::Value::STRING) {
                std::wstring pv = U82W(in->str);
                clientJar = AbsPath(std::wstring(FOLDER_VERSIONS) + L"\\" + pv + L"\\" + pv + L".jar");
            }
        }
    }
    if (!FileExists(clientJar)) {
        FailLaunch(ERROR_FILE_NOT_FOUND, L"客户端 jar 缺失，请重新下载原版");
        return false;
    }

    std::wstring mainClass;
    if (const mj::Value* mc = root.find("mainClass")) {
        if (mc->type == mj::Value::STRING) mainClass = U82W(mc->str);
    }
    if (mainClass.empty()) {
        FailLaunch(ERROR_BAD_FORMAT, L"版本 JSON 缺少 mainClass");
        return false;
    }

    // 1.6.3.0：现代 Forge 的 universal / client-srg 不在版本 JSON 的 libraries 里，
    // 但 Forge 启动时一定会按 libraryDirectory 去找；缺失就会静默退出。
    {
        std::wstring forgeErr;
        if (!EnsureForgeRuntime(versionId, root, mainClass, forgeErr)) {
            FailLaunch(ERROR_FILE_NOT_FOUND, forgeErr);
            return false;
        }
    }

    std::wstring assetsId = L"legacy";
    if (const mj::Value* a = root.find("assets")) {
        if (a->type == mj::Value::STRING) assetsId = U82W(a->str);
    }

    std::wstring gameDir = (g_Settings.versionIsolation == VIM_ALL)
        ? verDir
        : AbsPath(FOLDER_MINECRAFT);
    std::wstring nativesDir = verDir + L"\\natives";
    std::wstring assetsDir = AbsPath(FOLDER_ASSETS);
    std::wstring virtualDir = assetsDir + L"\\virtual\\" + assetsId;
    std::wstring gameAssets = DirExists(virtualDir) ? virtualDir : assetsDir;

    // 1.6.2.0：按设置生成/移除游戏内皮肤资源包
    {
        std::wstring skinInfo;
        if (!Skin_ApplyToGame(gameDir, versionId, clientJar, skinInfo)) LauncherLog_Warn(L"皮肤应用失败：%ls", skinInfo.c_str());
        else LauncherLog_Info(L"皮肤：%ls", skinInfo.c_str());
    }

    std::vector<std::wstring> classpath;
    std::set<std::wstring> seen;
    std::vector<std::wstring> nativeJars;

    const mj::Value* libs = root.find("libraries");
    if (libs && libs->type == mj::Value::ARRAY) {
        for (size_t i = 0; i < libs->arr.size(); ++i) {
            const mj::Value& lib = libs->arr[i];
            if (!LibRulesAllow(lib)) continue;
            const mj::Value* d = lib.find("downloads");
            if (!d) {
                // 1.6.2.6：Fabric/Quilt profile 的库只有 name+url，按 Maven 规则拼路径。
                std::wstring rel, u, sha; long long sz = -1;
                if (MavenLibraryInfo(lib, rel, u, sha, sz)) {
                    std::wstring full = AbsPath(std::wstring(FOLDER_LIBRARIES) + L"\\" + rel);
                    if (!FileExists(full)) {
                        LauncherLog_Warn(L"库文件缺失: %ls", full.c_str());
                        continue;
                    }
                    std::wstring key = StrLower(full);
                    if (seen.insert(key).second) classpath.push_back(full);
                }
                continue;
            }

            const mj::Value* art = d->find("artifact");
            if (art) {
                const mj::Value* path = art->find("path");
                if (path && path->type == mj::Value::STRING) {
                    std::wstring p = U82W(path->str);
                    std::replace(p.begin(), p.end(), L'/', L'\\');
                    std::wstring full = AbsPath(std::wstring(FOLDER_LIBRARIES) + L"\\" + p);
                    if (!FileExists(full)) {
                        LauncherLog_Warn(L"库文件缺失: %ls", full.c_str());
                        continue;
                    }
                    std::wstring key = StrLower(full);
                    if (seen.insert(key).second) classpath.push_back(full);
                }
            }

            if (const mj::Value* cls = d->find("classifiers")) {
                if (cls->type == mj::Value::OBJECT) {
                    std::wstring key = NativeClassifier(lib);
                    if (!key.empty()) {
                        const mj::Value* c = cls->find(W2U8(key).c_str());
                        if (c) {
                            const mj::Value* path = c->find("path");
                            if (path && path->type == mj::Value::STRING) {
                                std::wstring p = U82W(path->str);
                                std::replace(p.begin(), p.end(), L'/', L'\\');
                                nativeJars.push_back(AbsPath(std::wstring(FOLDER_LIBRARIES) + L"\\" + p));
                            }
                        }
                    }
                }
            }
        }
    }
    // 1.6.2.5：1.6 以前的版本没有资源包，皮肤覆盖 jar 必须排在 client.jar 之前，
    // 游戏用 Class.getResourceAsStream 取 mob/char.png 时才会优先命中我们的贴图
    if (!g_SkinExtraJar.empty() && FileExists(g_SkinExtraJar)) {
        std::wstring key = StrLower(g_SkinExtraJar);
        if (seen.insert(key).second) classpath.push_back(g_SkinExtraJar);
    }
    {
        std::wstring key = StrLower(clientJar);
        if (seen.insert(key).second) classpath.push_back(clientJar);
    }

    if (!nativeJars.empty()) {
        std::wstring signature;
        for (size_t i = 0; i < nativeJars.size(); ++i)
            signature += nativeJars[i] + L"|" + std::to_wstring(FileStamp(nativeJars[i])) + L";";
        std::wstring stampPath = nativesDir + L"\\.stamp";
        std::wstring old = ReadFileUtf8W(stampPath);
        if (old != signature || !DirExists(nativesDir)) {
            DeleteDirRecursive(nativesDir);
            EnsureFolder(nativesDir);
            for (size_t i = 0; i < nativeJars.size(); ++i)
                ExtractNatives(nativeJars[i], nativesDir);
            FILE* fp = _wfopen(stampPath.c_str(), L"wb");
            if (fp) {
                std::string u = W2U8(signature);
                fwrite(u.data(), 1, u.size(), fp);
                fclose(fp);
            }
        }
    } else {
        EnsureFolder(nativesDir);
    }

    std::wstring cpStr;
    for (size_t i = 0; i < classpath.size(); ++i) {
        if (i) cpStr += L";";
        cpStr += classpath[i];
    }

    // 1.6.1.2：启动器只保留离线模式
    std::wstring playerName = g_Settings.playerName;
    std::wstring uuid = OfflineUuid(playerName);
    std::map<std::wstring, std::wstring> vars;
    vars[L"auth_player_name"]      = playerName;
    vars[L"version_name"]          = versionId;
    vars[L"game_directory"]        = gameDir;
    vars[L"assets_root"]           = assetsDir;
    vars[L"game_assets"]           = gameAssets;
    vars[L"assets_index_name"]     = assetsId;
    vars[L"auth_uuid"]             = uuid;
    vars[L"auth_access_token"]     = L"0";
    vars[L"auth_session"]          = L"token:0:" + uuid;
    vars[L"user_type"]             = L"legacy";
    vars[L"version_type"]          = L"release";
    vars[L"natives_directory"]     = nativesDir;
    vars[L"launcher_name"]         = LAUNCHER_NAME;
    vars[L"launcher_version"]      = LAUNCHER_VERSION;
    vars[L"classpath"]             = cpStr;
    vars[L"classpath_separator"]   = L";";
    vars[L"library_directory"]     = AbsPath(FOLDER_LIBRARIES);
    vars[L"clientid"]              = L"";
    vars[L"auth_xuid"]             = L"";
    vars[L"user_properties"]       = L"{}";
    vars[L"resolution_width"]      = Format(L"%d", g_Settings.gameWidth);
    vars[L"resolution_height"]     = Format(L"%d", g_Settings.gameHeight);
    vars[L"quickPlayPath"]         = L"";
    vars[L"quickPlaySingleplayer"] = L"";
    vars[L"quickPlayMultiplayer"]  = L"";
    vars[L"quickPlayRealms"]       = L"";

    RuleContext ctx;

    std::vector<std::wstring> jvm;
    int launchMem = g_Settings.memoryMB;
    if (g_Java32 && launchMem > 1536) {
        LauncherLog_Warn(L"检测到 32 位 Java，最大内存从 %d MB 降为 1536 MB", launchMem);
        launchMem = 1536;
    }
    // 1.6.2.6：设置超过物理内存时 JVM 会直接起不来；先留 512MB 给系统。
    {
        MEMORYSTATUSEX ms = { sizeof(ms) };
        if (GlobalMemoryStatusEx(&ms)) {
            long long totalMB = (long long)(ms.ullTotalPhys / (1024ULL * 1024ULL));
            if (totalMB > 0 && launchMem > totalMB - 512) {
                int capped = (int)(totalMB - 512);
                if (capped < 512) capped = 512;
                LauncherLog_Warn(L"物理内存 %lld MB，最大内存从 %d MB 降为 %d MB", totalMB, launchMem, capped);
                launchMem = capped;
            }
        }
    }
    jvm.push_back(Format(L"-Xmx%dM", launchMem));
    jvm.push_back(Format(L"-Xms%dM", launchMem / 2));
    {
        std::vector<std::wstring> user = Tokenize(g_Settings.jvmArgs);
        jvm.insert(jvm.end(), user.begin(), user.end());
    }
    // 1.6.2.6：默认提高线程栈，避免大型整合包/深度递归模组 StackOverflowError。
    // 用户自己写了 -Xss / -XX:ThreadStackSize 就完全尊重用户设置。
    {
        bool hasXss = false;
        for (size_t i = 0; i < jvm.size(); ++i) {
            if (jvm[i].compare(0, 4, L"-Xss") == 0 ||
                jvm[i].find(L"-XX:ThreadStackSize") != std::wstring::npos) { hasXss = true; break; }
        }
        if (!hasXss) jvm.push_back(Format(L"-Xss%dM", (g_Java32 || launchMem < 2048) ? 2 : 4));
    }

    bool hasCp = false, hasLibPath = false;
    const mj::Value* args = root.find("arguments");
    if (args) {
        const mj::Value* jvmArgs = args->find("jvm");
        if (jvmArgs && jvmArgs->type == mj::Value::ARRAY) {
            for (size_t i = 0; i < jvmArgs->arr.size(); ++i) {
                std::vector<std::wstring> one;
                ExtractArg(jvmArgs->arr[i], ctx, one);
                for (size_t k = 0; k < one.size(); ++k) {
                    std::wstring v = one[k];
                    ReplaceVarsInPlace(v, vars);
                    if (v == L"-cp" || v == L"-classpath" || v == L"--class-path") hasCp = true;
                    if (v.size() > 19 && v.compare(0, 19, L"-Djava.library.path") == 0) hasLibPath = true;
                    // 1.6.3.0：启动器会把父版本 1.20.1.jar 放进 classpath；
                    // Forge 的 ignoreList 只写了 ${version_name}.jar（= Forge 版本 id），
                    // 父 jar 会被当成 _1._20._1 模块，与 client-srg 的 minecraft 模块
                    // 同时导出同一个包，Forge 在加载界面直接结束进程，且没有崩溃报告。
                    if (mainClass == L"cpw.mods.bootstraplauncher.BootstrapLauncher" &&
                        v.rfind(L"-DignoreList=", 0) == 0) {
                        std::wstring jarName = FileNameOf(clientJar);
                        if (!jarName.empty() && StrLower(v).find(StrLower(jarName)) == std::wstring::npos) {
                            v += L"," + jarName;
                            LauncherLog_InfoM(L"ModLoader", L"Forge ignoreList 追加父客户端 jar: %ls", jarName.c_str());
                        }
                    }
                    jvm.push_back(v);
                }
            }
        }
    }
    if (!hasCp) {
        jvm.push_back(L"-cp");
        jvm.push_back(cpStr);
    }
    if (!hasLibPath) {
        jvm.push_back(L"-Djava.library.path=" + nativesDir);
    }
    jvm.push_back(mainClass);

    std::wstring gameArgText;
    bool hasGameArgs = false;
    if (args) {
        const mj::Value* game = args->find("game");
        if (game && game->type == mj::Value::ARRAY) {
            for (size_t i = 0; i < game->arr.size(); ++i) {
                std::vector<std::wstring> one;
                ExtractArg(game->arr[i], ctx, one);
                for (size_t k = 0; k < one.size(); ++k) {
                    std::wstring v = one[k];
                    ReplaceVarsInPlace(v, vars);
                    gameArgText += L" " + Game_QuoteArg(v);
                }
            }
            hasGameArgs = true;
        }
    }
    if (!hasGameArgs) {
        if (const mj::Value* ma = root.find("minecraftArguments")) {
            if (ma->type == mj::Value::STRING) {
                std::vector<std::wstring> toks = Tokenize(U82W(ma->str));
                for (size_t i = 0; i < toks.size(); ++i) {
                    std::wstring v = toks[i];
                    ReplaceVarsInPlace(v, vars);
                    gameArgText += L" " + Game_QuoteArg(v);
                }
            }
        }
    }

    // 1.6.2.0：版本 JSON 没给窗口参数时，按设置补上
    // 1.6.2.6：按完整参数名判断，避免 --width/--height 被别的参数子串误命中。
    if (g_Settings.gameFullscreen == 1 && !HasGameArg(gameArgText, L"--fullscreen"))
        gameArgText += L" --fullscreen";
    if (!HasGameArg(gameArgText, L"--width"))
        gameArgText += L" --width " + std::to_wstring(g_Settings.gameWidth);
    if (!HasGameArg(gameArgText, L"--height"))
        gameArgText += L" --height " + std::to_wstring(g_Settings.gameHeight);

    std::wstring javaArgs;
    for (size_t i = 0; i < jvm.size(); ++i) javaArgs += L" " + Game_QuoteArg(jvm[i]);
    javaArgs += gameArgText;

    std::wstring cmd = Game_QuoteArg(javaExe) + javaArgs;
    if (cmd.size() > 32000) {
        FailLaunch(ERROR_BUFFER_OVERFLOW, L"命令行过长（>32000 字符），请检查 JVM 参数");
        return false;
    }

    LauncherLog_InfoM(L"Game", L"启动版本 %ls，Java：%ls", versionId.c_str(), javaExe.c_str());
    LauncherLog_InfoM(L"Game", L"游戏目录：%ls", gameDir.c_str());
    LauncherLog_InfoM(L"Game", L"启动命令：%ls", cmd.c_str());

    WriteLatestLaunch(javaExe, javaArgs, gameDir, versionId);
    if (g_ExportLaunchOnly) return true;

    std::wstring javaName = StrLower(FileNameOf(javaExe));
    DWORD flags = (javaName == L"java.exe") ? CREATE_NO_WINDOW : 0;

    // 1.6.3.0：把游戏的 stdout/stderr 落到 Launcher\log\game-console.log。
    // Forge 在窗口出现前抛出的异常只写 stderr，之前启动器完全看不到。
    std::wstring consoleLog = LauncherLog_GetGameConsolePath();
    EnsureFolder(FOLDER_LOG);
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE hConsole = CreateFileW(consoleLog.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa,
                                 CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    STARTUPINFOW si = { sizeof(si) };
    bool inheritHandles = false;
    if (hConsole != INVALID_HANDLE_VALUE) {
        // 1.6.4.1：这里不能再带 STARTF_USESHOWWINDOW + SW_HIDE。
        // Java/LWJGL 可能把第一次 ShowWindow 当成默认动作，结果游戏进程已经起来，
        // 但 Minecraft 主窗口被隐藏，启动器只能一直等窗口。
        // 控制台窗口已由 java.exe 的 CREATE_NO_WINDOW 或 javaw.exe 本身处理，
        // 不需要再把游戏进程的主窗口一起隐藏。
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = hConsole;
        si.hStdError = hConsole;
        si.hStdInput = NULL;
        inheritHandles = true;
    }
    PROCESS_INFORMATION pi = {};
    std::wstring tmp = cmd;
    BOOL created = CreateProcessW(NULL, &tmp[0], NULL, NULL, inheritHandles ? TRUE : FALSE,
                                  flags, NULL, gameDir.c_str(), &si, &pi);
    if (hConsole != INVALID_HANDLE_VALUE) CloseHandle(hConsole);
    if (!created) {
        FailLaunch(GetLastError(), L"CreateProcess 失败，Java: " + javaExe);
        return false;
    }
    LauncherLog_InfoM(L"Game", L"游戏进程已创建：PID %u，控制台输出：%ls",
                      (unsigned)pi.dwProcessId, consoleLog.c_str());

    g_LastLaunchedVersion = versionId;
    g_LastGamePid = pi.dwProcessId;

    DWORD prio = NORMAL_PRIORITY_CLASS;
    switch (g_Settings.javaPriority) {
        case JP_LOW:    prio = IDLE_PRIORITY_CLASS;         break;
        case JP_BELOW:  prio = BELOW_NORMAL_PRIORITY_CLASS; break;
        case JP_HIGH:   prio = HIGH_PRIORITY_CLASS;         break;
        case JP_ABOVE:  prio = ABOVE_NORMAL_PRIORITY_CLASS; break;
        default:        prio = NORMAL_PRIORITY_CLASS;       break;
    }
    SetPriorityClass(pi.hProcess, prio);
    CloseHandle(pi.hThread);

    HANDLE hWatch = NULL;
    if (DuplicateHandle(GetCurrentProcess(), pi.hProcess, GetCurrentProcess(), &hWatch,
                        0, FALSE, DUPLICATE_SAME_ACCESS)) {
        GameWatchParam* wp = new GameWatchParam{ hWatch, g_App.hMain, versionId };
        HANDLE hThread = CreateThread(NULL, 0, GameWatchThread, wp, 0, NULL);
        if (hThread) CloseHandle(hThread);
        else { CloseHandle(hWatch); delete wp; }
    }
    CloseHandle(pi.hProcess);

    if (g_App.hMain && IsWindow(g_App.hMain))
        PostMessageW(g_App.hMain, WM_APP_GAME_LAUNCHED, 0, 0);
    return true;
}

// ---------------------------------------------------------------------------
// Prepare + launch
// ---------------------------------------------------------------------------
bool Game_PrepareAndLaunch(const std::wstring& id, const std::wstring& url, bool isLaunchMode) {
    if (Progress_IsCancelled()) return false;

    if (isLaunchMode) {
        // 1.5.7.3：点“启动”的瞬间先看一眼，游戏已经在跑就只把窗口置前，
        // 不再走一遍资源补全（否则要等几秒才反应过来）
        GameWindowHit running;
        if (g_LastGamePid && IsProcessAlive(g_LastGamePid) &&
            FindRunningGameWindow(running) && running.pid == g_LastGamePid) {
            ForceForegroundWindow(running.hwnd);
            LauncherLog_Info(L"启动前检测到本启动器启动的游戏进程 (PID %u)，已将其窗口置于最前", running.pid);
            if (g_App.hMain && IsWindow(g_App.hMain))
                PostMessageW(g_App.hMain, WM_APP_GAME_LAUNCHED, 1, 0);
            return true;
        }
    }

    SetCurrentDirectoryW(GetExeDir().c_str());
    // 1.6.2.6：下载和启动都在补文件前解析实际 Java，先确定 32/64 位，
    // 这样 natives 会按真正要用的 Java 选，而不是永远选 64 位。
    Progress_SetStage(STAGE_JAVA);
    Progress_SetTask(L"检查 Java Runtime...");
    std::wstring javaExe = Java_GetOrDownload(id);
    if (javaExe.empty() || Progress_IsCancelled()) {
        Progress_SetTask(System_IsWin10OrGreater()
            ? L"Java 获取失败"
            : L"Windows 7/8 请先安装 BellSoft Liberica JDK 8/17/21，再重试");
        return false;
    }
    g_Java32 = Java_Is32Bit(javaExe);
    Progress_SetPercent(100);

    // 1.5.7.4：下载和启动都先确认版本文件齐了。
    // 1.6.4.0：拆成 json / 支持库 / 资源 / 安装游戏四段，进度页按真实阶段推进。
    bool completeBefore = Downloader_IsVersionComplete(id);
    if (completeBefore) {
        Progress_SkipStage(STAGE_VERSION_JSON);
        Progress_SkipStage(STAGE_VERSION_LIBS);
    } else {
        bool filesOk = Downloader_EnsureVersionFilesSync(id, url, STAGE_VERSION_LIBS, true);
        if (!filesOk) {
            if (!isLaunchMode) {
                Progress_SetTask(L"游戏文件补全失败");
                return false;
            }
            // 启动模式下补全失败也继续试一次，游戏或许还能跑；失败原因已在日志里
            LauncherLog_Warn(L"版本 %ls 依赖补全失败，仍尝试启动", id.c_str());
        }
    }
    Progress_SetPercent(100);

    Progress_SetStage(STAGE_ASSETS);
    Progress_SetTask(L"下载原版资源文件...");
    if (!Downloader_EnsureAssetsSync(id, !isLaunchMode)) {
        Progress_SetTask(Progress_IsCancelled() ? L"已取消" : L"资源文件补全失败");
        return false;
    }
    Progress_SetPercent(100);

    if (Progress_IsCancelled()) return false;

    Progress_SetStage(STAGE_GAME_INSTALL);
    Progress_SetTask(isLaunchMode ? L"检查游戏文件..." : L"安装游戏...");
    Progress_SetPercent(100);
    if (!isLaunchMode) {
        // 1.6.4.0：纯下载任务到此为止；下载完成后不再自动启动游戏。
        if (!Downloader_IsVersionComplete(id)) {
            Progress_SetTask(L"依赖文件仍不完整");
            LauncherLog_Warn(L"版本 %ls 下载结束但依赖仍不完整", id.c_str());
            return false;
        }
        Progress_SkipStage(STAGE_LAUNCH);
        Progress_SetPercent(100);
        LauncherLog_Info(L"版本 %ls 已下载完成，等待启动指令", id.c_str());
        return true;
    }

    Progress_SetStage(STAGE_LAUNCH);
    Progress_SetTask(L"准备启动游戏...");
    Progress_SetTask(L"启动游戏进程...");
    if (!Game_LaunchWithJava(id, javaExe)) {
        Progress_SetTask(L"启动失败");
        return false;
    }
    Progress_SetPercent(100);
    return true;
}

// 1.6.4.0：版本设置里的“导出启动脚本”，复用完整参数生成，只写 Launcher\LatestLaunch.bat。
bool Game_ExportLaunchScript(const std::wstring& versionId, const std::wstring& javaExe) {
    if (versionId.empty() || javaExe.empty()) return false;
    g_ExportLaunchOnly = true;
    bool ok = Game_LaunchWithJava(versionId, javaExe);
    g_ExportLaunchOnly = false;
    return ok;
}
