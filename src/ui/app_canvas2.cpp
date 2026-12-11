// Canvas extras: right-click context menu (presets!) and the floating image transform.
#include <algorithm>
#include <cmath>

#include "app.h"

namespace sk {

void App::drawContextMenu() {
    if (openContext_) {
        refreshPresets();
        ImGui::OpenPopup("canvasctx");
        openContext_ = false;
    }
    if (!ImGui::BeginPopup("canvasctx")) return;
    const int x = (int)ctxTexel_.x, y = (int)ctxTexel_.y;
    const SkinMap& m = doc_->map();
    const int box = m.boxAt(x, y);
    if (box >= 0) {
        std::string lbl = std::string(tr("Select")) + " " + tr(doc_->layout().box(box).name);
        if (ImGui::MenuItem(lbl.c_str())) sel_ = {m.boxRectPx(box)};
        std::string lbl2 = std::string(tr("Add to selection")) + ": " + tr(doc_->layout().box(box).name);
        if (ImGui::MenuItem(lbl2.c_str())) sel_.push_back(m.boxRectPx(box));
        std::string lbl3 = std::string(tr("Select face")) + ": " + tr(faceName((Face)m.faceAt(x, y)));
        if (ImGui::MenuItem(lbl3.c_str())) sel_ = {m.faceRectAt(x, y)};
        ImGui::Separator();
    }
    if (ImGui::MenuItem(tr("Create Preset..."), nullptr, false, !sel_.empty() || box >= 0)) opCreatePreset();
    if (ImGui::BeginMenu(tr("Load Preset"))) {
        if (presets_.empty()) ImGui::TextDisabled("%s", tr("No presets yet. Right-click > Create Preset."));
        for (auto& p : presets_)
            if (ImGui::MenuItem(p.name.c_str())) opLoadPreset(p);
        ImGui::Separator();
        if (ImGui::MenuItem(tr("Manage presets..."))) showPresetMgr_ = true;
        ImGui::EndMenu();
    }
    ImGui::Separator();
    if (ImGui::MenuItem(tr("Copy"), "Ctrl+C")) opCopy(false);
    if (ImGui::MenuItem(tr("Paste"), "Ctrl+V")) pasteFromClipboard();
    if (ImGui::MenuItem(tr("Selection to new part"), "Ctrl+J", false, !sel_.empty())) opSelectionToPart(true);
    if (ImGui::MenuItem(tr("Clear selection area"), "Del", false, !sel_.empty())) opClearSelection();
    if (ImGui::MenuItem(tr("Deselect"), "Esc", false, !sel_.empty())) sel_.clear();
    ImGui::Separator();
    if (ImGui::MenuItem(tr("Pick color here"), "I")) {
        Color c = pickAt(x, y);
        if (c.a) setPrimary(c, true);
    }
    ImGui::EndPopup();
}

void App::drawFloatingOverlay(ImDrawList* dl, const ImVec2& origin) {
    if (!float_.active) return;
    if (float_.texDirty || !float_.tex.valid()) {
        float_.tex.create(float_.src.w, float_.src.h, true, false);
        float_.tex.upload(float_.src);
        float_.texDirty = false;
    }
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 a(origin.x + float_.x * zoom_, origin.y + float_.y * zoom_);
    ImVec2 b(a.x + float_.w * zoom_, a.y + float_.h * zoom_);
    ImVec2 uv0(float_.flipH ? 1.0f : 0.0f, float_.flipV ? 1.0f : 0.0f), uv1(float_.flipH ? 0.0f : 1.0f, float_.flipV ? 0.0f : 1.0f);
    dl->AddImage(float_.tex.tid(), a, b, uv0, uv1);
    const ImVec2 corners[4] = {a, ImVec2(b.x, a.y), ImVec2(a.x, b.y), b};
    // hit testing
    const float hs = S(8);
    if (canvasHovered_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && float_.drag == 0) {
        for (int i = 0; i < 4; i++) {
            if (std::fabs(io.MousePos.x - corners[i].x) <= hs && std::fabs(io.MousePos.y - corners[i].y) <= hs) float_.drag = 2 + i;
        }
        if (float_.drag == 0 && io.MousePos.x >= a.x && io.MousePos.x <= b.x && io.MousePos.y >= a.y && io.MousePos.y <= b.y) float_.drag = 1;
        if (float_.drag) {
            float_.dragStart = io.MousePos;
            float_.rectStart = ImVec2(float_.x, float_.y);
            float_.rectStartW = float_.w;
            float_.rectStartH = float_.h;
        }
    }
    if (float_.drag) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            float dx = (io.MousePos.x - float_.dragStart.x) / zoom_, dy = (io.MousePos.y - float_.dragStart.y) / zoom_;
            if (float_.drag == 1) {
                float_.x = std::round(float_.rectStart.x + dx);
                float_.y = std::round(float_.rectStart.y + dy);
            } else {
                const bool left = float_.drag == 2 || float_.drag == 4, top = float_.drag == 2 || float_.drag == 3;
                float nw = float_.rectStartW + (left ? -dx : dx), nh = float_.rectStartH + (top ? -dy : dy);
                const bool lock = float_.lockAspect != io.KeyShift;
                if (lock) {
                    float s = std::max(nw / float_.rectStartW, nh / float_.rectStartH);
                    nw = float_.rectStartW * s;
                    nh = float_.rectStartH * s;
                }
                nw = std::max(1.0f, std::round(nw));
                nh = std::max(1.0f, std::round(nh));
                float_.x = left ? float_.rectStart.x + float_.rectStartW - nw : float_.rectStart.x;
                float_.y = top ? float_.rectStart.y + float_.rectStartH - nh : float_.rectStart.y;
                float_.w = nw;
                float_.h = nh;
            }
            ImGui::SetMouseCursor(float_.drag == 1 ? ImGuiMouseCursor_ResizeAll : ((float_.drag == 2 || float_.drag == 5) ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW));
        } else {
            float_.drag = 0;
        }
    }
    // frame + handles
    dl->AddRect(a, b, IM_COL32(0, 0, 0, 230), 0, 0, 3.0f);
    dl->AddRect(a, b, IM_COL32(120, 230, 180, 255), 0, 0, 1.5f);
    for (auto& c : corners) {
        dl->AddRectFilled(ImVec2(c.x - hs * 0.6f, c.y - hs * 0.6f), ImVec2(c.x + hs * 0.6f, c.y + hs * 0.6f), IM_COL32(255, 255, 255, 255));
        dl->AddRect(ImVec2(c.x - hs * 0.6f, c.y - hs * 0.6f), ImVec2(c.x + hs * 0.6f, c.y + hs * 0.6f), IM_COL32(0, 0, 0, 255));
    }
}

