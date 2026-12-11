// POSIX (Linux / macOS) implementation of the platform layer. Windows is the primary target;
// this keeps the project buildable, testable in CI and ready for the future ports.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "platform.h"

namespace fs = std::filesystem;

namespace sk {
namespace platform {

namespace {
std::string shellQuote(const std::string& s) {
    std::string o = "'";
    for (char c : s) {
        if (c == '\'') o += "'\\''";
        else o += c;
    }
    return o + "'";
}

bool runCapture(const std::string& cmd, std::string& out) {
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return false;
    char buf[65536];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof buf, p)) > 0) out.append(buf, n);
    return pclose(p) == 0;
}
}  // namespace

bool nativeDialogs() { return false; }
bool openFileDialog(void*, const std::string&, const std::vector<FileFilter>&, std::string&) { return false; }
bool saveFileDialog(void*, const std::string&, const std::vector<FileFilter>&, const std::string&, std::string&) {
    return false;
}
bool pickFolderDialog(void*, const std::string&, std::string&) { return false; }

std::string dataDir() {
    const char* xdg = std::getenv("XDG_DATA_HOME");
    const char* home = std::getenv("HOME");
    fs::path base = (xdg && *xdg) ? fs::path(xdg) : fs::path(home ? home : ".") / ".local" / "share";
    return (base / "SkinEditor").u8string();
}

std::string documentsDir() {
    const char* home = std::getenv("HOME");
    fs::path d = fs::path(home ? home : ".") / "Documents";
    std::error_code ec;
    if (fs::is_directory(d, ec)) return d.u8string();
    return home ? home : ".";
}

bool clipboardImage(Image& out) {
    std::string data;
    if (runCapture("xclip -selection clipboard -t image/png -o 2>/dev/null", data) && !data.empty() &&
        decodeImage((const uint8_t*)data.data(), data.size(), out))
        return true;
    if (runCapture("wl-paste --type image/png 2>/dev/null", data) && !data.empty() &&
        decodeImage((const uint8_t*)data.data(), data.size(), out))
        return true;
    return false;
}

bool setClipboardImage(const Image& img) {
    auto png = encodePNG(img);
    if (png.empty()) return false;
    fs::path tmp = fs::temp_directory_path() / "skineditor_clip.png";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write((const char*)png.data(), (std::streamsize)png.size());
    }
    std::string cmd = "xclip -selection clipboard -t image/png -i " + shellQuote(tmp.string()) + " 2>/dev/null";
    return std::system(cmd.c_str()) == 0;
}

void openUrl(const std::string& url) {
    std::string cmd = "xdg-open " + shellQuote(url) + " >/dev/null 2>&1 &";
    if (std::system(cmd.c_str()) != 0) {}
}

void openFolder(const std::string& path) { openUrl(path); }

bool httpGet(const std::string& url, std::string& body, std::string& err) {
    std::string cmd = "curl -fsSL -H 'Accept: application/vnd.github+json' -A SkinEditor " + shellQuote(url) + " 2>/dev/null";
    if (!runCapture(cmd, body)) {
        err = "Could not reach the server";
        return false;
    }
    return true;
}

bool httpDownload(const std::string& url, const std::string& destPath,
                  const std::function<void(int64_t, int64_t)>& progress, std::string& err) {
    std::error_code ec;
    fs::create_directories(fs::u8path(destPath).parent_path(), ec);
    std::string cmd = "curl -fsSL -A SkinEditor -o " + shellQuote(destPath) + " " + shellQuote(url) + " 2>/dev/null";
    if (std::system(cmd.c_str()) != 0) {
        err = "Download failed";
        return false;
    }
    if (progress) progress(1, 1);
    return true;
}

std::string executablePath() {
    char buf[4096];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return "";
    return std::string(buf, (size_t)n);
}

bool canSelfUpdate() { return false; }

bool installUpdate(const std::string&, bool, std::string& err) {
    err = "Automatic updates are only available on Windows for now.";
    return false;
}

}  // namespace platform
}  // namespace sk
