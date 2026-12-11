// Windows implementation of the platform layer.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "platform.h"

namespace fs = std::filesystem;

namespace sk {
namespace platform {

namespace {

std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

// "PNG images\0*.png;*.jpg\0..." double-NUL terminated
std::wstring buildFilter(const std::vector<FileFilter>& filters) {
    std::wstring out;
    for (auto& f : filters) {
        out += widen(f.name) + L" (" + widen(f.pattern) + L")";
        out.push_back(L'\0');
        out += widen(f.pattern);
        out.push_back(L'\0');
    }
    out.push_back(L'\0');
    return out;
}

std::string knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)) && p) out = narrow(p);
    if (p) CoTaskMemFree(p);
    return out;
}

}  // namespace

bool nativeDialogs() { return true; }

bool openFileDialog(void* hwnd, const std::string& title, const std::vector<FileFilter>& filters,
                    std::string& path) {
    wchar_t buf[MAX_PATH * 4] = {0};
    std::wstring flt = buildFilter(filters), t = widen(title);
    OPENFILENAMEW ofn;
    std::memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = (HWND)hwnd;
    ofn.lpstrFilter = flt.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = (DWORD)(sizeof buf / sizeof buf[0]);
    ofn.lpstrTitle = t.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return false;
    path = narrow(buf);
    return true;
}

bool saveFileDialog(void* hwnd, const std::string& title, const std::vector<FileFilter>& filters,
                    const std::string& defaultName, std::string& path) {
    wchar_t buf[MAX_PATH * 4] = {0};
    std::wstring dn = widen(defaultName);
    wcsncpy(buf, dn.c_str(), MAX_PATH * 4 - 1);
    std::wstring flt = buildFilter(filters), t = widen(title);
    std::wstring ext;
    if (!filters.empty()) {
        // default extension from the first pattern ("*.png;..." -> "png")
        std::string p = filters[0].pattern;
        size_t dot = p.find('.');
        if (dot != std::string::npos) {
            size_t end = p.find_first_of(";, ", dot);
            ext = widen(p.substr(dot + 1, end == std::string::npos ? std::string::npos : end - dot - 1));
        }
    }
    OPENFILENAMEW ofn;
    std::memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = (HWND)hwnd;
    ofn.lpstrFilter = flt.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = (DWORD)(sizeof buf / sizeof buf[0]);
    ofn.lpstrTitle = t.c_str();
    ofn.lpstrDefExt = ext.empty() ? nullptr : ext.c_str();
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) return false;
    path = narrow(buf);
    return true;
}

bool pickFolderDialog(void* hwnd, const std::string& title, std::string& path) {
    std::wstring t = widen(title);
    BROWSEINFOW bi;
    std::memset(&bi, 0, sizeof bi);
    bi.hwndOwner = (HWND)hwnd;
    bi.lpszTitle = t.c_str();
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return false;
    wchar_t buf[MAX_PATH * 2] = {0};
    bool ok = SHGetPathFromIDListW(pidl, buf) != FALSE;
    CoTaskMemFree(pidl);
    if (ok) path = narrow(buf);
    return ok;
}

std::string dataDir() {
    std::string base = knownFolder(FOLDERID_RoamingAppData);
    if (base.empty()) base = ".";
    return (fs::u8path(base) / "SkinEditor").u8string();
}

std::string documentsDir() {
    std::string d = knownFolder(FOLDERID_Documents);
    return d.empty() ? "." : d;
}

// ---- Clipboard ------------------------------------------------------------------------------

