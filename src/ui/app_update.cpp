// Automatic updates through GitHub releases.
#include <cstdio>
#include <filesystem>

#include "app.h"

namespace fs = std::filesystem;

namespace sk {

void App::checkForUpdates(bool manual) {
    if (upd_.phase == 1 || upd_.phase == 3) return;
    if (upd_.worker.joinable()) upd_.worker.join();
    upd_.manual = manual;
    upd_.dismissed = false;
    upd_.phase = 1;
    upd_.worker = std::thread([this] {
        std::string body, err;
        std::string url = std::string("https://api.github.com/repos/") + SKINEDITOR_REPO + "/releases/latest";
        ReleaseInfo info;
        if (!platform::httpGet(url, body, err) || !parseLatestRelease(body, info)) {
            std::lock_guard<std::mutex> g(upd_.m);
            upd_.error = err.empty() ? "Could not read the release information." : err;
            upd_.phase = upd_.manual ? 5 : 0;  // stay quiet on automatic checks
            return;
        }
        std::lock_guard<std::mutex> g(upd_.m);
        upd_.info = info;
        upd_.phase = isUpdateAvailable(info, SKINEDITOR_VERSION) ? 2 : 6;
    });
}

void App::startDownload() {
    ReleaseInfo info;
    {
        std::lock_guard<std::mutex> g(upd_.m);
        info = upd_.info;
    }
    if (info.assetUrl.empty()) {
        platform::openUrl(info.pageUrl);
        return;
    }
    if (upd_.worker.joinable()) upd_.worker.join();
    upd_.phase = 3;
    upd_.progress = 0;
    upd_.worker = std::thread([this, info] {
        std::string dest = (fs::u8path(platform::dataDir()) / "update" / "SkinEditor_new.exe").u8string();
        std::error_code ec;
        fs::create_directories(fs::u8path(dest).parent_path(), ec);
        std::string err;
        bool ok = platform::httpDownload(info.assetUrl, dest, [this](int64_t done, int64_t total) {
            if (total > 0) upd_.progress = (float)((double)done / (double)total);
        }, err);
        std::lock_guard<std::mutex> g(upd_.m);
        if (ok) {
            upd_.downloaded = dest;
            upd_.phase = 4;
        } else {
            upd_.error = err.empty() ? "Download failed." : err;
            upd_.phase = 5;
        }
    });
}

void App::applyPendingUpdate(bool relaunch) {
    std::string file;
    {
        std::lock_guard<std::mutex> g(upd_.m);
        file = upd_.downloaded;
    }
    if (file.empty()) return;
    std::string err;
    if (platform::installUpdate(file, relaunch, err)) {
        forceQuit_ = true;
        glfwSetWindowShouldClose(window_, GLFW_TRUE);
    } else {
        showInfo(tr("Update failed"), err);
        upd_.phase = 5;
        upd_.error = err;
    }
}

void App::drawUpdateBanner() {
    if (pendingStartDownload_) {
        pendingStartDownload_ = false;
        startDownload();
    }
    if (pendingApply_) {
        pendingApply_ = false;
        applyPendingUpdate(true);
        return;
    }
    int ph = upd_.phase;
    if (ph == 0 || upd_.dismissed) return;
    if ((ph == 1 || ph == 6) && !upd_.manual) return;
    ReleaseInfo info;
    std::string error;
    {
        std::lock_guard<std::mutex> g(upd_.m);
        info = upd_.info;
        error = upd_.error;
    }
    ImGuiViewport* vp = ImGui::GetMainViewport();
    float w = S(520);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - w - S(14), vp->WorkPos.y + S(10)), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, 0));
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing;
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.45f, 0.95f, 0.7f, 0.9f));
    if (ImGui::Begin("##updatebanner", nullptr, fl)) {
        switch (ph) {
            case 1: ImGui::Text("%s", tr("Checking for updates...")); break;
            case 6: ImGui::Text("%s", tr("You have the latest version. Nice!")); break;
            case 2: {
                ImGui::TextColored(ImVec4(0.55f, 0.97f, 0.78f, 1), "%s %s", tr("A new version is available:"), info.tag.c_str());
                ImGui::TextDisabled("%s %s", tr("You have"), SKINEDITOR_VERSION);
                ImGui::Spacing();
                if (platform::canSelfUpdate() && !info.assetUrl.empty()) {
                    if (ImGui::Button(tr("Download and update"))) pendingStartDownload_ = true;
                } else if (ImGui::Button(tr("Open download page"))) {
                    platform::openUrl(info.pageUrl);
                }
                ImGui::SameLine();
                if (ImGui::Button(tr("What's new"))) platform::openUrl(info.pageUrl);
                break;
            }
            case 3:
                ImGui::Text("%s", tr("Downloading the update..."));
                ImGui::ProgressBar(upd_.progress, ImVec2(-1, S(14)));
                break;
            case 4:
                ImGui::TextColored(ImVec4(0.55f, 0.97f, 0.78f, 1), "%s", tr("Update ready!"));
                ImGui::TextDisabled("%s", tr("SkinEditor will restart. Save your work first if needed."));
                if (ImGui::Button(tr("Restart and update"))) pendingApply_ = true;
                break;
            case 5: ImGui::TextColored(ImVec4(1, 0.6f, 0.5f, 1), "%s: %s", tr("Update problem"), error.c_str()); break;
            default: break;
        }
        if (ph != 3) {
            ImGui::SameLine();
            if (ImGui::Button(tr("Later"))) upd_.dismissed = true;
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
}

}  // namespace sk
