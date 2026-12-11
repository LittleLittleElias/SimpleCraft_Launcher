// Skin.Apply.cpp
// SimpleCraft Launcher 1.6.2.5 - 自定义皮肤（文件校验 / 列表 / 资源包 / 1.6 以前替换游戏贴图）
#include "Launcher.Common.h"
#include <cstdio>
#include <algorithm>
#include <objidl.h>
#include <gdiplus.h>

std::wstring g_SkinExtraJar;

// ---------------------------------------------------------------------------
// 皮肤文件：launcher\skins\<名字>.png
// ---------------------------------------------------------------------------
std::wstring Skin_PathOf(const std::wstring& name) {
    return AbsPath(std::wstring(FOLDER_SKINS) + L"\\" + name + L".png");
}

bool Skin_ScanList(std::vector<std::wstring>& out) {
    out.clear();
    std::wstring dir = AbsPath(std::wstring(FOLDER_SKINS));
    if (!DirExists(dir)) return true;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.png").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return true;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring file = fd.cFileName;
        size_t dot = file.find_last_of(L'.');
        std::wstring name = (dot == std::wstring::npos) ? file : file.substr(0, dot);
        if (!name.empty()) out.push_back(name);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b) {
        return StrLower(a) < StrLower(b);
    });
    return true;
}

// 只读 PNG 头：签名 + IHDR 里的宽高（不做完整解码）
static bool Skin_ReadPngSize(const std::wstring& path, int& w, int& hgt) {
    w = 0; hgt = 0;
    FILE* fp = _wfopen(path.c_str(), L"rb");
    if (!fp) return false;
    unsigned char head[26] = { 0 };
    size_t got = fread(head, 1, 26, fp);
    fclose(fp);
    if (got < 26) return false;
    static const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    for (int i = 0; i < 8; ++i) if (head[i] != sig[i]) return false;
    if (!(head[8] == 0 && head[9] == 0 && head[10] == 0 && head[11] == 13)) return false;
    if (!(head[12] == 'I' && head[13] == 'H' && head[14] == 'D' && head[15] == 'R')) return false;
    unsigned int uw = 0, uh = 0;
    for (int i = 0; i < 4; ++i) uw = (uw << 8) | head[16 + i];
    for (int i = 0; i < 4; ++i) uh = (uh << 8) | head[20 + i];
    if (uw == 0 || uh == 0 || uw > 4096 || uh > 4096) return false;
    w = (int)uw; hgt = (int)uh;
    return true;
}

// 128×128 高清皮肤在原生游戏里会按 64×64 的 UV 采样（只显示左上四分之一），
// 这里先用 GDI+ 缩到 64×64 再打进资源包。
static bool Skin_ResizeTo64(const std::wstring& srcPath, std::string& outPng) {
    outPng.clear();
    Gdiplus::GdiplusStartupInput gsi;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &gsi, NULL) != Gdiplus::Ok) return false;
    bool ok = false;
    {
        Gdiplus::Bitmap src(srcPath.c_str());
        if (src.GetLastStatus() == Gdiplus::Ok && src.GetWidth() == 128 && src.GetHeight() == 128) {
            Gdiplus::Bitmap dst(64, 64, PixelFormat32bppARGB);
            if (dst.GetLastStatus() == Gdiplus::Ok) {
                Gdiplus::Graphics g(&dst);
                g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
                if (g.DrawImage(&src, 0, 0, 64, 64) == Gdiplus::Ok) {
                    CLSID pngClsid;
                    if (SUCCEEDED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &pngClsid))) {
                        std::wstring tmpDir = AbsPath(std::wstring(FOLDER_CACHE));
                        EnsureFolder(tmpDir);
                        std::wstring tmp = tmpDir + L"\\skin_resize.png";
                        DeleteFileW(tmp.c_str());
                        if (dst.Save(tmp.c_str(), &pngClsid, NULL) == Gdiplus::Ok) {
                            FILE* fp = _wfopen(tmp.c_str(), L"rb");
                            if (fp) {
                                _fseeki64(fp, 0, SEEK_END);
                                long long sz = _ftelli64(fp);
                                _fseeki64(fp, 0, SEEK_SET);
                                if (sz > 0) {
                                    outPng.resize((size_t)sz);
                                    if (fread(&outPng[0], 1, (size_t)sz, fp) == (size_t)sz) ok = true;
                                }
                                fclose(fp);
                            }
                            DeleteFileW(tmp.c_str());
                        }
                    }
                }
            }
        }
    }
    Gdiplus::GdiplusShutdown(token);
    return ok;
}