namespace {
struct ClipboardGuard {
    bool open;
    ClipboardGuard() : open(false) {
        for (int i = 0; i < 5 && !open; i++) {
            open = OpenClipboard(nullptr) != FALSE;
            if (!open) Sleep(20);
        }
    }
    ~ClipboardGuard() {
        if (open) CloseClipboard();
    }
};

bool parseDib(const uint8_t* data, size_t size, Image& out) {
    if (size < sizeof(BITMAPINFOHEADER)) return false;
    const BITMAPINFOHEADER* bi = (const BITMAPINFOHEADER*)data;
    if (bi->biSize < sizeof(BITMAPINFOHEADER)) return false;
    int w = bi->biWidth, h = bi->biHeight;
    bool bottomUp = h > 0;
    if (h < 0) h = -h;
    if (w <= 0 || h <= 0 || w > 16384 || h > 16384) return false;
    if (bi->biBitCount != 32 && bi->biBitCount != 24) return false;
    if (bi->biCompression != BI_RGB && bi->biCompression != BI_BITFIELDS) return false;
    size_t offset = bi->biSize;
    uint32_t masks[3] = {0x00FF0000, 0x0000FF00, 0x000000FF};
    if (bi->biCompression == BI_BITFIELDS && bi->biBitCount == 32) {
        if (bi->biSize == sizeof(BITMAPINFOHEADER)) {
            if (size < offset + 12) return false;
            std::memcpy(masks, data + offset, 12);
            offset += 12;
        } else if (bi->biSize >= 52) {
            std::memcpy(masks, data + 40, 12);
        }
    }
    offset += (size_t)bi->biClrUsed * 4;
    size_t stride = (((size_t)w * bi->biBitCount + 31) / 32) * 4;
    if (size < offset + stride * (size_t)h) return false;
    out = Image(w, h);
    bool anyAlpha = false;
    auto shiftOf = [](uint32_t m) {
        int s = 0;
        while (m && !(m & 1)) {
            m >>= 1;
            s++;
        }
        return s;
    };
    int sr = shiftOf(masks[0]), sg = shiftOf(masks[1]), sb = shiftOf(masks[2]);
    for (int y = 0; y < h; y++) {
        const uint8_t* row = data + offset + stride * (size_t)(bottomUp ? (h - 1 - y) : y);
        for (int x = 0; x < w; x++) {
            Color c;
            if (bi->biBitCount == 24) {
                c = Color(row[x * 3 + 2], row[x * 3 + 1], row[x * 3 + 0], 255);
            } else {
                uint32_t v;
                std::memcpy(&v, row + x * 4, 4);
                c = Color((uint8_t)((v & masks[0]) >> sr), (uint8_t)((v & masks[1]) >> sg),
                          (uint8_t)((v & masks[2]) >> sb), (uint8_t)(v >> 24));
                if (c.a) anyAlpha = true;
            }
            out.at(x, y) = c;
        }
    }
    if (bi->biBitCount == 32 && !anyAlpha)
        for (auto& c : out.px) c.a = 255;
    return true;
}
}  // namespace

bool clipboardImage(Image& out) {
    ClipboardGuard g;
    if (!g.open) return false;
    UINT png = RegisterClipboardFormatW(L"PNG");
    if (png && IsClipboardFormatAvailable(png)) {
        HANDLE h = GetClipboardData(png);
        if (h) {
            SIZE_T sz = GlobalSize(h);
            void* p = GlobalLock(h);
            bool ok = p && decodeImage((const uint8_t*)p, (size_t)sz, out);
            if (p) GlobalUnlock(h);
            if (ok) return true;
        }
    }
    UINT fmts[2] = {CF_DIBV5, CF_DIB};
    for (UINT f : fmts) {
        if (!IsClipboardFormatAvailable(f)) continue;
        HANDLE h = GetClipboardData(f);
        if (!h) continue;
        SIZE_T sz = GlobalSize(h);
        void* p = GlobalLock(h);
        bool ok = p && parseDib((const uint8_t*)p, (size_t)sz, out);
        if (p) GlobalUnlock(h);
        if (ok) return true;
    }
    return false;
}

bool setClipboardImage(const Image& img) {
    if (!img.valid()) return false;
    ClipboardGuard g;
    if (!g.open) return false;
    EmptyClipboard();
    auto png = encodePNG(img);
    UINT pf = RegisterClipboardFormatW(L"PNG");
    if (pf && !png.empty()) {
        HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, png.size());
        if (h) {
            std::memcpy(GlobalLock(h), png.data(), png.size());
            GlobalUnlock(h);
            if (!SetClipboardData(pf, h)) GlobalFree(h);
        }
    }
    size_t bytes = sizeof(BITMAPINFOHEADER) + (size_t)img.w * img.h * 4;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!h) return false;
    uint8_t* p = (uint8_t*)GlobalLock(h);
    BITMAPINFOHEADER bi;
    std::memset(&bi, 0, sizeof bi);
    bi.biSize = sizeof bi;
    bi.biWidth = img.w;
    bi.biHeight = img.h;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;
    std::memcpy(p, &bi, sizeof bi);
    uint8_t* px = p + sizeof bi;
    for (int y = 0; y < img.h; y++)
        for (int x = 0; x < img.w; x++) {
            const Color& c = img.at(x, img.h - 1 - y);
            uint8_t* d = px + ((size_t)y * img.w + x) * 4;
            d[0] = c.b;
            d[1] = c.g;
            d[2] = c.r;
            d[3] = c.a;
        }
    GlobalUnlock(h);
    if (!SetClipboardData(CF_DIB, h)) {
        GlobalFree(h);
        return false;
    }
    return true;
}

