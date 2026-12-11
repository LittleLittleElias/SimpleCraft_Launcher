// Download.Internal.h
// SimpleCraft Launcher 1.6.0.0 - 下载模块内部共享声明
#pragma once
#include "Launcher.Common.h"
#include "Check.Json.h"
#include <winhttp.h>

// 一个待下载文件
struct DlTask {
    std::wstring url;
    std::wstring path;
    std::wstring sha1;
    long long    size;
    DlTask() : size(-1) {}
};

// WinHTTP 请求句柄（连接随请求关闭，连接池由 WinHTTP 自己维护）
struct HttpHandle {
    HINTERNET conn;
    HINTERNET req;
    HttpHandle() : conn(NULL), req(NULL) {}
    ~HttpHandle() { if (req) WinHttpCloseHandle(req); }
};

extern CRITICAL_SECTION g_dlCs;
extern INIT_ONCE        g_dlCsOnce;
struct DlLock {
    DlLock();
    ~DlLock();
};

void         SetLastErrorMsg(const std::wstring& msg);
std::wstring Sha1OfBytes(const void* data, size_t len);
bool         Sha1OfFile(const std::wstring& path, std::wstring& out);
bool         SameHash(const std::wstring& a, const std::wstring& b);

bool OpenRequest(const std::wstring& rawUrl, HttpHandle& h, std::wstring& err);
bool SendRequest(HttpHandle& h, const std::wstring& extraHeaders, DWORD& status, std::wstring& err);
bool GetTextOnce(const std::wstring& url, std::string& body, std::wstring& err);
std::wstring QuoteArg(const std::wstring& s);
void DropCachedConnection();

bool DownloadOnce(const std::wstring& url, const std::wstring& file,
                  int pctStart, int pctEnd,
                  const std::wstring& sha1, long long expectedSize,
                  std::wstring& err);
bool DownloadWithRetry(const std::wstring& url, const std::wstring& file,
                       int pctStart, int pctEnd,
                       const std::wstring& sha1, long long expectedSize);

bool IsValidJsonContent(const std::string& body);
bool WriteTextFileAtomic(const std::wstring& path, const std::string& body);

bool EnsureJsonFile(const std::wstring& jsonFile, const std::wstring& fallbackUrl,
                    const std::wstring& sha1, long long size);
void AddTask(std::vector<DlTask>& tasks, const std::wstring& url, const std::wstring& path,
             const std::wstring& sha1, long long size);
// 1.6.3.0：删除一个目标文件的所有临时分片（.part、.part.N、.part.meta）。
void Downloader_CleanupPartial(const std::wstring& file);
void MergeLibraries(mj::Value& root, const mj::Value* parentLibs);
std::wstring NativesKey(const mj::Value& lib, const mj::Value& classifiers);
bool VersionJsonUsable(const mj::Value& root, const std::wstring& id);
bool LoadVersionJsonMerged(const std::wstring& id, mj::Value& root);
int  RunParallelDownloads(std::vector<DlTask>& jobs, int pctStart, int pctEnd, const WCHAR* label);