static std::wstring Skin_SanitizeName(const std::wstring& raw) {
    std::wstring out;
    for (size_t i = 0; i < raw.size() && out.size() < 32; ++i) {
        WCHAR c = raw[i];
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' ||
            c == L'"' || c == L'<' || c == L'>' || c == L'|' || c < 32) out += L'_';
        else out += c;
    }
    while (!out.empty() && out.back() == L' ') out.pop_back();
    while (!out.empty() && out.front() == L' ') out.erase(out.begin());
    return out;
}

bool Skin_Import(const std::wstring& srcFile, std::wstring& outName, std::wstring& err) {
    int w = 0, h = 0;
    if (!Skin_ReadPngSize(srcFile, w, h)) { err = L"这个文件不是有效的 PNG 图片。"; return false; }
    bool modern = (w == 64 && h == 64);
    bool hd     = (w == 128 && h == 128);
    bool legacy = (w == 64 && h == 32);
    if (!modern && !hd && !legacy) {
        err = Format(L"图片尺寸 %d×%d 不是 Minecraft 皮肤（需要 64×64、128×128 或 64×32）。", w, h);
        return false;
    }
    // 1.6.2.5：64×32 是 1.6 以前版本的皮肤尺寸，以前直接拒绝，导致老版本玩家根本无法导入。
    // 现代版本用的时候会自动补成 64×64。
    std::wstring name = Skin_SanitizeName(FileNameOf(srcFile).substr(0, FileNameOf(srcFile).find_last_of(L'.')));
    if (name.empty()) { err = L"无法从文件名得到皮肤名称。"; return false; }

    if (!EnsureFolder(AbsPath(std::wstring(FOLDER_SKINS)))) {
        err = L"无法创建皮肤目录。";
        return false;
    }
    std::wstring dest = Skin_PathOf(name);
    if (!CopyFileW(srcFile.c_str(), dest.c_str(), FALSE)) {
        err = Format(L"复制皮肤文件失败（错误码 %u）。", (unsigned int)GetLastError());
        return false;
    }
    outName = name;
    return true;
}

// ---------------------------------------------------------------------------
// 最小 ZIP 写入（store 方式，不压缩；Java 的 ZipFile 可以直接读）
// ---------------------------------------------------------------------------
struct ZipItem { std::string name, data; };

static unsigned int Crc32Of(const unsigned char* data, size_t len) {
    unsigned int crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (unsigned int)(0 - (int)(crc & 1u)));
    }
    return crc ^ 0xFFFFFFFFu;
}

static void ZipPut16(std::string& out, unsigned int v) {
    out += (char)(v & 0xFF); out += (char)((v >> 8) & 0xFF);
}
static void ZipPut32(std::string& out, unsigned int v) {
    for (int i = 0; i < 4; ++i) out += (char)((v >> (8 * i)) & 0xFF);
}

