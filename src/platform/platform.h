// OS integration: native dialogs, clipboard images, directories, HTTP, self-update.
// Windows is the primary target (platform_win.cpp); platform_posix.cpp keeps the app buildable
// and testable on Linux/macOS (and is the starting point for the future ports).
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "core/image.h"

namespace sk {
namespace platform {

struct FileFilter {
    std::string name;     // "PNG images"
    std::string pattern;  // "*.png;*.jpg"
};

// True when the OS provides native open/save dialogs (otherwise the in-app browser is used).
bool nativeDialogs();
bool openFileDialog(void* nativeWindow, const std::string& title, const std::vector<FileFilter>& filters,
                    std::string& path);
bool saveFileDialog(void* nativeWindow, const std::string& title, const std::vector<FileFilter>& filters,
                    const std::string& defaultName, std::string& path);
bool pickFolderDialog(void* nativeWindow, const std::string& title, std::string& path);

std::string dataDir();       // per-user settings / presets
std::string documentsDir();  // default place for projects and exports

bool clipboardImage(Image& out);
bool setClipboardImage(const Image& img);

void openUrl(const std::string& url);
void openFolder(const std::string& path);

// Blocking HTTP helpers (run them on a worker thread).
bool httpGet(const std::string& url, std::string& body, std::string& err);
bool httpDownload(const std::string& url, const std::string& destPath,
                  const std::function<void(int64_t done, int64_t total)>& progress, std::string& err);

std::string executablePath();
// Replace the running executable with `newExe` once this process has exited.
bool installUpdate(const std::string& newExe, bool relaunch, std::string& err);
bool canSelfUpdate();

}  // namespace platform
}  // namespace sk
