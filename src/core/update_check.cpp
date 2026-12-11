#include "update_check.h"

#include <cctype>
#include <vector>

#include "json.h"

namespace sk {

static std::vector<long> parseParts(const std::string& v) {
    std::vector<long> out;
    size_t i = 0;
    while (i < v.size() && !std::isdigit((unsigned char)v[i])) i++;
    long cur = 0;
    bool have = false;
    for (; i < v.size(); i++) {
        char c = v[i];
        if (std::isdigit((unsigned char)c)) {
            cur = cur * 10 + (c - '0');
            have = true;
        } else if (c == '.') {
            out.push_back(cur);
            cur = 0;
            have = false;
        } else {
            break;  // pre-release suffix: ignore
        }
    }
    if (have) out.push_back(cur);
    return out;
}

int compareVersions(const std::string& a, const std::string& b) {
    auto pa = parseParts(a), pb = parseParts(b);
    size_t n = std::max(pa.size(), pb.size());
    for (size_t i = 0; i < n; i++) {
        long x = i < pa.size() ? pa[i] : 0, y = i < pb.size() ? pb[i] : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

bool parseLatestRelease(const std::string& js, ReleaseInfo& out) {
    bool ok = false;
    Json j = Json::parse(js, &ok);
    if (!ok || !j.isObject()) return false;
    out = ReleaseInfo();
    out.tag = j.str("tag_name");
    if (out.tag.empty()) return false;
    out.pageUrl = j.str("html_url");
    out.notes = j.str("body");
    for (auto& a : j["assets"].items()) {
        std::string name = a.str("name");
        std::string url = a.str("browser_download_url");
        if (url.empty()) continue;
        bool exe = name.size() > 4 && name.compare(name.size() - 4, 4, ".exe") == 0;
        if (name == "SkinEditor.exe" || (exe && out.assetUrl.empty() && name.find("Setup") == std::string::npos)) {
            out.assetUrl = url;
            out.assetName = name;
        }
    }
    return true;
}

bool isUpdateAvailable(const ReleaseInfo& r, const std::string& cur) {
    return !r.tag.empty() && compareVersions(r.tag, cur) > 0;
}

}  // namespace sk