static bool Skin_WriteStoreZip(const std::wstring& path, std::vector<ZipItem>& items) {
    FILE* fp = _wfopen(path.c_str(), L"wb");
    if (!fp) return false;
    const unsigned int dosTime = 0;
    const unsigned int dosDate = ((2026 - 1980) << 9) | (1 << 5) | 1;   // 2026-01-01
    std::string central;
    unsigned int offset = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        const std::string& name = items[i].name;
        const std::string& data = items[i].data;
        unsigned int crc = Crc32Of((const unsigned char*)data.data(), data.size());
        unsigned int nlen = (unsigned int)name.size();
        std::string local;
        ZipPut32(local, 0x04034b50u);
        ZipPut16(local, 20); ZipPut16(local, 0x0800);   // 名称按 UTF-8
        ZipPut16(local, 0);                              // store
        ZipPut16(local, dosTime); ZipPut16(local, dosDate);
        ZipPut32(local, crc);
        ZipPut32(local, (unsigned int)data.size());
        ZipPut32(local, (unsigned int)data.size());
        ZipPut16(local, nlen); ZipPut16(local, 0);
        local += name;
        if (!data.empty()) local += data;
        if (fwrite(local.data(), 1, local.size(), fp) != local.size()) { fclose(fp); return false; }

        ZipPut32(central, 0x02014b50u);
        ZipPut16(central, 20); ZipPut16(central, 20);
        ZipPut16(central, 0x0800); ZipPut16(central, 0);
        ZipPut16(central, dosTime); ZipPut16(central, dosDate);
        ZipPut32(central, crc);
        ZipPut32(central, (unsigned int)data.size());
        ZipPut32(central, (unsigned int)data.size());
        ZipPut16(central, nlen); ZipPut16(central, 0); ZipPut16(central, 0);
        ZipPut16(central, 0); ZipPut16(central, 0);
        ZipPut32(central, 0);
        ZipPut32(central, offset);
        central += name;
        offset += (unsigned int)local.size();
    }
    unsigned int cdSize = (unsigned int)central.size();
    std::string eocd;
    ZipPut32(eocd, 0x06054b50u);
    ZipPut16(eocd, 0); ZipPut16(eocd, 0);
    ZipPut16(eocd, (unsigned int)items.size()); ZipPut16(eocd, (unsigned int)items.size());
    ZipPut32(eocd, cdSize);
    ZipPut32(eocd, offset);
    ZipPut16(eocd, 0);
    fwrite(central.data(), 1, central.size(), fp);
    fwrite(eocd.data(), 1, eocd.size(), fp);
    fclose(fp);
    return true;
}

// ---------------------------------------------------------------------------
// options.txt：把资源包塞进 resourcePacks，或从中移除
// ---------------------------------------------------------------------------
static bool WriteTextFileUtf8(const std::wstring& path, const std::wstring& text) {
    FILE* fp = _wfopen(path.c_str(), L"wb");
    if (!fp) return false;
    std::string u = W2U8(text);
    if (!u.empty() && fwrite(u.data(), 1, u.size(), fp) != u.size()) { fclose(fp); return false; }
    fclose(fp);
    return true;
}

// 从 "a","b","c" 这样的数组文本里删掉一项（含相邻逗号）
static void Options_EraseToken(std::wstring& arr, const std::wstring& tok) {
    size_t pos = arr.find(tok);
    while (pos != std::wstring::npos) {
        size_t s = pos, e = pos + tok.size();
        if (e < arr.size() && arr[e] == L',') ++e;
        else if (s > 0 && arr[s - 1] == L',') --s;
        arr.erase(s, e - s);
        pos = arr.find(tok);
    }
}

// 在 "a","b" 这样的数组文本里补一项
static void Options_AddToken(std::wstring& arr, const std::wstring& tok) {
    if (arr.find(tok) != std::wstring::npos) return;
    size_t b = arr.find_first_not_of(L" \t\r\n");
    size_t e = arr.find_last_not_of(L" \t\r\n");
    std::wstring trimmed = (b == std::wstring::npos) ? std::wstring() : arr.substr(b, e - b + 1);
    arr = trimmed.empty() ? tok : (trimmed + L"," + tok);
}

