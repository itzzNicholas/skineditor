// Skippable first-run tour (Tools > App Tutorial / F1 shows it again).
#include <algorithm>
#include <cmath>

#include "app.h"

namespace sk {

namespace {
const TutorialStep kSteps[] = {
    {"", "Hi! Quick tour (about a minute)", "I will point at the main places of SkinEditor. You can skip any time with the Skip button or the Esc key, and see this again from Tools > App Tutorial."},
    {"tools", "Your tools", "Pencil (P), Brush (B), Bucket (G), Eraser (E) and Line (L). Hold Shift with the Bucket and drag to draw the area you want to fill, release to fill it. Dual Mode (D) mirrors everything to the other side of the model."},
    {"tools", "Gradients and guides", "Select a zone (even on the 3D model) and pick Gradient to fill it with a fully adjustable gradient. The Guide tool (U) draws mirrored lines on a face, so eyes and details are placed perfectly."},
    {"colors", "Colors", "Pick any color with the wheel, set transparency, or paste a HEX code. Drop an image on this panel to pick colors from it. Alt+click on the skin picks a color too."},
    {"view3d", "Your skin in 3D", "This is the heart of SkinEditor: paint directly on the real model and see the result as you draw. Right-drag rotates, middle-drag moves, wheel zooms. The white ring shows exactly where your brush will land. Use the buttons on top for camera views, a pixel grid, center lines and center points."},
    {"canvas", "The flat skin", "The flat texture is here for precise work. Click the swap button (or press Tab) to make it the big view. Wheel zooms, middle button (or Space + drag) moves around, Shift draws a straight line, right-click opens presets and selections."},
    {"layers", "Skin layers", "Base skin and outer layer (hat, jacket, sleeves, pants). Click the eye to hide a layer. HOLD a row for a moment to focus on just that layer; click another row or hold again to go back."},
    {"parts", "Parts", "Parts work like layers in Paint.NET: hair, eyes, clothes... reorder them and set opacity. Smart Parts make hair hint at the eyes under it, with the right colors."},
    {"menu_tools", "BetterUndo and more", "Tools > BetterUndo shows every action you made. Click one to go back. Nothing is ever lost. Want alternative versions? Turn on Roads in that window and every edit from the past starts a named Road."},
    {"menu_file", "Save and export", "Save a .skineditor file to keep everything (parts, history, resolution). Export PNGs in one or many sizes from here."},
    {"", "You are ready!", "Have fun! Tip: paste (Ctrl+V) or drag any picture into the window to place it on your skin."},
};
constexpr int kStepCount = (int)(sizeof kSteps / sizeof kSteps[0]);
}  // namespace

void App::startTutorial() {
    tutorialActive_ = true;
    tutorialStep_ = 0;
}

void App::drawTutorial() {
    if (!tutorialActive_) return;
    if (showWelcome_) return;  // wait for the welcome window to close
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const TutorialStep& st = kSteps[std::min(tutorialStep_, kStepCount - 1)];
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImVec2 vmin = vp->Pos, vmax(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);

    bool hasAnchor = false;
    ImRect hole;
    if (st.anchor[0]) {
        auto it = anchors_.find(st.anchor);
        if (it != anchors_.end() && it->second.GetWidth() > 2) {
            hole = it->second;
            hole.Expand(S(4));
            hasAnchor = true;
        }
    }
    ImU32 shade = IM_COL32(6, 8, 12, 150);
    if (hasAnchor) {
        dl->AddRectFilled(vmin, ImVec2(vmax.x, hole.Min.y), shade);
        dl->AddRectFilled(ImVec2(vmin.x, hole.Max.y), vmax, shade);
        dl->AddRectFilled(ImVec2(vmin.x, hole.Min.y), ImVec2(hole.Min.x, hole.Max.y), shade);
        dl->AddRectFilled(ImVec2(hole.Max.x, hole.Min.y), ImVec2(vmax.x, hole.Max.y), shade);
        float pulse = 0.5f + 0.5f * std::sin((float)ImGui::GetTime() * 4.0f);
        dl->AddRect(hole.Min, hole.Max, IM_COL32(120, 245, 185, (int)(150 + 105 * pulse)), S(4), 0, S(2.5f));
    } else {
        dl->AddRectFilled(vmin, vmax, shade);
    }

    // card placement: next to the highlighted area, kept inside the window
    float cw = S(380);
    ImVec2 pos(vmin.x + (vp->Size.x - cw) * 0.5f, vmin.y + vp->Size.y * 0.3f);
    if (hasAnchor) {
        float cx = hole.Max.x + S(14);
        if (cx + cw > vmax.x - S(8)) cx = hole.Min.x - cw - S(14);
        if (cx < vmin.x + S(8)) {  // anchor is wide: put the card below/above it
            cx = std::min(std::max(hole.Min.x, vmin.x + S(8)), vmax.x - cw - S(8));
            pos = ImVec2(cx, hole.Max.y + S(14));
            if (pos.y + S(190) > vmax.y) pos.y = std::max(vmin.y + S(40), hole.Min.y - S(200));
        } else {
            pos = ImVec2(cx, std::min(std::max(hole.Min.y, vmin.y + S(40)), vmax.y - S(230)));
        }
    }
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(cw, 0));
    ImGui::SetNextWindowFocus();
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(16), S(14)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, S(10));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.45f, 0.95f, 0.7f, 0.9f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
    bool finish = false;
    if (ImGui::Begin("##tutorial", nullptr, fl)) {
        ImGui::TextColored(ImVec4(0.55f, 0.97f, 0.78f, 1), "%s", tr(st.title));
        ImGui::SameLine(cw - S(80));
        ImGui::TextDisabled("%d / %d", tutorialStep_ + 1, kStepCount);
        ImGui::Separator();
        ImGui::PushTextWrapPos(cw - S(20));
        ImGui::TextWrapped("%s", tr(st.text));
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        bool last = tutorialStep_ >= kStepCount - 1;
        if (ImGui::Button(tr("Skip"), ImVec2(S(80), 0))) finish = true;
        ImGui::SameLine(cw - S(190));
        if (tutorialStep_ == 0) ImGui::BeginDisabled();
        if (ImGui::Button(tr("Previous"), ImVec2(S(80), 0))) tutorialStep_--;
        if (tutorialStep_ == 0) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(last ? tr("Done") : tr("Next"), ImVec2(S(80), 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter)) {
            if (last) finish = true;
            else tutorialStep_++;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) finish = true;
    if (finish) {
        tutorialActive_ = false;
        cfg_.tutorialDone = true;
        saveSettings();
    }
}

}  // namespace sk