void openUrl(const std::string& url) {
    ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void openFolder(const std::string& path) {
    ShellExecuteW(nullptr, L"open", widen(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// ---- HTTP -----------------------------------------------------------------------------------

namespace {

bool httpRequest(const std::string& url, std::string* body, const std::string& destPath,
                 const std::function<void(int64_t, int64_t)>& progress, std::string& err) {
    std::wstring wurl = widen(url);
    URL_COMPONENTSW uc;
    std::memset(&uc, 0, sizeof uc);
    uc.dwStructSize = sizeof uc;
    wchar_t host[256] = {0}, path[4096] = {0};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 4096;
    uc.dwSchemeLength = (DWORD)-1;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) {
        err = "Invalid URL";
        return false;
    }
    HINTERNET ses = WinHttpOpen(L"SkinEditor-Updater/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) {
        err = "Network unavailable";
        return false;
    }
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    HINTERNET req = nullptr;
    bool ok = false;
    std::ofstream file;
    do {
        if (!con) break;
        DWORD flags = uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
        req = WinHttpOpenRequest(con, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (!req) break;
        WinHttpAddRequestHeaders(req, L"Accept: application/vnd.github+json, application/octet-stream\r\n",
                                 (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
        if (!WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(req, nullptr)) {
            err = "Could not reach the server";
            break;
        }
        DWORD status = 0, sz = sizeof status;
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &sz, WINHTTP_NO_HEADER_INDEX);
        if (status != 200) {
            err = "Server answered " + std::to_string(status);
            break;
        }
        int64_t total = -1;
        wchar_t lenBuf[32] = {0};
        DWORD lsz = sizeof lenBuf;
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, lenBuf, &lsz,
                                WINHTTP_NO_HEADER_INDEX))
            total = _wtoi64(lenBuf);
        if (!destPath.empty()) {
            std::error_code ec;
            fs::create_directories(fs::u8path(destPath).parent_path(), ec);
            file.open(fs::u8path(destPath), std::ios::binary | std::ios::trunc);
            if (!file) {
                err = "Cannot write the download";
                break;
            }
        }
        int64_t done = 0;
        std::vector<char> buf(64 * 1024);
        bool failed = false;
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail)) {
                failed = true;
                break;
            }
            if (avail == 0) break;
            if (avail > buf.size()) avail = (DWORD)buf.size();
            DWORD rd = 0;
            if (!WinHttpReadData(req, buf.data(), avail, &rd)) {
                failed = true;
                break;
            }
            if (body) body->append(buf.data(), rd);
            if (file.is_open()) file.write(buf.data(), rd);
            done += rd;
            if (progress) progress(done, total);
        }
        if (failed) {
            err = "The connection was interrupted";
            break;
        }
        ok = true;
    } while (false);
    if (file.is_open()) file.close();
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    if (!ok && err.empty()) err = "Network error";
    return ok;
}

}  // namespace

bool httpGet(const std::string& url, std::string& body, std::string& err) {
    body.clear();
    return httpRequest(url, &body, "", nullptr, err);
}

bool httpDownload(const std::string& url, const std::string& destPath,
                  const std::function<void(int64_t, int64_t)>& progress, std::string& err) {
    bool ok = httpRequest(url, nullptr, destPath, progress, err);
    if (!ok) {
        std::error_code ec;
        fs::remove(fs::u8path(destPath), ec);
    }
    return ok;
}

// ---- Self update ----------------------------------------------------------------------------

std::string executablePath() {
    wchar_t buf[MAX_PATH * 2] = {0};
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    return narrow(std::wstring(buf, n));
}

bool canSelfUpdate() { return true; }

bool installUpdate(const std::string& newExe, bool relaunch, std::string& err) {
    std::string exe = executablePath();
    if (exe.empty() || !fs::exists(fs::u8path(newExe))) {
        err = "Update file missing";
        return false;
    }
    wchar_t tmp[MAX_PATH * 2] = {0};
    GetTempPathW((DWORD)(sizeof tmp / sizeof tmp[0]), tmp);
    std::wstring script = std::wstring(tmp) + L"skineditor_update_" + std::to_wstring(GetCurrentProcessId()) + L".bat";
    {
        std::ofstream f(fs::path(script), std::ios::binary | std::ios::trunc);
        if (!f) {
            err = "Cannot create the updater script";
            return false;
        }
        // Wait until the running exe can be replaced, swap it, optionally start the new one.
        std::string e = narrow(widen(exe)), n = newExe;
        f << "@echo off\r\n"
          << "set /a tries=0\r\n"
          << ":retry\r\n"
          << "ping 127.0.0.1 -n 2 >nul\r\n"
          << "move /Y \"" << n << "\" \"" << e << "\" >nul 2>&1\r\n"
          << "if errorlevel 1 (\r\n"
          << "  set /a tries+=1\r\n"
          << "  if %tries% LSS 60 goto retry\r\n"
          << "  exit /b 1\r\n"
          << ")\r\n";
        if (relaunch) f << "start \"\" \"" << e << "\"\r\n";
        f << "del \"%~f0\"\r\n";
    }
    std::wstring cmd = L"cmd.exe /C \"\"" + script + L"\"\"";
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    std::memset(&si, 0, sizeof si);
    std::memset(&pi, 0, sizeof pi);
    si.cb = sizeof si;
    std::vector<wchar_t> mut(cmd.begin(), cmd.end());
    mut.push_back(L'\0');
    if (!CreateProcessW(nullptr, mut.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr,
                        nullptr, &si, &pi)) {
        err = "Could not start the updater";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

}  // namespace platform
}  // namespace sk