// options.txt 里资源包条目的两种写法：1.13 起是 "file/文件名"，1.6~1.12 只有 "文件名"。
// names 里的文件名都会先按两种写法清掉（resourcePacks 与 incompatibleResourcePacks），
// 需要启用时再把 current 用对应写法追加到末尾。
static bool Options_TogglePack(const std::wstring& gameDir, bool enable, bool filePrefix,
                               const std::wstring& current,
                               const std::vector<std::wstring>& names) {
    std::wstring optPath = gameDir + L"\\options.txt";
    std::wstring content = ReadFileUtf8W(optPath);
    auto tokOf = [](const std::wstring& n, bool withFile) {
        return L"\"" + (withFile ? std::wstring(L"file/") : std::wstring()) + n + L"\"";
    };
    std::vector<std::wstring> toks;
    for (size_t i = 0; i < names.size(); ++i) {
        if (names[i].empty()) continue;
        toks.push_back(tokOf(names[i], true));
        toks.push_back(tokOf(names[i], false));
    }
    const std::wstring tok = tokOf(current, filePrefix);
    bool dirty = false;

    // 旧版本可能因为格式不符把包记进 incompatibleResourcePacks，不清掉会被每次启动踢出去
    {
        const std::wstring bad = L"incompatibleResourcePacks:";
        size_t kp = content.find(bad);
        if (kp != std::wstring::npos) {
            size_t lb = content.find(L'[', kp);
            size_t rb = (lb == std::wstring::npos) ? std::wstring::npos : content.find(L']', lb);
            if (lb != std::wstring::npos && rb != std::wstring::npos) {
                std::wstring arr = content.substr(lb + 1, rb - lb - 1);
                std::wstring old = arr;
                for (size_t i = 0; i < toks.size(); ++i) Options_EraseToken(arr, toks[i]);
                if (arr != old) { content = content.substr(0, lb + 1) + arr + content.substr(rb); dirty = true; }
            }
        }
    }

    const std::wstring key = L"resourcePacks:";
    size_t kp = content.find(key);
    if (kp == std::wstring::npos) {
        if (!enable) return dirty ? WriteTextFileUtf8(optPath, content) : true;
        if (!content.empty() && content.back() != L'\n') content += L'\n';
        content += key + L"[\"vanilla\"," + tok + L"]\n";
        return WriteTextFileUtf8(optPath, content);
    }
    size_t lb = content.find(L'[', kp);
    if (lb == std::wstring::npos) return false;
    size_t rb = content.find(L']', lb);
    if (rb == std::wstring::npos) return false;

    std::wstring arr = content.substr(lb + 1, rb - lb - 1);
    bool changed = false;
    {
        std::wstring before = arr;
        for (size_t i = 0; i < toks.size(); ++i) Options_EraseToken(arr, toks[i]);
        if (arr != before) changed = true;
    }
    if (enable) {
        Options_AddToken(arr, tok);
        changed = true;
        if (arr.find(L"\"vanilla\"") == std::wstring::npos) {
            arr = arr.empty() ? std::wstring(L"\"vanilla\"") : (std::wstring(L"\"vanilla\",") + arr);
            changed = true;
        }
    }
    if (!changed && !dirty) return true;
    content = content.substr(0, lb + 1) + arr + content.substr(rb);
    return WriteTextFileUtf8(optPath, content);
}

// ---------------------------------------------------------------------------
// 资源包 pack_format（按 MC 版本粗略映射，新版再加 supported_formats 兜底）
// ---------------------------------------------------------------------------
static int Skin_PackFormat(const std::wstring& mcver) {
    int a = 1, b = 0, c = 0;
    swscanf(mcver.c_str(), L"%d.%d.%d", &a, &b, &c);
    if (a >= 26) return 97;          // 2026 起的年份版本号，兼容性由 min/max_format 兜底
    if (a != 1) return 55;
    if (b <= 8)  return 1;
    if (b <= 10) return 2;
    if (b <= 12) return 3;
    if (b <= 14) return 4;
    if (b == 15) return 5;
    if (b == 16) return c >= 2 ? 6 : 5;
    if (b == 17) return 7;
    if (b == 18) return 8;
    if (b == 19) return c >= 4 ? 13 : (c == 3 ? 12 : 9);
    if (b == 20) return c >= 5 ? 32 : (c >= 3 ? 22 : (c == 2 ? 18 : 15));
    if (b == 21) {
        if (c >= 9) return 69;
        if (c >= 7) return 64;
        if (c == 6) return 63;
        if (c == 5) return 55;
        if (c == 4) return 46;
        if (c >= 2) return 42;
        return 34;
    }
    return 55;
}

static bool ReadWholeFile(const std::wstring& path, std::string& out) {
    out.clear();
    FILE* fp = _wfopen(path.c_str(), L"rb");
    if (!fp) return false;
    _fseeki64(fp, 0, SEEK_END);
    long long sz = _ftelli64(fp);
    _fseeki64(fp, 0, SEEK_SET);
    if (sz < 0) { fclose(fp); return false; }
    out.resize((size_t)sz);
    size_t got = sz > 0 ? fread(&out[0], 1, (size_t)sz, fp) : 0;
    fclose(fp);
    out.resize(got);
    return true;
}

