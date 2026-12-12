// Modal dialogs and windows.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

#include "app.h"
#include "logo_data.h"

namespace fs = std::filesystem;

namespace sk {

namespace {
void centerNext(float w, float h, float scale) {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(w * scale, h * scale), ImGuiCond_Appearing);
}
void centerAuto() { ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f)); }
bool escPressed() { return ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive(); }
}  // namespace

void App::drawDialogs() {
    if (!logo_.valid() && !logoTried_) {
        logoTried_ = true;
        Image img;
        if (decodeImage(kLogoPng, kLogoPngSize, img)) {
            logo_.create(img.w, img.h, false, false);
            logo_.upload(img);
        }
    }
    drawNewDialog();
    drawExportDialog();
    drawPresetDialogs();
    drawImportDialog();
    drawColorRefDialog();
    drawWelcome();
    drawPreferences();
    drawAbout();
    drawConfirm();
    drawForkDialog();
    drawInfo();
    drawFileBrowser();
}

// ---- Generic confirm / info / fork ---------------------------------------------------------------------

void App::drawConfirm() {
    if (quitRequested_ && !confirm_.open && isModified() && !forceQuit_) {
        confirm_.open = true;
        confirm_.title = tr("Unsaved changes");
        confirm_.message = tr("Do you want to save your changes before closing SkinEditor?");
        confirm_.yes = tr("Save");
        confirm_.no = tr("Don't save");
        confirm_.hasNo = true;
        confirm_.onYes = [this] {
            auto quit = [this] {
                forceQuit_ = true;
                glfwSetWindowShouldClose(window_, GLFW_TRUE);
            };
            if (!filePath_.empty()) {
                if (saveProjectTo(filePath_)) quit();
            } else {
                std::string def = sanitizeFileName(doc_->name) + kProjectExt;
                askSaveFile(tr("Save project"), {{"SkinEditor project", "*.skineditor"}}, def, [this, quit](const std::string& p) {
                    if (saveProjectTo(p)) quit();
                });
            }
        };
        confirm_.onNo = [this] {
            forceQuit_ = true;
            glfwSetWindowShouldClose(window_, GLFW_TRUE);
        };
    }
    if (!confirm_.open) return;
    ImGui::OpenPopup("###confirm");
    centerAuto();
    std::string title = confirm_.title + "###confirm";
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (escPressed()) { confirm_.open = false; quitRequested_ = false; ImGui::CloseCurrentPopup(); }
        ImGui::PushTextWrapPos(S(420));
        ImGui::TextWrapped("%s", confirm_.message.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (ImGui::Button(confirm_.yes.c_str(), ImVec2(S(110), 0))) {
            auto cb = confirm_.onYes;
            confirm_.open = false;
            quitRequested_ = false;
            ImGui::CloseCurrentPopup();
            if (cb) cb();
        }
        if (confirm_.hasNo) {
            ImGui::SameLine();
            if (ImGui::Button(confirm_.no.c_str(), ImVec2(S(110), 0))) {
                auto cb = confirm_.onNo;
                confirm_.open = false;
                quitRequested_ = false;
                ImGui::CloseCurrentPopup();
                if (cb) cb();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Cancel"), ImVec2(S(110), 0))) {
            confirm_.open = false;
            quitRequested_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void App::drawInfo() {
    if (!infoOpen_) return;
    ImGui::OpenPopup("###info");
    centerAuto();
    std::string title = infoTitle_ + "###info";
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (escPressed()) { infoOpen_ = false; ImGui::CloseCurrentPopup(); }
        ImGui::PushTextWrapPos(S(440));
        ImGui::TextWrapped("%s", infoMsg_.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (ImGui::Button("OK", ImVec2(S(100), 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter)) {
            infoOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void App::drawForkDialog() {
    if (!fork_.open) return;
    ImGui::OpenPopup("###fork");
    centerAuto();
    std::string title = std::string(tr("A new Road is needed")) + "###fork";
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (escPressed()) { pendingFork_.clear(); fork_.open = false; ImGui::CloseCurrentPopup(); }
        ImGui::PushTextWrapPos(S(460));
        ImGui::TextWrapped("%s", tr("You went back in time and are about to change something. Your later steps are not lost: they stay safe on their own Road. Give this new Road a name:"));
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        ImGui::SetNextItemWidth(S(460));
        if (!ImGui::IsAnyItemActive() && !ImGui::IsMouseClicked(0)) ImGui::SetKeyboardFocusHere();
        bool enter = ImGui::InputTextWithHint("##roadname", tr("Name of the new Road (required)"), fork_.name, sizeof fork_.name, ImGuiInputTextFlags_EnterReturnsTrue);
        bool ok = fork_.name[0] != 0;
        ImGui::Spacing();
        if (!ok) ImGui::BeginDisabled();
        if (ImGui::Button(tr("Create Road"), ImVec2(S(130), 0)) || (enter && ok)) {
            pendingFork_ = fork_.name;
            auto retry = fork_.retry;
            fork_.open = false;
            ImGui::CloseCurrentPopup();
            if (retry) retry();
        }
        if (!ok) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(tr("Cancel"), ImVec2(S(110), 0))) {
            pendingFork_.clear();
            fork_.open = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

// ---- New skin ------------------------------------------------------------------------------------------

void App::drawNewDialog() {
    if (!newDlg_.open) return;
    ImGui::OpenPopup("###new");
    centerNext(560, 0, ui_);
    std::string title = std::string(tr("New Skin")) + "###new";
    bool open = true;
    if (ImGui::BeginPopupModal(title.c_str(), &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (escPressed()) { open = false; ImGui::CloseCurrentPopup(); }
        ImGui::TextDisabled("%s", tr("Choose a preset"));
        struct P {
            const char* name;
            int res;
            const char* desc;
        } presets[] = {{"Classic", 64, "The original Minecraft skin size."},
                       {"Bedrock", 128, "Bedrock Edition 128x128 skins."},
                       {"Super HD", 256, "Crisp HD skins for mods and resource packs."},
                       {"Ultra HD", 512, "Very detailed skins."}};
        for (int i = 0; i < 5; i++) {
            ImGui::PushID(i);
            bool sel = newDlg_.preset == i;
            std::string label;
            if (i < 4) label = std::string(tr(presets[i].name)) + "   " + std::to_string(presets[i].res) + " x " + std::to_string(presets[i].res);
            else label = std::string(tr("Custom")) + "   64 - 1024";
            if (ImGui::Selectable(label.c_str(), sel, 0, ImVec2(S(520), S(30)))) newDlg_.preset = i;
            if (ImGui::IsItemHovered() && i < 4) ImGui::SetTooltip("%s", tr(presets[i].desc));
            ImGui::PopID();
        }
        if (newDlg_.preset == 4) {
            ImGui::SetNextItemWidth(S(260));
            int steps = newDlg_.customRes / 64;
            if (ImGui::SliderInt("##cres", &steps, 1, 16, "")) newDlg_.customRes = steps * 64;
            ImGui::SameLine();
            ImGui::Text("%d x %d", newDlg_.customRes, newDlg_.customRes);
        }
        ImGui::Spacing();
        ImGui::TextDisabled("%s", tr("Arm model"));
        ImGui::RadioButton(tr("Classic (4 px arms, \"Steve\")"), &newDlg_.model, 0);
        ImGui::SameLine();
        ImGui::RadioButton(tr("Slim (3 px arms, \"Alex\")"), &newDlg_.model, 1);
        ImGui::Spacing();
        ImGui::SetNextItemWidth(S(520));
        ImGui::InputText(trId("Name", "nname"), newDlg_.name, sizeof newDlg_.name);
        ImGui::Spacing();
        if (ImGui::Button(tr("Create"), ImVec2(S(130), 0))) {
            int res = newDlg_.preset < 4 ? presets[newDlg_.preset].res : newDlg_.customRes;
            newDocument(res, newDlg_.model == 1, newDlg_.name[0] ? newDlg_.name : "My Skin");
            newDlg_.open = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Cancel"), ImVec2(S(110), 0))) {
            newDlg_.open = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!open) newDlg_.open = false;
}

// ---- Export ---------------------------------------------------------------------------------------------

void App::drawExportDialog() {
    if (!exportDlg_.open) return;
    ImGui::OpenPopup("###export");
    centerNext(600, 0, ui_);
    std::string title = std::string(tr("Export skin")) + "###export";
    bool open = true;
    ExportDialog& e = exportDlg_;
    if (ImGui::BeginPopupModal(title.c_str(), &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (escPressed()) { open = false; ImGui::CloseCurrentPopup(); }
        if (ImGui::BeginTabBar("##exptabs")) {
            if (ImGui::BeginTabItem(tr("Single"), nullptr, e.tabReq == 0 ? ImGuiTabItemFlags_SetSelected : 0)) {
                e.tab = 0;
                ImGui::TextWrapped("%s", tr("Save the finished skin as a PNG file at the size you want."));
                ImGui::SetNextItemWidth(S(160));
                ImGui::InputInt(trId("Size (pixels)", "esz"), &e.singleSize, 64, 256);
                e.singleSize = std::max(8, std::min(16384, e.singleSize));
                for (int s : {64, 128, 256, 512, 1024}) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(std::to_string(s).c_str())) e.singleSize = s;
                }
                if (e.singleSize % 64) ImGui::TextColored(ImVec4(1, 0.8f, 0.4f, 1), "%s", tr("Minecraft expects a multiple of 64."));
                ImGui::Checkbox(trId("Smooth shrinking (average colors)", "esm"), &e.smooth);
                if (ImGui::Button(tr("Export..."), ImVec2(S(140), 0))) {
                    std::string def = sanitizeFileName(doc_->name) + ".png";
                    int size = e.singleSize;
                    bool smooth = e.smooth;
                    askSaveFile(tr("Export skin"), {{"PNG image", "*.png"}}, def, [this, size, smooth](const std::string& p) {
                        std::string path = p;
                        if (fs::u8path(path).extension() != ".png") path += ".png";
                        Image out = exportSkin(*doc_, size, smooth);
                        if (savePNG(path, out)) {
                            cfg_.lastExportDir = fs::u8path(path).parent_path().u8string();
                            exportDlg_.message = std::string(tr("Saved: ")) + path;
                            notify(tr("Skin exported"));
                        } else {
                            exportDlg_.message = tr("Could not write the file.");
                        }
                    });
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(tr("Multiple sizes"), nullptr, e.tabReq == 1 ? ImGuiTabItemFlags_SetSelected : 0)) {
                e.tab = 1;
                ImGui::TextWrapped("%s", tr("Export the same skin at as many resolutions as you like (there is no limit)."));
                ImGui::Spacing();
                ImGui::TextDisabled("%s", tr("Sizes to export"));
                for (size_t i = 0; i < e.sizes.size(); i++) {
                    ImGui::PushID((int)i);
                    std::string l = std::to_string(e.sizes[i]) + " x " + std::to_string(e.sizes[i]) + "  x";
                    if (ImGui::Button(l.c_str())) {
                        e.sizes.erase(e.sizes.begin() + i);
                        ImGui::PopID();
                        break;
                    }
                    ImGui::PopID();
                    ImGui::SameLine();
                }
                ImGui::NewLine();
                ImGui::SetNextItemWidth(S(140));
                ImGui::InputInt("##addsz", &e.customSize, 0, 0);
                e.customSize = std::max(8, std::min(16384, e.customSize));
                ImGui::SameLine();
                if (ImGui::Button(tr("Add size"))) {
                    if (std::find(e.sizes.begin(), e.sizes.end(), e.customSize) == e.sizes.end()) e.sizes.push_back(e.customSize);
                    std::sort(e.sizes.begin(), e.sizes.end());
                }
                ImGui::TextDisabled("%s", tr("Quick add:"));
                for (int s : {64, 128, 256, 512, 1024, 2048, 4096}) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(std::to_string(s).c_str())) {
                        if (std::find(e.sizes.begin(), e.sizes.end(), s) == e.sizes.end()) e.sizes.push_back(s);
                        std::sort(e.sizes.begin(), e.sizes.end());
                    }
                }
                ImGui::Spacing();
                ImGui::SetNextItemWidth(S(300));
                ImGui::InputText(trId("File name", "ebn"), e.baseName, sizeof e.baseName);
                ImGui::TextDisabled("%s_<size>.png", e.baseName);
                char fb[1024];
                std::snprintf(fb, sizeof fb, "%s", e.folder.c_str());
                ImGui::SetNextItemWidth(S(400));
                if (ImGui::InputText(trId("Folder", "efd"), fb, sizeof fb)) e.folder = fb;
                ImGui::SameLine();
                if (ImGui::Button(tr("Browse..."))) askFolder(tr("Choose export folder"), [this](const std::string& p) { exportDlg_.folder = p; });
                ImGui::Checkbox(trId("Smooth shrinking (average colors)", "esm2"), &e.smooth);
                ImGui::Spacing();
                bool can = !e.sizes.empty() && !e.folder.empty();
                if (!can) ImGui::BeginDisabled();
                if (ImGui::Button(tr("Export all"), ImVec2(S(160), 0))) {
                    std::vector<std::string> written;
                    int n = exportSkinSizes(*doc_, e.folder, e.baseName, e.sizes, e.smooth, &written);
                    e.results = written;
                    e.message = std::to_string(n) + " " + tr("files exported.");
                    cfg_.lastExportDir = e.folder;
                    if (n) notify(tr("Skins exported"));
                }
                if (!can) ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Button(tr("Open folder")) && !e.folder.empty()) platform::openFolder(e.folder);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
            e.tabReq = -1;
        }
        if (!e.message.empty()) {
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.5f, 0.95f, 0.7f, 1), "%s", e.message.c_str());
            for (auto& r : e.results) ImGui::TextDisabled("%s", fs::u8path(r).filename().u8string().c_str());
        }
        ImGui::Spacing();
        if (ImGui::Button(tr("Close"), ImVec2(S(110), 0))) {
            e.open = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!open) e.open = false;
}

// ---- Presets ---------------------------------------------------------------------------------------------

void App::drawPresetDialogs() {
    if (presetDlg_.open) {
        ImGui::OpenPopup("###mkpreset");
        centerNext(460, 0, ui_);
        std::string title = std::string(tr("Create Preset")) + "###mkpreset";
        bool open = true;
        if (ImGui::BeginPopupModal(title.c_str(), &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (escPressed()) { open = false; ImGui::CloseCurrentPopup(); }
            ImGui::PushTextWrapPos(S(440));
            ImGui::TextWrapped("%s", tr("A preset remembers the pixels of the chosen area. Later you can drop it back with right-click > Load Preset, exactly in the same place, as a new part (nothing gets replaced)."));
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            ImGui::Text("%s: %s (%d)", tr("Area"), presetDlg_.what.c_str(), (int)presetDlg_.rects.size());
            if (!ImGui::IsAnyItemActive() && !ImGui::IsMouseClicked(0)) ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(S(440));
            bool enter = ImGui::InputTextWithHint("##pname", tr("Preset name"), presetDlg_.name, sizeof presetDlg_.name, ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::RadioButton(tr("Copy what I see (all visible parts)"), &presetDlg_.source, 0);
            ImGui::RadioButton(tr("Copy only the active part"), &presetDlg_.source, 1);
            ImGui::Spacing();
            bool ok = presetDlg_.name[0] != 0;
            if (!ok) ImGui::BeginDisabled();
            if (ImGui::Button(tr("Save preset"), ImVec2(S(130), 0)) || (enter && ok)) {
                const Image* src = presetDlg_.source == 1 ? doc_->partImage(doc_->activePart) : &doc_->composite();
                if (src) {
                    Preset p = makePreset(presetDlg_.name, *doc_, *src, presetDlg_.rects);
                    std::error_code ec;
                    fs::create_directories(presetDir(), ec);
                    std::string base = sanitizeFileName(p.name);
                    fs::path path = fs::u8path(presetDir()) / fs::u8path(base + kPresetExt);
                    for (int i = 2; fs::exists(path, ec); i++) path = fs::u8path(presetDir()) / fs::u8path(base + "_" + std::to_string(i) + kPresetExt);
                    std::string err;
                    if (savePreset(path.u8string(), p, &err)) {
                        refreshPresets();
                        notify(std::string(tr("Preset saved: ")) + p.name);
                    } else {
                        showInfo(tr("Could not save preset"), err);
                    }
                }
                presetDlg_.open = false;
                ImGui::CloseCurrentPopup();
            }
            if (!ok) ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button(tr("Cancel"), ImVec2(S(110), 0))) {
                presetDlg_.open = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (!open) presetDlg_.open = false;
    }
    if (showPresetMgr_) {
        centerNext(520, 420, ui_);
        std::string title = std::string(tr("Presets")) + "###presetmgr";
        if (ImGui::Begin(title.c_str(), &showPresetMgr_, ImGuiWindowFlags_NoCollapse)) {
            ImGui::TextWrapped("%s", tr("Your custom presets. Right-click on the skin > Load Preset to use them. Presets can be shared: drop a .skpreset file onto the window to import it."));
            ImGui::Separator();
            if (presets_.empty()) ImGui::TextDisabled("%s", tr("No presets yet. Select an area, then right-click > Create Preset."));
            int del = -1;
            for (size_t i = 0; i < presets_.size(); i++) {
                ImGui::PushID((int)i);
                ImGui::AlignTextToFramePadding();
                ImGui::Text("%s", presets_[i].name.c_str());
                ImGui::SameLine(ImGui::GetWindowWidth() - S(230));
                if (ImGui::Button(tr("Load"))) opLoadPreset(presets_[i]);
                ImGui::SameLine();
                if (ImGui::Button(tr("Delete"))) del = (int)i;
                ImGui::PopID();
            }
            if (del >= 0) {
                std::error_code ec;
                fs::remove(fs::u8path(presets_[del].path), ec);
                refreshPresets();
            }
            ImGui::Separator();
            if (ImGui::Button(tr("Open presets folder"))) {
                std::error_code ec;
                fs::create_directories(presetDir(), ec);
                platform::openFolder(presetDir());
            }
        }
        ImGui::End();
    }
}

// ---- Import image (paste / drag & drop) -----------------------------------------------------------------------

void App::drawImportDialog() {
    ImportDialog& d = importDlg_;
    if (!d.open) return;
    ImGui::OpenPopup("###import");
    centerNext(820, 620, ui_);
    std::string title = std::string(tr("Import image: choose the part you want")) + "###import";
    bool open = true;
    if (ImGui::BeginPopupModal(title.c_str(), &open)) {
        if (escPressed()) { open = false; ImGui::CloseCurrentPopup(); }
        ImGui::TextWrapped("%s", tr("Drag a rectangle over the area you want. Then place it on the skin, where you can move and scale it like a picture."));
        ImVec2 avail = ImGui::GetContentRegionAvail();
        ImVec2 area(avail.x, avail.y - S(54));
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##imgarea", area, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        bool hov = ImGui::IsItemHovered();
        ImGuiIO& io = ImGui::GetIO();
        if (d.fit) {
            d.zoom = std::min(area.x / d.img.w, area.y / d.img.h) * 0.96f;
            d.pan = ImVec2(0, 0);
            d.fit = false;
        }
        ImVec2 o(p0.x + area.x * 0.5f - d.img.w * d.zoom * 0.5f + d.pan.x, p0.y + area.y * 0.5f - d.img.h * d.zoom * 0.5f + d.pan.y);
        auto toImg = [&](ImVec2 s) { return ImVec2((s.x - o.x) / d.zoom, (s.y - o.y) / d.zoom); };
        if (hov && io.MouseWheel != 0) {
            ImVec2 before = toImg(io.MousePos);
            d.zoom = std::min(64.0f, std::max(0.05f, d.zoom * std::pow(1.15f, io.MouseWheel)));
            ImVec2 o2(io.MousePos.x - before.x * d.zoom, io.MousePos.y - before.y * d.zoom);
            d.pan.x = o2.x - (p0.x + area.x * 0.5f - d.img.w * d.zoom * 0.5f);
            d.pan.y = o2.y - (p0.y + area.y * 0.5f - d.img.h * d.zoom * 0.5f);
        }
        if (ImGui::IsItemActive() && (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || ImGui::IsMouseDown(ImGuiMouseButton_Right))) {
            d.pan.x += io.MouseDelta.x;
            d.pan.y += io.MouseDelta.y;
        }
        if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            d.dragging = true;
            ImVec2 t = toImg(io.MousePos);
            d.a = ImVec2(std::min(std::max(t.x, 0.0f), (float)d.img.w), std::min(std::max(t.y, 0.0f), (float)d.img.h));
            d.b = d.a;
            d.hasSel = false;
        }
        if (d.dragging) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                ImVec2 t = toImg(io.MousePos);
                d.b = ImVec2(std::min(std::max(t.x, 0.0f), (float)d.img.w), std::min(std::max(t.y, 0.0f), (float)d.img.h));
                d.hasSel = std::fabs(d.b.x - d.a.x) >= 1 && std::fabs(d.b.y - d.a.y) >= 1;
            } else {
                d.dragging = false;
            }
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(p0, ImVec2(p0.x + area.x, p0.y + area.y), true);
        dl->AddRectFilled(p0, ImVec2(p0.x + area.x, p0.y + area.y), IM_COL32(24, 26, 32, 255));
        ImVec2 e(o.x + d.img.w * d.zoom, o.y + d.img.h * d.zoom);
        if (!texChecker_.valid()) {
            texChecker_.create(2, 2, true, true);
            Image c(2, 2);
            c.at(0, 0) = c.at(1, 1) = Color(52, 56, 66, 255);
            c.at(1, 0) = c.at(0, 1) = Color(64, 69, 81, 255);
            texChecker_.upload(c);
        }
        dl->AddImage(texChecker_.tid(), o, e, ImVec2(0, 0), ImVec2((e.x - o.x) / (2 * S(9)), (e.y - o.y) / (2 * S(9))));
        dl->AddImage(d.tex.tid(), o, e);
        float sx0 = 0, sy0 = 0, sx1 = (float)d.img.w, sy1 = (float)d.img.h;
        if (d.hasSel) {
            sx0 = std::floor(std::min(d.a.x, d.b.x));
            sy0 = std::floor(std::min(d.a.y, d.b.y));
            sx1 = std::ceil(std::max(d.a.x, d.b.x));
            sy1 = std::ceil(std::max(d.a.y, d.b.y));
            ImVec2 sa(o.x + sx0 * d.zoom, o.y + sy0 * d.zoom), sb(o.x + sx1 * d.zoom, o.y + sy1 * d.zoom);
            ImU32 shade = IM_COL32(0, 0, 0, 140);
            dl->AddRectFilled(o, ImVec2(e.x, sa.y), shade);
            dl->AddRectFilled(ImVec2(o.x, sb.y), e, shade);
            dl->AddRectFilled(ImVec2(o.x, sa.y), ImVec2(sa.x, sb.y), shade);
            dl->AddRectFilled(ImVec2(sb.x, sa.y), ImVec2(e.x, sb.y), shade);
            dl->AddRect(sa, sb, IM_COL32(0, 0, 0, 255), 0, 0, 3.0f);
            dl->AddRect(sa, sb, IM_COL32(130, 240, 190, 255), 0, 0, 1.5f);
        }
        dl->PopClipRect();
        ImGui::Text("%s: %d x %d    %s: %d x %d", tr("Image"), d.img.w, d.img.h, tr("Selected"), (int)(sx1 - sx0), (int)(sy1 - sy0));
        ImGui::SameLine(area.x - S(470));
        if (ImGui::Button(tr("Place on skin"), ImVec2(S(130), 0))) {
            IRect r((int)sx0, (int)sy0, (int)(sx1 - sx0), (int)(sy1 - sy0));
            Image crop = d.img.crop(r);
            d.open = false;
            ImGui::CloseCurrentPopup();
            beginFloating(std::move(crop), d.name);
            d.tex.destroy();
            ImGui::EndPopup();
            return;
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Open as new skin"), ImVec2(S(150), 0))) {
            Image img = d.img;
            std::string nm = fs::u8path(d.name).stem().u8string();
            d.open = false;
            ImGui::CloseCurrentPopup();
            confirmDiscard([this, img, nm] {
                std::string note;
                auto nd = Document::fromSkinImage(img, nm.empty() ? "Imported skin" : nm, &note);
                setDocument(std::move(nd), "");
                forceModified_ = true;
                if (!note.empty()) showInfo(tr("Skin imported"), tr(note.c_str()));
            });
            ImGui::EndPopup();
            return;
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Cancel"), ImVec2(S(100), 0))) {
            d.open = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!open) d.open = false;
}

// ---- Color reference picker -----------------------------------------------------------------------------------

void App::openColorRef(Image img) {
    colorRef_ = ColorRefDialog();
    colorRef_.open = true;
    colorRef_.img = std::move(img);
    colorRef_.tex.create(colorRef_.img.w, colorRef_.img.h, true, false);
    colorRef_.tex.upload(colorRef_.img);
}

void App::drawColorRefDialog() {
    ColorRefDialog& d = colorRef_;
    if (!d.open) return;
    ImGui::OpenPopup("###colorref");
    centerNext(760, 600, ui_);
    std::string title = std::string(tr("Pick a color from the image")) + "###colorref";
    bool open = true;
    if (ImGui::BeginPopupModal(title.c_str(), &open)) {
        if (escPressed()) { open = false; ImGui::CloseCurrentPopup(); }
        ImGui::TextWrapped("%s", tr("Click on the image to take that color. The window closes right after. Wheel = zoom, right-drag = move."));
        ImVec2 avail = ImGui::GetContentRegionAvail();
        ImVec2 area(avail.x, avail.y - S(8));
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##refarea", area, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        bool hov = ImGui::IsItemHovered();
        ImGuiIO& io = ImGui::GetIO();
        if (d.fit) {
            d.zoom = std::min(area.x / d.img.w, area.y / d.img.h) * 0.98f;
            d.pan = ImVec2(0, 0);
            d.fit = false;
        }
        ImVec2 o(p0.x + area.x * 0.5f - d.img.w * d.zoom * 0.5f + d.pan.x, p0.y + area.y * 0.5f - d.img.h * d.zoom * 0.5f + d.pan.y);
        if (hov && io.MouseWheel != 0) {
            ImVec2 before((io.MousePos.x - o.x) / d.zoom, (io.MousePos.y - o.y) / d.zoom);
            d.zoom = std::min(64.0f, std::max(0.05f, d.zoom * std::pow(1.15f, io.MouseWheel)));
            ImVec2 o2(io.MousePos.x - before.x * d.zoom, io.MousePos.y - before.y * d.zoom);
            d.pan.x = o2.x - (p0.x + area.x * 0.5f - d.img.w * d.zoom * 0.5f);
            d.pan.y = o2.y - (p0.y + area.y * 0.5f - d.img.h * d.zoom * 0.5f);
        }
        if (ImGui::IsItemActive() && (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || ImGui::IsMouseDown(ImGuiMouseButton_Right))) {
            d.pan.x += io.MouseDelta.x;
            d.pan.y += io.MouseDelta.y;
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(p0, ImVec2(p0.x + area.x, p0.y + area.y), true);
        ImVec2 e(o.x + d.img.w * d.zoom, o.y + d.img.h * d.zoom);
        dl->AddRectFilled(p0, ImVec2(p0.x + area.x, p0.y + area.y), IM_COL32(24, 26, 32, 255));
        dl->AddImage(d.tex.tid(), o, e);
        if (hov) {
            int ix = (int)std::floor((io.MousePos.x - o.x) / d.zoom), iy = (int)std::floor((io.MousePos.y - o.y) / d.zoom);
            if (d.img.inside(ix, iy)) {
                Color c = d.img.at(ix, iy);
                ImVec2 a(o.x + ix * d.zoom, o.y + iy * d.zoom);
                dl->AddRect(a, ImVec2(a.x + d.zoom, a.y + d.zoom), IM_COL32(255, 255, 255, 255), 0, 0, 2.0f);
                ImVec2 pv(io.MousePos.x + S(18), io.MousePos.y + S(18));
                dl->AddRectFilled(pv, ImVec2(pv.x + S(30), pv.y + S(30)), col32(Color(c.r, c.g, c.b, 255)));
                dl->AddRect(pv, ImVec2(pv.x + S(30), pv.y + S(30)), IM_COL32(255, 255, 255, 255), 0, 0, 2.0f);
                dl->AddText(ImVec2(pv.x + S(36), pv.y + S(6)), IM_COL32(255, 255, 255, 255), colorToHex(c, false).c_str());
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    setPrimary(Color(c.r, c.g, c.b, 255), true);
                    d.open = false;
                    dl->PopClipRect();
                    ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                    d.tex.destroy();
                    return;
                }
            }
        }
        dl->PopClipRect();
        ImGui::EndPopup();
    }
    if (!open) {
        d.open = false;
        d.tex.destroy();
    }
}

// ---- Welcome / features overview ----------------------------------------------------------------------------------

void App::drawWelcome() {
    if (!showWelcome_) return;
    ImGui::OpenPopup("###welcome");
    centerNext(820, 640, ui_);
    std::string title = std::string(tr("Welcome to SkinEditor")) + "###welcome";
    bool open = true;
    if (ImGui::BeginPopupModal(title.c_str(), &open)) {
        if (escPressed()) { open = false; ImGui::CloseCurrentPopup(); }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float lh = S(64);
        if (logo_.valid()) dl->AddImage(logo_.tid(), p, ImVec2(p.x + lh, p.y + lh));
        ImGui::SetCursorScreenPos(ImVec2(p.x + lh + S(14), p.y + S(2)));
        ImGui::BeginGroup();
        ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.7f, 1), "SkinEditor  v%s", SKINEDITOR_VERSION);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + S(640));
        ImGui::TextWrapped("%s", tr("The free skin editor made for roleplay creators: fast, HD, with a 3D view and a history that never loses your work. Here is everything it can do."));
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + lh + S(10)));

        struct Item {
            const char* title;
            const char* text;
        };
        static const Item essentials[] = {
            {"HD skins up to 1024 x 1024", "Start from Classic (64), Bedrock (128), Super HD (256) or Ultra HD (512), or pick any size up to 1024. Export as PNG."},
            {"Draw with real tools", "Pencil, Brush (like Paint.NET), Bucket, Eraser and Line. Hold Shift with the Bucket and drag to fill any shape you draw."},
            {"WYSIWYG 3D editor", "Paint directly on the real 3D model and see exactly what you get, from every angle. The flat 2D skin is always there for precise work: Tab swaps the two views."},
            {"Full color control", "Color wheel, saturation, transparency, paste any HEX code, and a color picker right on the skin."},
            {"Every layer of the skin", "Edit the base skin and the outer layer. Hide layers with the eye, or hold a layer to focus only on it."},
            {"One .skineditor file", "Everything lives in a single file (parts, history, maximum resolution) so you can open it on any PC."},
            {"Export one size or many", "Export the skin as a single PNG or in as many resolutions as you want at once."},
        };
        static const Item useful[] = {
            {"BetterUndo", "Tools > BetterUndo shows every action. Click one to travel there. Nothing is ever deleted. Turn on Roads to also keep alternative versions as named Roads."},
            {"Parts (layers)", "Create hair, eyes, clothes... as separate parts, reorder them, change opacity and blend mode, like layers in Paint.NET."},
            {"Smart Parts", "Put the eyes under the hair: the hair keeps its color but hints at the eyes below, as if it were hiding them."},
            {"Custom Presets", "Select areas, right-click > Create Preset. Later right-click > Load Preset puts it back in the same place, resized if needed, without replacing anything."},
            {"Gradient zones", "Select a zone (in 2D or directly on the 3D model), then pick Gradient: colors, angle, shape, bands and more, previewed live on the model. It can even run continuously across the whole body."},
            {"Guides for perfect faces", "The Guide tool draws mirrored guide lines on any face, with ready-made templates for eyes, so both eyes always line up instead of ending up crooked."},
            {"Select on the 3D model", "With the Select tool, drag a rectangle on any face of the 3D model, or click a face to select all of it."},
            {"Dual Mode", "Draw on one side and the same strokes appear mirrored on the other side of the model (left <-> right)."},
            {"Precision", "Hold Shift with Pencil or Brush: your wobbly line becomes perfectly straight from where you started."},
            {"Paste or drop an image", "Paste or drag any picture, choose the area you like, then place and resize it on the skin as a new part."},
            {"Colors from pictures", "Drop an image on the color panel and click anywhere on it to take that color."},
        };
        static const Item comforts[] = {
            {"Easy keyboard shortcuts", "P B G E L I S V for the tools, D for Dual Mode, X swaps colors, [ ] changes the size, Ctrl+Z / Ctrl+Y for undo."},
            {"Mouse navigation", "Wheel to zoom, middle button (or Space + drag) to move around, right-drag to rotate the 3D model."},
            {"Grid and guides", "Pixel grid (Ctrl+G), face borders, center lines (Ctrl+Shift+G) and center points, on the 3D model and on the 2D skin. See the View menu."},
            {"Erase while drawing", "Hold Ctrl while using Pencil, Brush or Line to erase like a brush. Alt+click picks a color."},
            {"Quick tutorial", "A short skippable tour the first time. Open it again any time from Tools > App Tutorial."},
            {"English and Italiano", "Change the language from View > Language."},
            {"Automatic updates", "SkinEditor checks GitHub for new versions and can update itself."},
            {"Free, forever", "No ads, no popups asking for money, no accounts. Open source."},
        };
        if (ImGui::BeginTabBar("##welcometabs")) {
            auto page = [&](const char* name, const Item* items, int n) {
                if (ImGui::BeginTabItem(name)) {
                    ImGui::BeginChild("##wpage", ImVec2(0, -S(86)), false);
                    for (int i = 0; i < n; i++) {
                        ImGui::TextColored(ImVec4(0.55f, 0.95f, 0.75f, 1), "%s", tr(items[i].title));
                        ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - S(8));
                        ImGui::TextWrapped("%s", tr(items[i].text));
                        ImGui::PopTextWrapPos();
                        ImGui::Spacing();
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }
            };
            page(tr("Essentials"), essentials, (int)(sizeof essentials / sizeof essentials[0]));
            page(tr("Useful"), useful, (int)(sizeof useful / sizeof useful[0]));
            page(tr("Comforts"), comforts, (int)(sizeof comforts / sizeof comforts[0]));
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        ImGui::Checkbox(tr("Show this window at startup"), &cfg_.showWelcome);
        bool startTour = false, close = false;
        if (ImGui::Button(tr("Take the quick tour"), ImVec2(S(190), S(30)))) {
            startTour = true;
            close = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Let's start drawing!"), ImVec2(S(190), S(30)))) close = true;
        if (!cfg_.tutorialDone) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", tr("First time? The 1-minute tour is skippable."));
        }
        if (close) {
            showWelcome_ = false;
            welcomeShownThisRun_ = true;
            ImGui::CloseCurrentPopup();
            if (startTour || !cfg_.tutorialDone) startTutorial();
        }
        ImGui::EndPopup();
    }
    if (!open) {
        showWelcome_ = false;
        if (!cfg_.tutorialDone) startTutorial();
    }
}

// ---- Preferences / About ----------------------------------------------------------------------------------------------

void App::drawPreferences() {
    if (!showPrefs_) return;
    ImGui::OpenPopup("###prefs");
    centerNext(520, 0, ui_);
    std::string title = std::string(tr("Preferences")) + "###prefs";
    bool open = true;
    if (ImGui::BeginPopupModal(title.c_str(), &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (escPressed()) { open = false; ImGui::CloseCurrentPopup(); }
        int lang = language() == Lang::Italian ? 1 : 0;
        const char* langs[] = {"English", "Italiano"};
        ImGui::SetNextItemWidth(S(220));
        if (ImGui::Combo(trId("Language", "plang"), &lang, langs, 2)) {
            setLanguage(lang == 1 ? Lang::Italian : Lang::English);
            cfg_.language = langCode(language());
        }
        ImGui::Checkbox(trId("Check for updates at startup", "pcu"), &cfg_.checkUpdates);
        ImGui::Checkbox(trId("Download updates automatically in the background", "pau"), &cfg_.autoDownload);
        ImGui::Checkbox(trId("Show the features window at startup", "pwl"), &cfg_.showWelcome);
        ImGui::Checkbox(trId("Pixel grid", "pgr"), &cfg_.showGrid);
        ImGui::Checkbox(trId("Face guides", "pgu"), &cfg_.showGuides);
        ImGui::Spacing();
        ImGui::Checkbox(trId("Show what I am editing on Discord (Rich Presence)", "pdc"), &cfg_.discordPresence);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("Shows the name of the file, the time spent and a link to the app on your Discord profile. Only while Discord is running on this computer."));
        if (cfg_.discordPresence) {
            static char idBuf[40];
            static bool idInit = false;
            if (!idInit) {
                std::snprintf(idBuf, sizeof idBuf, "%s", cfg_.discordClientId.c_str());
                idInit = true;
            }
            ImGui::SetNextItemWidth(S(220));
            if (ImGui::InputTextWithHint(trId("Discord application ID", "pdid"), discordId().c_str(), idBuf, sizeof idBuf, ImGuiInputTextFlags_CharsDecimal))
                cfg_.discordClientId = idBuf;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tr("Optional. Leave empty to use the one built into the app. Create your own at discord.com/developers."));
            ImGui::TextDisabled("%s", discordId().empty() ? tr("No Discord application ID set: the presence is off.")
                                                         : (discord_ && discord_->connected() ? tr("Connected to Discord.") : tr("Waiting for Discord...")));
        }
        ImGui::Spacing();
        ImGui::TextDisabled("%s: %s", tr("Settings folder"), platform::dataDir().c_str());
        if (ImGui::SmallButton(tr("Open settings folder"))) platform::openFolder(platform::dataDir());
        ImGui::Spacing();
        if (ImGui::Button(tr("Close"), ImVec2(S(110), 0))) {
            showPrefs_ = false;
            saveSettings();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!open) {
        showPrefs_ = false;
        saveSettings();
    }
}

void App::drawAbout() {
    if (!showAbout_) return;
    ImGui::OpenPopup("###about");
    centerNext(480, 0, ui_);
    std::string title = std::string(tr("About SkinEditor")) + "###about";
    bool open = true;
    if (ImGui::BeginPopupModal(title.c_str(), &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (escPressed()) { open = false; ImGui::CloseCurrentPopup(); }
        if (logo_.valid()) {
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - S(96)) * 0.5f);
            ImGui::Image(logo_.tid(), ImVec2(S(96), S(96)));
        }
        ImGui::PushTextWrapPos(S(440));
        ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.7f, 1), "SkinEditor %s", SKINEDITOR_VERSION);
        ImGui::TextWrapped("%s", tr("A free, open-source editor for HD Minecraft skins. Born to make skins for a roleplay series, because every other editor felt clumsy."));
        ImGui::Spacing();
        ImGui::TextDisabled("%s", tr("Licensed under the GNU AGPL v3. Built with Dear ImGui, GLFW and stb."));
        ImGui::TextDisabled("%s", tr("Not affiliated with Mojang Studios or Microsoft. Minecraft is a trademark of Mojang Studios."));
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (ImGui::Button(tr("Open the GitHub page"))) platform::openUrl(std::string("https://github.com/") + SKINEDITOR_REPO);
        ImGui::SameLine();
        if (ImGui::Button(tr("Close"), ImVec2(S(100), 0))) {
            showAbout_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!open) showAbout_ = false;
}

void App::drawToasts() {
    const double now = ImGui::GetTime();
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [&](const Toast& t) { return t.until < now; }), toasts_.end());
    if (toasts_.empty()) return;
    ImGuiViewport* vp = ImGui::GetMainViewport();
    float y = vp->WorkPos.y + vp->WorkSize.y - S(48);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    for (int i = (int)toasts_.size() - 1; i >= 0; i--) {
        const std::string& t = toasts_[i].text;
        float fade = (float)std::min(1.0, (toasts_[i].until - now) * 2.0);
        ImVec2 ts = ImGui::CalcTextSize(t.c_str());
        float w = ts.x + S(32), h = ts.y + S(18);
        float x = vp->WorkPos.x + (vp->WorkSize.x - w) * 0.5f;
        dl->AddRectFilled(ImVec2(x, y - h), ImVec2(x + w, y), IM_COL32(20, 24, 32, (int)(235 * fade)), S(8));
        dl->AddRect(ImVec2(x, y - h), ImVec2(x + w, y), IM_COL32(110, 230, 175, (int)(220 * fade)), S(8), 0, 1.5f);
        dl->AddText(ImVec2(x + S(16), y - h + S(9)), IM_COL32(240, 245, 250, (int)(255 * fade)), t.c_str());
        y -= h + S(8);
    }
}

}  // namespace sk
