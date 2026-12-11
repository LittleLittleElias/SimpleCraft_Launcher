// UI.Download.cpp
// SimpleCraft Launcher 1.6.0.0 - UI 模块
#include "Launcher.Common.h"
#include "Check.Json.h"
#include "UI.Internal.h"
#include "Mod.Internal.h"
#include <cstdio>
#include <algorithm>

std::wstring WorldLabel(const std::wstring& path) {
    std::wstring label = FileNameOf(path);
    std::wstring marker = L"\\versions\\";
    size_t p = path.find(marker);
    if (p != std::wstring::npos) {
        size_t start = p + marker.size();
        size_t end = path.find(L'\\', start);
        if (end != std::wstring::npos) label += L"  [" + path.substr(start, end - start) + L"]";
    }
    return label;
}

void RefreshWorldCombo() {
    if (!g_UI.hComboWorld) return;
    SendMessageW(g_UI.hComboWorld, CB_RESETCONTENT, 0, 0);
    g_UI.worldDirs.clear();
    std::vector<std::wstring> worlds;
    ScanWorlds(worlds);
    if (g_Settings.versionIsolation == VIM_ALL && !g_Settings.selectedVersion.empty()) {
        std::wstring prefix = std::wstring(FOLDER_VERSIONS) + L"\\" + g_Settings.selectedVersion + L"\\saves\\";
        std::vector<std::wstring> filtered;
        for (size_t i = 0; i < worlds.size(); ++i)
            if (worlds[i].size() > prefix.size() && StrLower(worlds[i]).compare(0, StrLower(prefix).size(), StrLower(prefix)) == 0)
                filtered.push_back(worlds[i]);
        worlds.swap(filtered);
    }
    if (worlds.empty()) {
        SendMessageW(g_UI.hComboWorld, CB_ADDSTRING, 0, (LPARAM)L"无存档");
        SendMessageW(g_UI.hComboWorld, CB_SETCURSEL, 0, 0);
        g_UI.worldName.clear();
        return;
    }
    g_UI.worldDirs = worlds;
    int sel = 0;
    for (size_t i = 0; i < worlds.size(); ++i) {
        SendMessageW(g_UI.hComboWorld, CB_ADDSTRING, 0, (LPARAM)WorldLabel(worlds[i]).c_str());
        if (worlds[i] == g_UI.worldName) sel = (int)i;
    }
    SendMessageW(g_UI.hComboWorld, CB_SETCURSEL, sel, 0);
    g_UI.worldName = worlds[(size_t)sel];
}

void TriggerSearch(HWND hWnd, bool force) {
    if (!IsCommunityTab()) return;
    WCHAR q[128] = { 0 };
    GetWindowTextW(g_UI.hSearch, q, 127);
    std::wstring mcver = SelectedMcVersion();
    int kind = TabKind();
    std::wstring loader = DetectLoaderUI();

    std::wstring cachePath = SearchCachePathFor(g_Settings.modSource, q, mcver, loader, kind);

    // 1.6.2.2：启动预载/后台刷新正在跑同一份列表时，直接等它的结果
    if (!force && g_SearchBusy != 0) {
        std::wstring running;
        { ModLock lk; running = g_SearchBusyKey; }
        if (running == cachePath) {
            g_UI.searching = true;
            UpdateListHint(); FillVersionList();
            SetStatus(hWnd, L"正在加载…");
            InvalidateRect(hWnd, NULL, FALSE);
            return;
        }
    }

    // 1.6.2.2：本地缓存永久有效，先上榜；12 小时内不重复拉取
    if (!force) {
        std::vector<ModrinthProject> cached;
        if (!cachePath.empty() && ReadSearchCache(cachePath, cached) && !cached.empty()) {
            { ModLock lk; g_ModResults = cached; }
            Modrinth_GetSearchResults(ModList());
            g_UI.searching = false;
            UpdateListHint(); FillVersionList();
            SetStatus(hWnd, Format(L"共 %d 个结果", (int)cached.size()));
            InvalidateRect(hWnd, NULL, FALSE);
            long long age = SearchCacheAgeSeconds(cachePath);
            if (age >= 0 && age < 43200) return;
            force = true;   // 缓存较旧：界面先用缓存，后台刷新
        }
    }

    g_UI.searching = true;
    UpdateListHint(); FillVersionList();
    SetStatus(hWnd, L"正在加载…");
    Modrinth_SearchAsync(q, mcver, kind, loader, hWnd, force);
    InvalidateRect(hWnd, NULL, FALSE);
}

