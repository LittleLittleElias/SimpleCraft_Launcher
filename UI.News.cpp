// UI.News.cpp
// SimpleCraft Launcher 1.6.0.0 - UI 模块
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "UI.Internal.h"
#include <cstdio>
#include <algorithm>

std::vector<HomeNewsItem> g_News;
volatile LONG g_NewsState = 0;   // 0 未请求 / 1 加载中 / 2 已就绪 / 3 失败

DWORD WINAPI NewsFetchThread(LPVOID) {
    DownloaderThreadScope scope;
    std::string body;
    std::vector<HomeNewsItem> list;

    if (Downloader_HttpGet(L"https://launchercontent.mojang.com/v2/news.json", body) && !body.empty()) {
        mj::Value root;
        if (mj::Parse(body, root)) {
            const mj::Value* arr = root.find("entries");
            if (arr && arr->type == mj::Value::ARRAY) {
                for (size_t i = 0; i < arr->arr.size() && list.size() < NEWS_MAX; ++i) {
                    const mj::Value& e = arr->arr[i];
                    bool java = false;
                    const mj::Value* nt = e.find("newsType");
                    if (nt && nt->type == mj::Value::ARRAY)
                        for (size_t k = 0; k < nt->arr.size(); ++k)
                            if (nt->arr[k].type == mj::Value::STRING && nt->arr[k].str == "Java") { java = true; break; }
                    if (!java) continue;                       // 只取 Java 版资讯
                    HomeNewsItem n;
                    const mj::Value* t = e.find("title");
                    const mj::Value* d = e.find("date");
                    const mj::Value* l = e.find("readMoreLink");
                    if (t && t->type == mj::Value::STRING) n.title = U82W(t->str);
                    if (d && d->type == mj::Value::STRING) n.date  = U82W(d->str);
                    if (l && l->type == mj::Value::STRING) n.url   = U82W(l->str);
                    if (n.title.empty() || n.url.empty()) continue;
                    size_t ap = n.url.find(L"/article/");      // 换成中文站地址
                    if (ap != std::wstring::npos) {
                        std::wstring slug = n.url.substr(ap + 9);
                        size_t q = slug.find(L'?'); if (q != std::wstring::npos) slug.resize(q);
                        if (!slug.empty()) n.url = L"https://www.minecraft.net/zh-hans/article/" + slug;
                    }
                    list.push_back(n);
                }
            }
        }
    }

    std::sort(list.begin(), list.end(), [](const HomeNewsItem& a, const HomeNewsItem& b) { return a.date > b.date; });
    if (list.empty()) InterlockedExchange(&g_NewsState, 3);
    else { g_News.swap(list); InterlockedExchange(&g_NewsState, 2); }
    if (g_App.hMain && IsWindow(g_App.hMain)) PostMessageW(g_App.hMain, WM_APP_NEWS_READY, 0, 0);
    return 0;
}

void EnsureNewsLoaded() {
    if (g_Settings.homeNewsMode != 1) return;
    if (InterlockedCompareExchange(&g_NewsState, 1, 0) != 0) return;
    HANDLE h = CreateThread(NULL, 0, NewsFetchThread, NULL, 0, NULL);
    if (h) CloseHandle(h); else InterlockedExchange(&g_NewsState, 3);
}

// 更多 → 帮助：全部在浏览器打开（官方站点 / 社区站点）