void App::drawFloatingBar() {
    if (!float_.active) return;
    ImGui::SetNextWindowPos(ImVec2(canvasPos_.x + canvasSize_.x * 0.5f, canvasPos_.y + canvasSize_.y - S(14)), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGuiWindowFlags fl = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar;
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.12f, 0.14f, 0.18f, 0.97f));
    ImGui::Begin("##floatbar", nullptr, fl);
    ImGui::TextColored(ImVec4(0.45f, 0.9f, 0.7f, 1), "%s", tr("Placing image"));
    ImGui::SameLine();
    ImGui::TextDisabled("%s", tr("drag to move, drag the corners to scale"));
    int w = (int)std::lround(float_.w), h = (int)std::lround(float_.h);
    ImGui::SetNextItemWidth(S(90));
    bool cw = ImGui::InputInt(trId("Width", "fw"), &w, 1, 8);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(S(90));
    bool ch = ImGui::InputInt(trId("Height", "fh"), &h, 1, 8);
    if (cw) {
        w = std::max(1, std::min(w, 4096));
        float_.h = float_.lockAspect ? std::max(1.0f, std::round(w * (float)float_.src.h / float_.src.w)) : float_.h;
        float_.w = (float)w;
    } else if (ch) {
        h = std::max(1, std::min(h, 4096));
        float_.w = float_.lockAspect ? std::max(1.0f, std::round(h * (float)float_.src.w / float_.src.h)) : float_.w;
        float_.h = (float)h;
    }
    ImGui::SameLine();
    ImGui::Checkbox(trId("Keep ratio", "kr"), &float_.lockAspect);
    ImGui::SameLine();
    if (ImGui::Button(trId("Flip H", "fliph"))) float_.flipH = !float_.flipH;
    ImGui::SameLine();
    if (ImGui::Button(trId("Flip V", "flipv"))) float_.flipV = !float_.flipV;
    ImGui::SameLine();
    if (ImGui::Button(trId("Original size", "orig"))) {
        float_.w = (float)float_.src.w;
        float_.h = (float)float_.src.h;
    }
    ImGui::SameLine();
    ImGui::Checkbox(trId("Smooth shrink", "sm"), &float_.smooth);
    ImGui::SameLine();
    if (ImGui::Button(trId("Apply (Enter)", "fa"))) applyFloating();
    ImGui::SameLine();
    if (ImGui::Button(trId("Cancel (Esc)", "fc"))) cancelFloating();
    ImGui::End();
    ImGui::PopStyleColor();
}

}  // namespace sk
