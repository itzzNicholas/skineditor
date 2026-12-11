// Pure logic for the GitHub auto-updater (HTTP itself lives in the platform layer).
#pragma once
#include <string>

namespace sk {

struct ReleaseInfo {
    std::string tag;       // e.g. "v1.2.0"
    std::string pageUrl;   // release page
    std::string assetUrl;  // direct download of the Windows executable
    std::string assetName;
    std::string notes;     // release notes (markdown)
};

// Compares dotted versions ("v1.2.10" > "1.2.9"). Returns <0, 0, >0.
int compareVersions(const std::string& a, const std::string& b);

// Parses the JSON returned by GET /repos/{owner}/{repo}/releases/latest.
bool parseLatestRelease(const std::string& json, ReleaseInfo& out);

// True when `r.tag` is strictly newer than `currentVersion`.
bool isUpdateAvailable(const ReleaseInfo& r, const std::string& currentVersion);

}  // namespace sk
