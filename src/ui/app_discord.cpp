// Discord Rich Presence: shows the edited file, the elapsed time and the GitHub link of the app.
#include <cstdio>
#include <ctime>
#include <filesystem>

#include "app.h"

#ifndef SKINEDITOR_DISCORD_CLIENT_ID
#define SKINEDITOR_DISCORD_CLIENT_ID ""
#endif
#ifndef SKINEDITOR_REPO
#define SKINEDITOR_REPO "itzzNicholas/skineditor"
#endif

namespace sk {

std::string App::discordId() const {
    return cfg_.discordClientId.empty() ? std::string(SKINEDITOR_DISCORD_CLIENT_ID) : cfg_.discordClientId;
}

void App::updateDiscord() {
    if (!discord_ || !doc_) return;
    const double now = ImGui::GetTime();
    if (now < discordNext_) return;
    discordNext_ = now + 1.0;
    discord_->configure(discordId(), cfg_.discordPresence);
    PresenceInfo p;
    std::string name = filePath_.empty() ? doc_->name : std::filesystem::u8path(filePath_).filename().u8string();
    if (name.empty()) name = "Untitled";
    p.details = "Editing " + name;
    char buf[96];
    std::snprintf(buf, sizeof buf, "%dx%d | %s", doc_->res(), doc_->res(), doc_->slim() ? "Slim arms" : "Classic arms");
    p.state = buf;
    p.startUnix = docStartUnix_ > 0 ? docStartUnix_ : (int64_t)std::time(nullptr);
    p.largeText = "SkinEditor - github.com/" SKINEDITOR_REPO;
    p.buttonLabel = "SkinEditor on GitHub";
    p.buttonUrl = "https://github.com/" SKINEDITOR_REPO;
    discord_->update(p);
}

}  // namespace sk