// 版本号：用于判断资源包路径和 options.txt 的写法
struct SkinVer { int major, minor, patch; };
static std::wstring Skin_SnapshotVerText(const std::wstring& id) {
    // 1.6 快照（13w16a 起）没有 "1.6.x" 字样，ExtractMcVersion 返回空，
    // 旧逻辑按 1.0 处理，结果走“覆盖 jar”，资源包皮肤完全不生效。
    for (size_t i = 0; i + 4 < id.size(); ++i) {
        if (!iswdigit(id[i]) || !iswdigit(id[i + 1]) || id[i + 2] != L'w' ||
            !iswdigit(id[i + 3]) || !iswdigit(id[i + 4])) continue;
        int year = (id[i] - L'0') * 10 + (id[i + 1] - L'0');
        int week = (id[i + 3] - L'0') * 10 + (id[i + 4] - L'0');
        if (year == 13 && week >= 16) return L"1.6.2";
        if (year >= 14) return L"1.8";
    }
    return std::wstring();
}

static SkinVer Skin_ParseVer(const std::wstring& v) {
    SkinVer r; r.major = 1; r.minor = 0; r.patch = 0;
    int a = 1, b = 0, c = 0;
    if (swscanf(v.c_str(), L"%d.%d.%d", &a, &b, &c) >= 1) { r.major = a; r.minor = b; r.patch = c; }
    return r;
}

// ---------------------------------------------------------------------------
// 1.6.2.5：1.6 以前的版本没有资源包机制。
// 皮肤贴图直接放在游戏 jar 里：Beta / Alpha / 1.0~1.5 是 mob/char.png，Classic 是 char.png。
// 做法是按 jar 原有中央目录重写 zip（其它条目按原压缩字节搬运），只替换这一个条目；
// 首次修改前把整个 jar 备份到 cache\skin_jar，关闭皮肤时还原。
// ---------------------------------------------------------------------------

// 把 GDI+ 位图存成 PNG 字节（中间文件放缓存目录）
static bool Skin_SaveBitmapPng(Gdiplus::Bitmap& bmp, std::string& outPng) {
    outPng.clear();
    CLSID pngClsid;
    if (FAILED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &pngClsid))) return false;
    std::wstring tmpDir = AbsPath(std::wstring(FOLDER_CACHE));
    EnsureFolder(tmpDir);
    std::wstring tmp = tmpDir + L"\\skin_oldver.png";
    DeleteFileW(tmp.c_str());
    if (bmp.Save(tmp.c_str(), &pngClsid, NULL) != Gdiplus::Ok) return false;
    bool ok = ReadWholeFile(tmp, outPng) && !outPng.empty();
    DeleteFileW(tmp.c_str());
    return ok;
}

// 64×64 / 128×128 皮肤裁成老版本要的 64×32（128 的先缩一半）
static bool Skin_CropTo64x32(const std::wstring& srcPath, std::string& outPng) {
    outPng.clear();
    Gdiplus::GdiplusStartupInput gsi;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &gsi, NULL) != Gdiplus::Ok) return false;
    bool ok = false;
    {
        Gdiplus::Bitmap src(srcPath.c_str());
        if (src.GetLastStatus() == Gdiplus::Ok) {
            int sw = (int)src.GetWidth(), sh = (int)src.GetHeight();
            Gdiplus::Bitmap dst(64, 32, PixelFormat32bppARGB);
            if (dst.GetLastStatus() == Gdiplus::Ok && sw > 0 && sh >= 2) {
                Gdiplus::Graphics g(&dst);
                g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
                // 只取上半部分：64×64 取 64×32，128×128 取 128×64，缩到 64×32
                if (g.DrawImage(&src, Gdiplus::Rect(0, 0, 64, 32), 0, 0, sw, sh / 2, Gdiplus::UnitPixel) == Gdiplus::Ok)
                    ok = Skin_SaveBitmapPng(dst, outPng);
            }
        }
    }
    Gdiplus::GdiplusShutdown(token);
    return ok;
}