void RefreshDownloadTab(HWND hWnd) {
    BOOL showSearch = IsCommunityTab();
    BOOL showWorld = (g_UI.dlTab == DL_TAB_DATA);
    BOOL showVersionSearch = (g_UI.dlTab == DL_TAB_VANILLA);
    if (g_UI.hVersionSearch) ShowWindow(g_UI.hVersionSearch, showVersionSearch ? SW_SHOW : SW_HIDE);
    if (g_UI.hSearch)      ShowWindow(g_UI.hSearch, showSearch ? SW_SHOW : SW_HIDE);
    if (g_UI.hBtnSearch)   ShowWindow(g_UI.hBtnSearch, showSearch ? SW_SHOW : SW_HIDE);
    if (g_UI.hComboWorld)  ShowWindow(g_UI.hComboWorld, showWorld ? SW_SHOW : SW_HIDE);
    if (g_UI.hComboModSource) ShowWindow(g_UI.hComboModSource, (showSearch && !showWorld) ? SW_SHOW : SW_HIDE);
    UpdateListHint(); FillVersionList();
    InvalidateRect(hWnd, NULL, FALSE);
}

DetailInfo GetDetailInfo(int i) {
    DetailInfo info = { false, false, false, false, false, L"", L"" };
    const std::wstring& mc = g_UI.detailMcVersion;
    bool vanilla = Downloader_IsVersionDownloaded(mc);
    info.needVanilla = !vanilla;

    if (i == 0) {
        if (Downloader_HasFabricInstalled(mc)) { info.conflict = true; info.status = L"与 Fabric 冲突"; return info; }
        if (Downloader_HasForgeInstalled(mc)) { info.installed = true; info.status = L"已安装"; return info; }
        std::vector<ForgeEntry> list; Downloader_GetForgeListCopy(list);
        std::wstring ver;
        for (size_t k = 0; k < list.size(); ++k) if (list[k].mcid == mc && list[k].type == L"recommended") { ver = list[k].forgever; break; }
        if (ver.empty()) for (size_t k = 0; k < list.size(); ++k) if (list[k].mcid == mc) { ver = list[k].forgever; break; }
        if (ver.empty()) { info.loading = g_UI.forgeLoading; info.status = info.loading ? L"获取中..." : L"暂无可用版本"; return info; }
        info.canExpand = true; info.ver = ver;
        if (!vanilla) info.status = L"将先下载原版";
    } else if (i == 1) {
        if (Downloader_HasForgeInstalled(mc) || Downloader_HasFabricInstalled(mc)) { info.conflict = true; info.status = L"与 Forge/Fabric 冲突"; return info; }
        if (Downloader_HasNeoForgeInstalled(mc)) { info.installed = true; info.status = L"已安装"; return info; }
        std::vector<NeoForgeEntry> list; Downloader_GetNeoForgeListCopy(list);
        std::wstring ver;
        for (size_t k = 0; k < list.size(); ++k) if (list[k].mcid == mc) { ver = list[k].neover; break; }
        if (ver.empty()) { info.loading = g_UI.neoLoading; info.status = info.loading ? L"获取中..." : L"暂无可用版本"; return info; }
        info.canExpand = true; info.ver = ver;
        if (!vanilla) info.status = L"将先下载原版";
    } else if (i == 2) {
        if (Downloader_HasForgeInstalled(mc) || Downloader_HasNeoForgeInstalled(mc)) { info.conflict = true; info.status = L"与 Forge/NeoForge 冲突"; return info; }
        if (Downloader_HasFabricInstalled(mc)) { info.installed = true; info.status = L"已安装"; return info; }
        std::vector<FabricEntry> list; Downloader_GetFabricListCopy(list);
        std::wstring ver;
        for (size_t k = 0; k < list.size(); ++k) if (list[k].mcid == mc && list[k].stable) { ver = list[k].loaderver; break; }
        if (ver.empty()) for (size_t k = 0; k < list.size(); ++k) if (list[k].mcid == mc) { ver = list[k].loaderver; break; }
        if (ver.empty()) { info.loading = g_UI.fabricLoading; info.status = info.loading ? L"获取中..." : L"暂无可用版本"; return info; }
        info.canExpand = true; info.ver = ver;
        if (!vanilla) info.status = L"将先下载原版";
    } else {
        if (Downloader_HasOptiFineInstalled(mc)) { info.installed = true; info.status = L"已安装"; return info; }
        std::vector<OptiFineEntry> list; Downloader_GetOptiFineListCopy(list);
        std::wstring ver;
        for (size_t k = 0; k < list.size(); ++k) if (list[k].mcid == mc && list[k].type == L"release") { ver = list[k].ofver; break; }
        if (ver.empty()) for (size_t k = 0; k < list.size(); ++k) if (list[k].mcid == mc) { ver = list[k].ofver; break; }
        if (ver.empty()) { info.loading = g_UI.ofLoading; info.status = info.loading ? L"获取中..." : L"暂无可用版本"; return info; }
        info.canExpand = true; info.ver = ver;
        if (!vanilla) info.status = L"将先下载原版";
    }
    return info;
}

