// Zip.Extract.cpp
// SimpleCraft Launcher 1.6.0.0 - ZIP 解压（tar / Shell.Application）

// 1.5.6 - Win7+ universal ZIP extractor
// Strategy: Win10 1803+ use tar.exe (fast); others use Shell.Application COM (Win7+).
#include "Launcher.Common.h"
#include <shlobj.h>
#include <shldisp.h>
#include <cstdio>

#ifndef PROCESSOR_ARCHITECTURE_ARM64
#define PROCESSOR_ARCHITECTURE_ARM64 12
#endif

static std::wstring ZipQuoteArg(const std::wstring& s) {
    if (s.empty()) return L"\"\"";
    if (s.find_first_of(L" \t\"") == std::wstring::npos) return s;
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

static bool ZipRunAndWait(const std::wstring& cmd, DWORD timeoutMs, DWORD& code) {
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    std::wstring tmp = cmd;
    if (!CreateProcessW(NULL, &tmp[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return false;
    DWORD w = WaitForSingleObject(pi.hProcess, timeoutMs);
    if (w == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 3000);
    }
    code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return true;
}

static int ZipCountFilesRecursive(const std::wstring& dir) {
    int count = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            count += ZipCountFilesRecursive(dir + L"\\" + fd.cFileName);
        } else ++count;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return count;
}

static bool ZipExtractShell(const std::wstring& zipPath, const std::wstring& destDir) {
    EnsureFolder(destDir);
    std::vector<WCHAR> full(32768, 0);
    DWORD n = GetFullPathNameW(destDir.c_str(), (DWORD)full.size(), &full[0], NULL);
    std::wstring absDest = (n > 0 && n < full.size()) ? std::wstring(&full[0], n) : destDir;
    EnsureFolder(absDest);

    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool needUninit = SUCCEEDED(hr);

    CLSID clsid;
    hr = CLSIDFromProgID(L"Shell.Application", &clsid);
    if (FAILED(hr)) { if (needUninit) CoUninitialize(); return false; }

    IShellDispatch* pShell = NULL;
    hr = CoCreateInstance(clsid, NULL, CLSCTX_INPROC_SERVER, IID_IShellDispatch, (void**)&pShell);
    if (FAILED(hr) || !pShell) { if (needUninit) CoUninitialize(); return false; }

    bool ok = false;
    Folder* pZip = NULL;
    Folder* pDest = NULL;
    FolderItems* pItems = NULL;
    do {
        VARIANT vZip; VariantInit(&vZip);
        vZip.vt = VT_BSTR; vZip.bstrVal = SysAllocString(zipPath.c_str());
        hr = pShell->NameSpace(vZip, &pZip);
        VariantClear(&vZip);
        if (FAILED(hr) || !pZip) break;

        VARIANT vDest; VariantInit(&vDest);
        vDest.vt = VT_BSTR; vDest.bstrVal = SysAllocString(absDest.c_str());
        hr = pShell->NameSpace(vDest, &pDest);
        VariantClear(&vDest);
        if (FAILED(hr) || !pDest) break;

        hr = pZip->Items(&pItems);
        if (FAILED(hr) || !pItems) break;

        VARIANT vItems; VariantInit(&vItems);
        vItems.vt = VT_DISPATCH; vItems.pdispVal = pItems;
        pItems->AddRef();   // 让 VARIANT 持有一份引用，VariantClear 才不会提前释放它
        VARIANT vOpt; VariantInit(&vOpt);
        vOpt.vt = VT_I4; vOpt.lVal = 0x14; // FOF_SILENT | FOF_NOCONFIRMATION | FOF_NOERRORUI
        hr = pDest->CopyHere(vItems, vOpt);
        VariantClear(&vItems);
        ok = SUCCEEDED(hr);
    } while (false);

    if (ok) {
        DWORD start = GetTickCount();
        int lastCount = -1, stable = 0;
        for (int i = 0; i < 600; ++i) {
            // CopyHere 是异步的，STA 线程必须继续派发消息，否则复制可能一直不推进
            { MSG m2; while (PeekMessageW(&m2, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m2); DispatchMessageW(&m2); } }
            Sleep(200);
            int cnt = ZipCountFilesRecursive(absDest);
            DWORD elapsed = GetTickCount() - start;
            if (cnt == lastCount) {
                // 至少观察 3 秒再判定“稳定”，避免大 ZIP 刚开始复制就被当成完成
                if (++stable >= 8 && elapsed > 3000) break;
            } else { stable = 0; lastCount = cnt; }
            if (elapsed > 120000) break;
        }
        // 一个文件都没有说明 CopyHere 实际没有完成/失败
        if (ZipCountFilesRecursive(absDest) <= 0) ok = false;
    }

    if (pItems) pItems->Release();
    if (pDest) pDest->Release();
    if (pZip) pZip->Release();
    pShell->Release();
    if (needUninit) CoUninitialize();
    return ok;
}

bool Zip_ExtractTo(const std::wstring& zipPath, const std::wstring& destDir, bool overwrite) {
    (void)overwrite;
    if (!FileExists(zipPath)) {
        LauncherLog_Error(L"ZIP 文件不存在: %ls", zipPath.c_str());
        return false;
    }
    EnsureFolder(destDir);

    if (System_IsWin10OrGreater()) {
        std::wstring cmd = L"tar -xf " + ZipQuoteArg(zipPath) + L" -C " + ZipQuoteArg(destDir);
        DWORD code = 1;
        if (ZipRunAndWait(cmd, 300000, code) && code == 0) {
            LauncherLog_Info(L"ZIP 解压完成 (tar): %ls", zipPath.c_str());
            return true;
        }
        LauncherLog_Warn(L"tar 解压失败，回退 Shell.Application: %ls", zipPath.c_str());
    }

    if (ZipExtractShell(zipPath, destDir)) {
        LauncherLog_Info(L"ZIP 解压完成 (Shell.Application): %ls", zipPath.c_str());
        return true;
    }
    LauncherLog_Error(L"ZIP 解压失败: %ls", zipPath.c_str());
    return false;
}
