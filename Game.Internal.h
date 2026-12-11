// Game.Internal.h
// SimpleCraft Launcher 1.6.0.0 - 游戏启动模块内部共享声明
#pragma once
#include "Launcher.Common.h"

extern DWORD g_LastGamePid;
struct GameWatchParam { HANDLE hProc; HWND hMain; std::wstring versionId; };

long long    FileStamp(const std::wstring& path);
void         DeleteDirRecursive(const std::wstring& dir);
std::wstring OfflineUuid(const std::wstring& name);

struct GameWindowHit { HWND hwnd; DWORD pid; };

std::wstring Game_QuoteArg(const std::wstring& s);
std::vector<std::wstring> Tokenize(const std::wstring& s);
void         ExtractArg(const mj::Value& v, const RuleContext& ctx, std::vector<std::wstring>& out);

bool         MergeInherits(mj::Value& root, const std::wstring& versionId);
bool         ExtractNatives(const std::wstring& jar, const std::wstring& dir);
std::wstring NativeClassifier(const mj::Value& lib);
std::string  W2CodePage(const std::wstring& w, UINT cp);
void         WriteLatestLaunch(const std::wstring& javaExe, const std::wstring& args,
                               const std::wstring& gameDir, const std::wstring& versionId);
void         FailLaunch(DWORD err, const std::wstring& detail);
bool         FindRunningGameWindow(GameWindowHit& hit);
DWORD WINAPI GameWatchThread(LPVOID p);
bool         IsProcessAlive(DWORD pid);
void         ForceForegroundWindow(HWND hwnd);