// 64×32 旧版皮肤补成现代 64×64：上半部分原样复制，左臂/左腿按右臂/右腿镜像补出来
static bool Skin_LegacyToModern(const std::wstring& srcPath, std::string& outPng) {
    outPng.clear();
    Gdiplus::GdiplusStartupInput gsi;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &gsi, NULL) != Gdiplus::Ok) return false;
    bool ok = false;
    {
        Gdiplus::Bitmap src0(srcPath.c_str());
        Gdiplus::Bitmap src(64, 32, PixelFormat32bppARGB);
        Gdiplus::Bitmap dst(64, 64, PixelFormat32bppARGB);
        if (src0.GetLastStatus() == Gdiplus::Ok && src.GetLastStatus() == Gdiplus::Ok &&
            dst.GetLastStatus() == Gdiplus::Ok) {
            {
                Gdiplus::Graphics gs(&src);
                gs.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
                gs.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                gs.DrawImage(&src0, 0, 0, 64, 32);
            }
            Gdiplus::Rect rs(0, 0, 64, 32), rd(0, 0, 64, 64);
            Gdiplus::BitmapData sd, dd;
            if (src.LockBits(&rs, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &sd) == Gdiplus::Ok) {
                if (dst.LockBits(&rd, Gdiplus::ImageLockModeWrite, PixelFormat32bppARGB, &dd) == Gdiplus::Ok) {
                    BYTE* sp = (BYTE*)sd.Scan0;
                    BYTE* dp = (BYTE*)dd.Scan0;
                    for (int y = 0; y < 32; ++y)
                        memcpy(dp + (size_t)y * dd.Stride, sp + (size_t)y * sd.Stride, 64 * 4);
                    for (int y = 32; y < 64; ++y)
                        memset(dp + (size_t)y * dd.Stride, 0, 64 * 4);
                    // 左臂：右臂 (40,16)-(56,32) 水平镜像到 (32,48)-(48,64)
                    // 左腿：右腿 (0,16)-(16,32) 水平镜像到 (16,48)-(32,64)
                    for (int y = 0; y < 16; ++y) {
                        for (int x = 0; x < 16; ++x) {
                            *(unsigned int*)(dp + (size_t)(48 + y) * dd.Stride + (47 - x) * 4) =
                                *(unsigned int*)(sp + (size_t)(16 + y) * sd.Stride + (40 + x) * 4);
                            *(unsigned int*)(dp + (size_t)(48 + y) * dd.Stride + (31 - x) * 4) =
                                *(unsigned int*)(sp + (size_t)(16 + y) * sd.Stride + (0 + x) * 4);
                        }
                    }
                    dst.UnlockBits(&dd);
                    ok = Skin_SaveBitmapPng(dst, outPng);
                }
                src.UnlockBits(&sd);
            }
        }
    }
    Gdiplus::GdiplusShutdown(token);
    return ok;
}

// 旧版本皮肤：不去改游戏 jar（不动用户文件，换皮肤/关皮肤都不留残留），
// 而是生成一个只含 mob/char.png 和 char.png 的小 jar，启动时插到 -cp 里、
// 排在 client.jar 前面，游戏通过 Class.getResourceAsStream 取贴图时就会优先读到这里。
static std::wstring Skin_OldJarPath(const std::wstring& versionId) {
    return AbsPath(std::wstring(FOLDER_CACHE)) + L"\\skin_jar\\" + Skin_SanitizeName(versionId) + L"_skin.jar";
}

static void Skin_RemoveOldJar(const std::wstring& versionId) {
    DeleteFileW(Skin_OldJarPath(versionId).c_str());
}

static bool Skin_ApplyOldSkin(const std::wstring& clientJar, const std::wstring& versionId,
                              const std::wstring& skinPath, std::wstring& info) {
    if (clientJar.empty() || !FileExists(clientJar)) {
        info = L"找不到 " + versionId + L".jar，无法应用旧版本皮肤";
        return false;
    }
    int w = 0, h = 0;
    if (!Skin_ReadPngSize(skinPath, w, h)) { info = L"皮肤文件读取失败"; return false; }
    std::string png;
    if (w == 64 && h == 32) {
        if (!ReadWholeFile(skinPath, png) || png.empty()) { info = L"皮肤文件读取失败"; return false; }
    } else if (!Skin_CropTo64x32(skinPath, png)) {
        info = L"皮肤图片处理失败";
        return false;
    }

    std::vector<ZipItem> items;
    items.push_back({ "mob/char.png", png });   // Beta / Alpha / 1.0~1.5
    items.push_back({ "char.png", png });       // Classic
    std::wstring out = Skin_OldJarPath(versionId);
    std::wstring dir = out.substr(0, out.find_last_of(L'\\'));
    if (!EnsureFolder(dir)) { info = L"无法创建皮肤缓存目录"; return false; }
    if (!Skin_WriteStoreZip(out, items)) { info = L"旧版本皮肤文件生成失败"; return false; }

    g_SkinExtraJar = out;
    info = L"已应用皮肤 " + g_Settings.skinName;
    LauncherLog_Info(L"旧版本皮肤：版本 %ls，覆盖 jar %ls，尺寸 %d×%d", versionId.c_str(), out.c_str(), w, h);
    return true;
}

