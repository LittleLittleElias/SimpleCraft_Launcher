@echo off
chcp 65001 >nul

echo ========================================
echo   SimpleCraft Launcher Build 1.6.4.1
echo ========================================

where g++ >nul 2>nul
if errorlevel 1 goto NO_GXX
where windres >nul 2>nul
if errorlevel 1 goto NO_WINDRES

set SRCS=Version.Merge.cpp Modpack.Install.cpp Launcher.Main.cpp Logger.Launcher.cpp Logger.Minecraft.cpp Progress.Manager.cpp Check.Text.cpp Check.Files.cpp Check.Settings.cpp Check.Version.cpp Check.Mirror.cpp Download.Http.cpp Download.File.cpp Download.Version.cpp Download.Assets.cpp Download.Loader.cpp Game.Args.cpp Game.Process.cpp Game.Launch.cpp Skin.Apply.cpp Java.Find.cpp Java.Runtime.cpp Mod.Api.cpp Mod.Search.cpp Mod.Detail.cpp Mod.CurseForge.cpp Mod.Download.cpp Zip.Extract.cpp System.Version.cpp UI.Common.cpp UI.Main.cpp UI.Launch.cpp UI.Download.cpp UI.Mod.cpp UI.Progress.cpp UI.Settings.cpp UI.More.cpp UI.News.cpp
set OUT=SimpleCraft Launcher.exe
set RES=Launcher.res.o

if exist "%OUT%" del /f /q "%OUT%"
if exist "%RES%" del /f /q "%RES%"

echo 正在编译资源...
windres -i Launcher.rc -o "%RES%" -O coff --codepage=65001
if errorlevel 1 goto RES_FAIL

echo 正在编译...
g++ -std=c++17 -O2 -municode -mwindows -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 -finput-charset=UTF-8 -static %SRCS% "%RES%" -o "%OUT%" -lcomctl32 -lwinhttp -lshlwapi -lgdiplus -lgdi32 -luser32 -lkernel32 -lole32 -luuid -lcomdlg32 -lshell32 -ladvapi32 -loleaut32 -lws2_32 -lcrypt32
if errorlevel 1 goto COMPILE_FAIL

if exist "%RES%" del /f /q "%RES%"

echo.
echo [成功] 已生成 "%OUT%"
echo 按任意键启动启动器...
pause >nul
start "" "%OUT%"
endlocal
exit /b 0

:NO_GXX
echo [错误] 未找到 g++，请确保 MinGW 已加入 PATH。
pause
exit /b 1

:NO_WINDRES
echo [错误] 未找到 windres，请安装完整的 MinGW-w64 工具链。
pause
exit /b 1

:RES_FAIL
echo.
echo [失败] 资源编译出错。
pause
exit /b 1

:COMPILE_FAIL
echo.
echo [失败] 编译出错，请检查上方信息。
pause
exit /b 1