DetailRows ComputeDetailRows(int W) {
    DetailRows rows; int y = NAVBAR_HEIGHT + 80;
    for (int i = 0; i < 4; ++i) {
        rows.header[i] = { 40, y, W - 40, y + 50 }; rows.hasSub[i] = false; rows.sub[i] = { 0, 0, 0, 0 };
        y += 60;
        DetailInfo info = GetDetailInfo(i);
        if (g_UI.detailExpanded[i] && info.canExpand && !info.installed && !info.conflict) {
            rows.sub[i] = { 60, y, W - 60, y + 40 }; rows.hasSub[i] = true; y += 50;
        }
        y += 10;
    }
    return rows;
}

void OpenDetail(HWND hWnd, const std::wstring& id) {
    g_UI.detailMcVersion = id;
    for (int i = 0; i < 4; ++i) g_UI.detailExpanded[i] = false;
    g_UI.forgeLoading = g_UI.fabricLoading = g_UI.neoLoading = g_UI.ofLoading = true;
    SwitchPage(hWnd, PAGE_DETAIL);
    SetStatus(hWnd, Format(L"版本详情：%ls", id.c_str()));
    Downloader_FetchForgeListAsync(id); Downloader_FetchFabricListAsync(id);
    Downloader_FetchNeoForgeListAsync(id); Downloader_FetchOptiFineListAsync(id);
}