// ---------------------------------------------------------------------------
// 启动前应用：生成 / 更新 / 移除 <皮肤名>.zip
// ---------------------------------------------------------------------------
static std::wstring Skin_PackFileOf(const std::wstring& skinName) {
    std::wstring n = Skin_SanitizeName(skinName);
    if (n.empty()) n = L"Custom Skin";
    return n + L".zip";
}

// 每个游戏目录记录上次生成的包文件名，切换皮肤时用来清掉旧包
static std::wstring Skin_MarkerPath(const std::wstring& gameDir) {
    return gameDir + L"\\resourcepacks\\.simplecraft_pack";
}

static std::wstring Skin_ReadMarker(const std::wstring& gameDir) {
    std::wstring t = ReadFileUtf8W(Skin_MarkerPath(gameDir));
    size_t b = t.find_first_not_of(L"\xFEFF \t\r\n");
    if (b == std::wstring::npos) return L"";
    size_t e = t.find_last_not_of(L" \t\r\n");
    t = t.substr(b, e - b + 1);
    size_t slash = t.find_last_of(L"\\/");
    if (slash != std::wstring::npos) t = t.substr(slash + 1);
    if (t.size() < 5 || t.compare(t.size() - 4, 4, L".zip") != 0) return L"";
    return t;
}

static void Skin_WriteMarker(const std::wstring& gameDir, const std::wstring& file) {
    WriteTextFileUtf8(Skin_MarkerPath(gameDir), file + L"\n");
}