void PaintDownloadPage(HDC hdc, int W, int H) {
    int top = NAVBAR_HEIGHT;
    FillRectColor(hdc, Px4(0, top, 210, H), RGB(247, 248, 250));
    FillRectColor(hdc, Px4(210, top, 211, H), RGB(230, 230, 230));

    bool active = (g_UI.dlTab == DL_TAB_VANILLA);
    FillRectColor(hdc, Px(g_UI.rcDlTab[0]), active ? RGB(220, 234, 250) : RGB(247, 248, 250));
    RECT r0 = Px(g_UI.rcDlTab[0]); r0.left += S(15);
    DrawTextLine(hdc, L"原版游戏", r0, active ? RGB(30, 90, 160) : RGB(60, 60, 60), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    int groupY = top + 66;
    DrawTextLine(hdc, L"社区内容", Px4(28, groupY, 190, groupY + 22), RGB(160, 160, 160), g_UI.hFontSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    const WCHAR* labels[5] = { L"Mod", L"整合包", L"数据包", L"资源包", L"光影包" };
    for (int i = 0; i < 5; ++i) {
        int tab = DL_TAB_MOD + i; bool act = (g_UI.dlTab == tab);
        RECT r = Px(g_UI.rcDlTab[tab]); if (act) FillRectColor(hdc, r, RGB(220, 234, 250));
        r.left += S(15);
        DrawTextLine(hdc, labels[i], r, act ? RGB(30, 90, 160) : RGB(60, 60, 60), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    if (g_UI.dlTab == DL_TAB_DATA)
        DrawTextLine(hdc, L"安装到存档：", Px4(540, top + 22, 625, top + 48), RGB(80, 80, 80), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    std::wstring status = g_UI.status.empty() ? UI_GetStatus() : g_UI.status;
    DrawTextLine(hdc, status, Px4(220, H - 36, W - 330, H - 8), RGB(110, 110, 110), g_UI.hFontSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    std::wstring verText = g_Settings.selectedVersion.empty() ? L"未选择版本" : g_Settings.selectedVersion;
    DrawTextLine(hdc, verText, Px4(W - 320, H - 36, W - 30, H - 8), RGB(140, 140, 140), g_UI.hFontSmall, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

void PaintDetailPage(HDC hdc, int W) {
    int top = NAVBAR_HEIGHT;
    FillRectColor(hdc, Px4(0, top, W, top + 70), RGB(245, 248, 252));
    DrawTextLine(hdc, L"版本详情：" + g_UI.detailMcVersion, Px4(40, top + 15, W - 320, top + 55), RGB(40, 40, 40), g_UI.hFontTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    bool vanilla = Downloader_IsVersionDownloaded(g_UI.detailMcVersion);
    RECT dlBtn = Px(g_UI.rcDetailDownload);
    if (vanilla) {
        DrawRoundRectColor(hdc, dlBtn, RGB(250, 235, 235), RGB(230, 200, 200), 6);
        DrawTextLine(hdc, L"删除版本", dlBtn, RGB(190, 60, 60), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        COLORREF bg = g_UI.hovDetailDownload ? RGB(50, 120, 200) : RGB(70, 140, 220);
        DrawRoundRectColor(hdc, dlBtn, bg, bg, 6);
        DrawTextLine(hdc, L"下载", dlBtn, RGB(255, 255, 255), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    DrawRoundRectColor(hdc, Px(g_UI.rcDetailBack), RGB(220, 235, 250), RGB(180, 200, 220), 6);
    DrawTextLine(hdc, L"返回", Px(g_UI.rcDetailBack), RGB(50, 100, 180), g_UI.hFontBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    const WCHAR* names[4] = { L"Forge", L"NeoForge", L"Fabric", L"OptiFine" };
    DetailRows rows = ComputeDetailRows(W);

    for (int i = 0; i < 4; ++i) {
        RECT rHeader = Px(rows.header[i]);
        DrawRoundRectColor(hdc, rHeader, RGB(255, 255, 255), RGB(220, 220, 220), 8);
        DrawTextLine(hdc, names[i], Px4(rows.header[i].left + 20, rows.header[i].top, rows.header[i].right - 140, rows.header[i].bottom), RGB(40, 40, 40), g_UI.hFontBtn, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DetailInfo info = GetDetailInfo(i);
        std::wstring right; COLORREF color = RGB(150, 150, 150);
        if (info.installed) { right = info.status; color = RGB(60, 150, 80); }
        else if (info.conflict) { right = info.status; color = RGB(190, 110, 40); }
        else if (info.canExpand) { right = g_UI.detailExpanded[i] ? L"收起 v" : L"展开 >"; color = RGB(70, 120, 190); }
        else { right = info.status; color = RGB(150, 150, 150); }
        DrawTextLine(hdc, right, Px4(rows.header[i].right - 200, rows.header[i].top, rows.header[i].right - 20, rows.header[i].bottom), color, g_UI.hFontUI, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        if (rows.hasSub[i]) {
            RECT rSub = Px(rows.sub[i]);
            FillRectColor(hdc, rSub, RGB(245, 248, 252));
            const WCHAR* label = (i == 0) ? L"Forge" : (i == 1) ? L"NeoForge" : (i == 2) ? L"Fabric" : L"OptiFine";
            std::wstring text = Format(L"安装 %ls %ls", label, info.ver.c_str());
            DrawTextLine(hdc, text, Px4(rows.sub[i].left + 16, rows.sub[i].top, rows.sub[i].right - 16, rows.sub[i].bottom), RGB(50, 100, 170), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }
}

void DrawListItem(HWND hWnd, LPDRAWITEMSTRUCT dis) {
    (void)hWnd;
    if (dis->hwndItem != g_UI.hVersionList) return;
    HDC hdc = dis->hDC; RECT rc = dis->rcItem;
    int idx = (int)dis->itemData;

    if (idx < 0) {
        FillRectColor(hdc, rc, RGB(255, 255, 255));
        RECT rt = rc; rt.left += S(16); rt.right -= S(16);
        DrawTextLine(hdc, g_UI.listHint, rt, RGB(150, 150, 150), g_UI.hFontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }

    FillRectColor(hdc, rc, (dis->itemState & ODS_SELECTED) ? RGB(228, 240, 252) : RGB(255, 255, 255));
    RECT lineRc = { rc.left + S(8), rc.bottom - S(1), rc.right - S(8), rc.bottom };
    FillRectColor(hdc, lineRc, RGB(235, 235, 235));
    SetBkMode(hdc, TRANSPARENT);

    std::wstring name, sub, tag; COLORREF tagColor = RGB(90, 160, 90); bool isCurrent = false;

    if (g_UI.curPage == PAGE_VERSION_SETTINGS && g_UI.versionSetTab == 1) {
        std::wstring filter = StrLower(g_UI.versionModFilter);
        std::vector<std::wstring> shown;
        for (size_t i = 0; i < g_UI.versionMods.size(); ++i)
            if (filter.empty() || StrLower(g_UI.versionMods[i]).find(filter) != std::wstring::npos)
                shown.push_back(g_UI.versionMods[i]);
        if (idx < 0 || idx >= (int)shown.size()) return;
        name = shown[idx];
        sub = FormatSize(FileSizeOf(ActiveGameRootUI() + L"\\mods\\" + name));
        tag = L"删除";
    } else if (g_UI.curPage == PAGE_VERSION_SELECT) {
        if (idx < 0 || idx >= (int)g_UI.verList.size()) return;
        const std::wstring& v = g_UI.verList[idx];
        name = v; isCurrent = (!g_Settings.selectedVersion.empty() && v == g_Settings.selectedVersion);
        tag = Format(L"Java %d", Java_RequiredMajor(v));
    } else if (g_UI.dlTab == DL_TAB_VANILLA) {
        const McVersion* vp = VersionFilteredAt(idx);
        if (!vp) return;
        const McVersion& v = *vp;
        name = v.id; tag = (v.type == L"release") ? L"正式版" : (v.type == L"snapshot") ? L"快照" : v.type;
        sub = v.releaseTime.size() >= 10 ? v.releaseTime.substr(0, 10) : v.releaseTime;
    } else {
        if (idx < 0 || idx >= (int)ModList().size()) return;
        const ModrinthProject& m = ModList()[idx];
        name = m.title.empty() ? m.slug : m.title;
        sub = m.description;
        if (!m.categories.empty()) sub += L"  [" + m.categories + L"]";
        tag = Format(L"%d 次下载", m.downloads);
    }

    int left = (int)lround((double)rc.left / (double)g_scale), right = (int)lround((double)rc.right / (double)g_scale), top = (int)lround((double)rc.top / (double)g_scale);

    if (g_UI.curPage == PAGE_VERSION_SETTINGS && g_UI.versionSetTab == 1) {
        RECT del = { rc.left + S(10), rc.top + S(8), rc.left + S(74), rc.bottom - S(8) };
        DrawRoundRectColor(hdc, del, RGB(250, 235, 235), RGB(230, 200, 200), 5);
        DrawTextLine(hdc, L"删除", del, RGB(185, 60, 60), g_UI.hFontSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextLine(hdc, name, Px4(left + 86, top + 5, right - 16, top + 25), RGB(35, 35, 35), g_UI.hFontUI, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawTextLine(hdc, sub, Px4(left + 86, top + 25, right - 16, top + 43), RGB(125, 125, 125), g_UI.hFontSmall, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }

    DrawTextLine(hdc, name, Px4(left + 16, top + 6, right - 16, top + 26), RGB(35, 35, 35), g_UI.hFontUI, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    DrawTextLine(hdc, sub, Px4(left + 16, top + 28, right - 16, top + 44), RGB(120, 120, 120), g_UI.hFontSmall, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    DrawTextLine(hdc, tag, Px4(left + 16, top + 42, right - 16, top + 57), isCurrent ? RGB(60, 150, 60) : tagColor, g_UI.hFontSmall, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
}

void ToggleDetailInstall(HWND hWnd, int index) {
    DetailInfo info = GetDetailInfo(index);
    if (!info.canExpand || info.installed || info.conflict || info.ver.empty()) return;
    int loaderType = index == 0 ? PL_FORGE : index == 1 ? PL_NEOFORGE : index == 2 ? PL_FABRIC : PL_OPTIFINE;
    if (!Downloader_IsVersionDownloaded(g_UI.detailMcVersion)) {
        g_UI.pendingLoaderType = loaderType;
        g_UI.pendingLoaderMc = g_UI.detailMcVersion;
        g_UI.pendingLoaderVer = info.ver;
        g_UI.downloadingVersionId = g_UI.detailMcVersion;
        std::wstring url;
        for (size_t i = 0; i < g_UiVersions.size(); ++i) if (g_UiVersions[i].id == g_UI.detailMcVersion) { url = g_UiVersions[i].url; break; }
        StartTask(hWnd, g_UI.detailMcVersion, url, FALSE, PAGE_LAUNCH);
        return;
    }
    StartLoaderInstall(hWnd, loaderType, g_UI.detailMcVersion, info.ver);
}

// ===========================================================================
// 搜索框子类化、设置同步、启动点击
// ===========================================================================
WNDPROC g_searchOldProc = NULL;
LRESULT CALLBACK SearchEditProc(HWND hWnd, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_KEYDOWN && w == VK_RETURN) { PostMessageW(GetParent(hWnd), WM_COMMAND, MAKEWPARAM(402, BN_CLICKED), 0); return 0; }
    if (m == WM_CHAR && w == VK_RETURN) return 0;
    return CallWindowProcW(g_searchOldProc, hWnd, m, w, l);
}

std::wstring TrimStr(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t"); if (a == std::wstring::npos) return L"";
    size_t b = s.find_last_not_of(L" \t"); return s.substr(a, b - a + 1);
}