bool Skin_ApplyToGame(const std::wstring& gameDir, const std::wstring& mcVersion, const std::wstring& clientJar, std::wstring& info) {
    g_SkinExtraJar.clear();
    std::wstring packDir    = gameDir + L"\\resourcepacks";
    std::wstring legacyName = L"SimpleCraftSkin.zip";
    std::wstring legacyPath = packDir + L"\\" + legacyName;
    std::wstring markerPath = Skin_MarkerPath(gameDir);
    std::wstring prevFile   = Skin_ReadMarker(gameDir);   // 1.6.2.3 及以前没有这个记录

    std::vector<std::wstring> known;
    if (!prevFile.empty()) known.push_back(prevFile);
    if (legacyName != prevFile) known.push_back(legacyName);

    // 默认皮肤 / 未选皮肤：删掉本启动器生成过的包，并把条目从 options.txt 里摘掉
    if (g_Settings.skinMode != 1 || g_Settings.skinName.empty()) {
        if (!prevFile.empty()) DeleteFileW((packDir + L"\\" + prevFile).c_str());
        DeleteFileW(legacyPath.c_str());
        Options_TogglePack(gameDir, false, false, L"", known);
        DeleteFileW(markerPath.c_str());
        Skin_RemoveOldJar(mcVersion);
        info = L"默认皮肤";
        return true;
    }

    std::wstring skinPath = Skin_PathOf(g_Settings.skinName);
    if (!FileExists(skinPath)) {
        if (!prevFile.empty()) DeleteFileW((packDir + L"\\" + prevFile).c_str());
        DeleteFileW(legacyPath.c_str());
        Options_TogglePack(gameDir, false, false, L"", known);
        DeleteFileW(markerPath.c_str());
        Skin_RemoveOldJar(mcVersion);
        info = L"皮肤文件缺失，回退默认皮肤";
        return false;
    }

    std::wstring file     = Skin_PackFileOf(g_Settings.skinName);
    std::wstring packPath = packDir + L"\\" + file;
    if (file != prevFile) known.push_back(file);

    std::string skinData;
    if (!ReadWholeFile(skinPath, skinData) || skinData.empty()) {
        info = L"皮肤文件读取失败";
        return false;
    }
    // 1.6.2.5：128×128 高清皮肤：先缩成 64×64，否则原版按 64×64 采样只会显示左上四分之一
    // 64×32 旧版皮肤：补成 64×64（补左臂/左腿），否则现代版本只认上半部分
    {
        int pw = 0, ph = 0;
        if (Skin_ReadPngSize(skinPath, pw, ph)) {
            if (pw == 128 && ph == 128) {
                std::string scaled;
                if (Skin_ResizeTo64(skinPath, scaled) && !scaled.empty()) skinData.swap(scaled);
            } else if (pw == 64 && ph == 32) {
                std::string conv;
                if (Skin_LegacyToModern(skinPath, conv) && !conv.empty()) skinData.swap(conv);
                else { info = L"旧版皮肤转换失败"; return false; }
            }
        }
    }
    if (!EnsureFolder(packDir)) { info = L"无法创建 resourcepacks 目录"; return false; }

    std::wstring verText = ExtractMcVersion(mcVersion);
    if (verText.empty()) verText = Skin_SnapshotVerText(mcVersion);
    SkinVer ver = Skin_ParseVer(verText);
    // 1.6.2.5：1.6 以前没有资源包机制，皮肤只能写进游戏 jar（mob/char.png / char.png）
    if (ver.major == 1 && ver.minor < 6) {
        if (!prevFile.empty()) DeleteFileW((packDir + L"\\" + prevFile).c_str());
        DeleteFileW(legacyPath.c_str());
        Options_TogglePack(gameDir, false, false, L"", known);
        DeleteFileW(markerPath.c_str());
        return Skin_ApplyOldSkin(clientJar, mcVersion, skinPath, info);
    }
    bool filePrefix = (ver.major > 1) || (ver.major == 1 && ver.minor >= 13);

    int fmt = Skin_PackFormat(verText.empty() ? L"1.20.1" : verText);
    // 1.6.2.2：同时写 supported_formats 与 min_format/max_format，
    // 老版本（≤1.20.1）只看 pack_format，新版本（1.21.9+）走 min/max，避免被判为不兼容而自动禁用
    std::string meta =
        "{\"pack\":{\"pack_format\":" + std::to_string(fmt) +
        ",\"description\":\"Custom Skin\"" +
        ",\"supported_formats\":{\"min_inclusive\":15,\"max_inclusive\":999}" +
        ",\"min_format\":15,\"max_format\":999}}";

    std::vector<ZipItem> items;
    items.push_back({ "pack.mcmeta", meta });
    // 1.19.3 之前只认这两个
    items.push_back({ "assets/minecraft/textures/entity/steve.png", skinData });
    items.push_back({ "assets/minecraft/textures/entity/alex.png", skinData });
    // 1.19.3 起默认皮肤扩到 9 个，客户端按 UUID 哈希挑一个，只换 steve/alex 会漏
    // 两套模型都写一遍，避免 slim/wide 选错
    const wchar_t* defaultSkins[] = { L"alex", L"ari", L"efe", L"kai", L"makena", L"noor", L"steve", L"sunny", L"zuri" };
    const wchar_t* models[] = { L"wide", L"slim" };
    for (size_t si = 0; si < sizeof(defaultSkins) / sizeof(defaultSkins[0]); ++si) {
        for (size_t mi = 0; mi < sizeof(models) / sizeof(models[0]); ++mi) {
            items.push_back({
                "assets/minecraft/textures/entity/player/" + W2U8(models[mi]) + "/" + W2U8(defaultSkins[si]) + ".png",
                skinData });
        }
    }

    // 切换皮肤时清掉上一次的包（同名的直接覆盖），顺带清 1.6.2.3 的遗留包
    if (!prevFile.empty() && prevFile != file) DeleteFileW((packDir + L"\\" + prevFile).c_str());
    if (file != legacyName) DeleteFileW(legacyPath.c_str());

    if (!Skin_WriteStoreZip(packPath, items)) { info = L"皮肤资源包写入失败"; return false; }
    Skin_WriteMarker(gameDir, file);
    LauncherLog_Info(L"皮肤资源包：版本 %ls，格式 %d，条目 %d，文件 %ls，写法 %ls",
                     ExtractMcVersion(mcVersion).c_str(), fmt, (int)items.size(), file.c_str(),
                     filePrefix ? L"file/文件名" : L"短名");
    if (!Options_TogglePack(gameDir, true, filePrefix, file, known)) {
        info = L"皮肤包已生成，但 options.txt 写入失败";
        return false;
    }
    info = L"已应用皮肤 " + g_Settings.skinName;
    return true;
}
