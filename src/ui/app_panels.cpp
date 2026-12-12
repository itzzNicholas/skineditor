// Menus, tool panel, options bar, color panel, status bar.
#include <algorithm>
#include <cmath>
#include <filesystem>

#include "app.h"

namespace fs = std::filesystem;

namespace sk {

static const char* kToolNames[kToolCount] = {"Pencil", "Brush", "Bucket", "Eraser", "Line", "Picker", "Select", "Move", "Gradient", "Guide"};
static const char* kToolKeys[kToolCount] = {"P", "B", "G", "E", "L", "I", "S", "V", "H", "U"};
static const char* kToolHelp[kToolCount] = {
    "Draws single pixels. Hold Shift for perfectly straight lines. Hold Ctrl to erase.",
    "Soft round brush like Paint.NET: great for details such as eyes. Shift = straight line, Ctrl = erase.",
    "Fills an area. Hold Shift and drag to draw any shape, release the mouse to fill it.",
    "Erases pixels (also available as Ctrl while using Pencil or Brush).",
    "Draws a straight line. Hold Shift to snap to 45 degrees.",
    "Picks a color from the skin (Alt+click works with any tool).",
    "Drag to select a rectangle. Shift adds another one. Right-click for presets.",
    "Moves the active part, or the selected area of it.",
    "Turns the selected area into a gradient. Select a zone first (in 2D or on the 3D model), then adjust colors, angle, shape and more.",
    "Places guide lines on a face, mirrored around its center: perfect for putting eyes and other features exactly where you want them.",
};

void App::setAnchor(const char* name, ImVec2 a, ImVec2 b) { anchors_[name] = ImRect(a, b); }

// ---- Tool icons (vector-drawn) ---------------------------------------------------------------------

void App::drawToolIcon(ImDrawList* dl, Tool t, ImVec2 c, float s, ImU32 col) {
    auto P = [&](float x, float y) { return ImVec2(c.x + (x - 12) * s / 24.0f, c.y + (y - 12) * s / 24.0f); };
    const float th = std::max(1.5f, s / 10.0f);
    switch (t) {
        case Tool::Pencil:
            dl->AddLine(P(8, 16), P(17.5, 6.5), col, th * 1.7f);
            dl->AddTriangleFilled(P(3.5, 20.5), P(5.2, 14), P(10, 18.8), col);
            dl->AddLine(P(18.6, 5.4), P(20, 4), IM_COL32(240, 130, 130, 255), th * 1.7f);
            break;
        case Tool::Brush:
            dl->AddLine(P(20, 4), P(12, 12), col, th * 1.3f);
            dl->AddCircleFilled(P(9, 15), s * 0.19f, col);
            dl->AddQuadFilled(P(10.5, 10.5), P(13.5, 13.5), P(11.8, 14.8), P(9.2, 12.2), col);
            dl->AddLine(P(4.5, 20.5), P(7, 18), col, th);
            break;
        case Tool::Bucket:
            dl->AddQuadFilled(P(4, 11), P(11, 4), P(19, 12), P(12, 19), col);
            dl->AddQuad(P(4, 11), P(11, 4), P(19, 12), P(12, 19), IM_COL32(0, 0, 0, 90), 1.0f);
            dl->PathArcTo(P(11, 4), s * 0.2f, 3.6f, 5.9f, 12);
            dl->PathStroke(col, 0, th);
            dl->AddCircleFilled(P(20.5, 17.5), s * 0.07f, col);
            dl->AddTriangleFilled(P(20.5, 12.5), P(18.8, 17), P(22.2, 17), col);
            break;
        case Tool::Eraser:
            dl->AddQuadFilled(P(3.5, 14), P(12, 5), P(20.5, 12), P(13, 20), col);
            dl->AddQuadFilled(P(3.5, 14), P(7.6, 9.8), P(16, 16.8), P(13, 20), IM_COL32(255, 160, 170, 255));
            dl->AddLine(P(10, 20.5), P(21, 20.5), col, th);
            break;
        case Tool::Line:
            dl->AddLine(P(5.5, 18.5), P(18.5, 5.5), col, th * 1.3f);
            dl->AddRectFilled(P(3, 16), P(8, 21), col);
            dl->AddRectFilled(P(16, 3), P(21, 8), col);
            break;
        case Tool::Picker:
            dl->AddLine(P(7, 17), P(14.5, 9.5), col, th * 1.4f);
            dl->AddTriangleFilled(P(3.5, 20.5), P(5, 15.5), P(8.5, 19), col);
            dl->AddCircleFilled(P(17.5, 6.5), s * 0.16f, col);
            dl->AddLine(P(13, 8), P(16.5, 11.5), col, th * 1.7f);
            break;
        case Tool::Select: {
            const float a = 4, b = 20, l = 5;
            auto corner = [&](float x, float y, float dx, float dy) {
                dl->AddLine(P(x, y), P(x + dx * l, y), col, th);
                dl->AddLine(P(x, y), P(x, y + dy * l), col, th);
            };
            corner(a, a, 1, 1);
            corner(b, a, -1, 1);
            corner(a, b, 1, -1);
            corner(b, b, -1, -1);
            dl->AddRectFilled(P(10, 10), P(14, 14), col);
            break;
        }
        case Tool::Gradient: {
            dl->AddRectFilledMultiColor(P(3.5f, 4.5f), P(20.5f, 19.5f), IM_COL32(255, 200, 80, 255), IM_COL32(230, 80, 170, 255),
                                        IM_COL32(60, 90, 230, 255), IM_COL32(90, 220, 200, 255));
            dl->AddRect(P(3.5f, 4.5f), P(20.5f, 19.5f), col, 0, 0, 1.2f);
            break;
        }
        case Tool::Guide: {
            const ImU32 am = IM_COL32(255, 175, 50, 255);
            dl->AddLine(P(8, 2.5f), P(8, 21.5f), am, th * 0.9f);
            dl->AddLine(P(16, 2.5f), P(16, 21.5f), am, th * 0.9f);
            dl->AddLine(P(2.5f, 12), P(21.5f, 12), col, th * 0.9f);
            dl->AddCircleFilled(P(8, 12), s * 0.07f, col);
            dl->AddCircleFilled(P(16, 12), s * 0.07f, col);
            break;
        }
        case Tool::Move: {
            dl->AddLine(P(12, 3.5), P(12, 20.5), col, th);
            dl->AddLine(P(3.5, 12), P(20.5, 12), col, th);
            dl->AddTriangleFilled(P(12, 2), P(9.2, 6), P(14.8, 6), col);
            dl->AddTriangleFilled(P(12, 22), P(9.2, 18), P(14.8, 18), col);
            dl->AddTriangleFilled(P(2, 12), P(6, 9.2), P(6, 14.8), col);
            dl->AddTriangleFilled(P(22, 12), P(18, 9.2), P(18, 14.8), col);
            break;
        }
    }
}

void App::drawToolPanel() {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float w = ImGui::GetContentRegionAvail().x;
    const float gap = S(6);
    const float bw = (w - gap * 3) / 4.0f, bh = S(58);
    ImVec2 start = ImGui::GetCursorScreenPos();
    setAnchor("tools", ImGui::GetWindowPos(), ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth(), ImGui::GetWindowPos().y + ImGui::GetWindowHeight()));
    for (int i = 0; i < kToolCount; i++) {
        int col = i % 4, row = i / 4;
        ImVec2 p(start.x + col * (bw + gap), start.y + row * (bh + gap));
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(i);
        bool clicked = ImGui::InvisibleButton("tool", ImVec2(bw, bh));
        bool hov = ImGui::IsItemHovered();
        bool sel = tool_ == (Tool)i;
        ImU32 bg = sel ? IM_COL32(52, 140, 105, 255) : hov ? IM_COL32(56, 62, 78, 255) : IM_COL32(38, 42, 54, 255);
        dl->AddRectFilled(p, ImVec2(p.x + bw, p.y + bh), bg, S(6));
        if (sel) dl->AddRect(p, ImVec2(p.x + bw, p.y + bh), IM_COL32(120, 240, 190, 255), S(6), 0, 1.5f);
        drawToolIcon(dl, (Tool)i, ImVec2(p.x + bw * 0.5f, p.y + bh * 0.40f), S(26), sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(205, 215, 230, 255));
        const char* nm = tr(kToolNames[i]);
        ImVec2 ts = ImGui::CalcTextSize(nm);
        dl->AddText(ImVec2(p.x + (bw - ts.x) * 0.5f, p.y + bh - ts.y - S(4)), sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(180, 190, 205, 255), nm);
        if (clicked) tool_ = (Tool)i;
        if (hov) {
            ImGui::BeginTooltip();
            ImGui::Text("%s  [%s]", nm, kToolKeys[i]);
            ImGui::PushTextWrapPos(S(300));
            ImGui::TextDisabled("%s", tr(kToolHelp[i]));
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + ((kToolCount + 3) / 4) * (bh + gap) + S(2)));
    ImGui::Checkbox(trId("Dual Mode", "dual"), &dualMode_);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("Mirrors everything you draw to the other side of the model (left <-> right). Key: D"));
    ImGui::TextDisabled("%s", tr("Shift = straight line, Ctrl = erase"));
}

// ---- Options bar -------------------------------------------------------------------------------------

void App::drawOptionsBar() {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImVec4(0.45f, 0.9f, 0.7f, 1), "%s", tr(kToolNames[(int)tool_]));
    ImGui::SameLine(0, S(18));
    const float sw = S(110);
    switch (tool_) {
        case Tool::Pencil:
            ImGui::SetNextItemWidth(sw);
            ImGui::SliderInt(trId("Size", "psz"), &ts_.pencilSize, 1, 16);
            break;
        case Tool::Brush:
            ImGui::SetNextItemWidth(sw);
            ImGui::SliderFloat(trId("Size", "bsz"), &ts_.brushSize, 1.0f, 64.0f, "%.0f");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(sw);
            {
                float h = ts_.brushHardness * 100;
                if (ImGui::SliderFloat(trId("Hardness", "bh"), &h, 0, 100, "%.0f%%")) ts_.brushHardness = h / 100;
                ImGui::SameLine();
                ImGui::SetNextItemWidth(sw);
                float o = ts_.brushOpacity * 100;
                if (ImGui::SliderFloat(trId("Opacity", "bo"), &o, 1, 100, "%.0f%%")) ts_.brushOpacity = o / 100;
            }
            ImGui::SameLine();
            ImGui::Checkbox(trId("Anti-alias", "baa"), &ts_.brushAA);
            ImGui::SameLine();
            ImGui::Checkbox(trId("Snap", "bsn"), &ts_.snap);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Snap the brush to whole pixels"));
            break;
        case Tool::Eraser:
            ImGui::SetNextItemWidth(sw);
            ImGui::SliderFloat(trId("Size", "esz"), &ts_.eraserSize, 1.0f, 64.0f, "%.0f");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(sw);
            {
                float h = ts_.eraserHardness * 100;
                if (ImGui::SliderFloat(trId("Hardness", "eh"), &h, 0, 100, "%.0f%%")) ts_.eraserHardness = h / 100;
            }
            break;
        case Tool::Line:
            ImGui::SetNextItemWidth(sw);
            ImGui::SliderFloat(trId("Thickness", "lsz"), &ts_.lineSize, 1.0f, 32.0f, "%.0f");
            ImGui::SameLine();
            ImGui::TextDisabled("%s", tr("Shift snaps to 45 degrees"));
            break;
        case Tool::Bucket: {
            ImGui::SetNextItemWidth(sw);
            ImGui::SliderInt(trId("Tolerance", "tol"), &ts_.bucketTolerance, 0, 100, "%d%%");
            ImGui::SameLine();
            ImGui::Checkbox(trId("Contiguous", "ctg"), &ts_.bucketContiguous);
            ImGui::SameLine();
            ImGui::Checkbox(trId("Look at all parts", "sap"), &ts_.bucketSampleAll);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(S(120));
            const char* limits[] = {tr("Face only"), tr("Body part"), tr("Whole layer")};
            ImGui::Combo(trId("Limit", "lim"), &ts_.bucketLimit, limits, 3);
            break;
        }
        case Tool::Picker:
            ImGui::TextDisabled("%s", tr("Click on the skin or the 3D model to pick a color."));
            break;
        case Tool::Select:
            ImGui::TextDisabled("%s", tr("Drag to select. Shift adds. Right-click: Create Preset, Select body part..."));
            if (!sel_.empty()) {
                ImGui::SameLine();
                if (ImGui::SmallButton(trId("Deselect", "dsl"))) sel_.clear();
            }
            break;
        case Tool::Move:
            ImGui::TextDisabled("%s", tr("Drag to move the active part (or the selection). Arrow keys nudge by 1 pixel."));
            break;
        case Tool::Gradient:
            if (sel_.empty()) {
                ImGui::TextDisabled("%s", tr("Select a zone first (Select tool, in 2D or on the 3D model), then come back here."));
                ImGui::SameLine();
                if (ImGui::SmallButton(trId("Select everything", "gsa"))) opSelectAll();
            } else if (gradSession_) {
                if (ImGui::Button(trId("Apply gradient", "gapp"))) commitGradient();
                ImGui::SameLine();
                if (ImGui::Button(trId("Cancel", "gcan"))) {
                    cancelGradient();
                    tool_ = Tool::Select;
                }
                ImGui::SameLine();
                ImGui::TextDisabled("%s", tr("Enter = apply, Esc = cancel. Drag on the skin or the model to draw the gradient line."));
            } else {
                ImGui::TextDisabled("%s", tr("Change any setting in the Gradient window to preview it on the selected zone."));
            }
            break;
        case Tool::Guide: {
            ImGui::RadioButton(trId("Vertical", "gdv"), &guideDir_, 0);
            ImGui::SameLine();
            ImGui::RadioButton(trId("Horizontal", "gdh"), &guideDir_, 1);
            ImGui::SameLine();
            ImGui::RadioButton(trId("Both", "gdb"), &guideDir_, 2);
            ImGui::SameLine();
            ImGui::Checkbox(trId("Mirrored", "gsym"), &guideSym_);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Vertical guides also appear on the opposite side of the face center, so both eyes line up."));
            ImGui::SameLine();
            ImGui::SetNextItemWidth(S(108));
            {
                const char* snaps[] = {tr("Pixel edges"), tr("Pixel centers"), tr("Both")};
                ImGui::Combo(trId("Snap", "gsnap"), &guideSnap_, snaps, 3);
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(S(120));
            if (ImGui::BeginCombo("##gtpl", tr("Templates..."))) {
                const char* tpls[] = {"Eyes 2x1 (classic)", "Eyes 2x2", "Eyes 1x2 (close together)", "Eyes + mouth (classic)", "Center cross"};
                for (int i = 0; i < 5; i++)
                    if (ImGui::Selectable(tr(tpls[i]))) guideTemplate(i);
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::Checkbox(trId("Show", "gshow"), &cfg_.userGuides)) {
                dirty3d_ = true;
                saveSettings();
            }
            if (!doc_->guides.empty()) {
                ImGui::SameLine();
                if (ImGui::SmallButton(trId("Clear guides", "gclr"))) {
                    doc_->guides.clear();
                    dirty3d_ = true;
                }
            }
            break;
        }
    }
}

// ---- Status bar ---------------------------------------------------------------------------------------

void App::drawStatusBar() {
    ImGui::AlignTextToFramePadding();
    const int res = doc_->res();
    int x = (int)hoverTexel_.x, y = (int)hoverTexel_.y;
    if (canvasHovered_ && x >= 0 && y >= 0 && x < res && y < res) {
        int b = doc_->map().boxAt(x, y);
        if (b >= 0)
            ImGui::Text("%d, %d   %s / %s", x, y, tr(doc_->layout().box(b).name), tr(faceName((Face)doc_->map().faceAt(x, y))));
        else
            ImGui::Text("%d, %d   %s", x, y, tr("(unused area)"));
    } else if (hover3dValid_) {
        ImGui::Text("3D  %d, %d   %s / %s", hover3d_.tx, hover3d_.ty, tr(doc_->layout().box(hover3d_.box).name), tr(faceName(hover3d_.face)));
    } else {
        ImGui::TextDisabled("%s", tr("Ready"));
    }
    ImGui::SameLine(S(330));
    const History::Branch* br = hist_.branch(hist_.currentBranch());
    if (cfg_.roads)
        ImGui::TextDisabled("%s  |  %dx%d  |  %s  |  %s: %s", doc_->name.c_str(), res, res, doc_->slim() ? tr("Slim arms") : tr("Classic arms"), tr("Road"),
                            tr(br ? br->name.c_str() : "Main"));
    else
        ImGui::TextDisabled("%s  |  %dx%d  |  %s", doc_->name.c_str(), res, res, doc_->slim() ? tr("Slim arms") : tr("Classic arms"));
    ImGui::SameLine(ImGui::GetWindowWidth() - S(430));
    ImGui::TextDisabled("%d%%", (int)std::lround(zoom_ * 100.0f));
    ImGui::SameLine();
    if (ImGui::SmallButton(trId("Fit", "fit"))) viewInit_ = false;
    ImGui::SameLine();
    ImGui::Checkbox(trId("Grid", "grid"), &cfg_.showGrid);
    ImGui::SameLine(ImGui::GetWindowWidth() - S(210));
    ImGui::TextDisabled("v%s  |  %s", SKINEDITOR_VERSION, tr("Free & open source"));
}

// ---- Menu bar -------------------------------------------------------------------------------------------

void App::drawMenuBar() {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu(tr("File"))) {
        setAnchor("menu_file", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        if (ImGui::MenuItem(tr("New..."), "Ctrl+N")) actionNew();
        if (ImGui::MenuItem(tr("Open..."), "Ctrl+O")) actionOpen();
        if (ImGui::BeginMenu(tr("Open Recent"), !cfg_.recent.empty())) {
            std::string chosen;
            for (auto& r : cfg_.recent)
                if (ImGui::MenuItem(fs::u8path(r).filename().u8string().c_str())) chosen = r;
            if (!chosen.empty()) confirmDiscard([this, chosen] { openProjectFile(chosen); });
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem(tr("Save"), "Ctrl+S")) actionSave(false);
        if (ImGui::MenuItem(tr("Save As..."), "Ctrl+Shift+S")) actionSave(true);
        ImGui::Separator();
        if (ImGui::MenuItem(tr("Import Image..."), "Ctrl+I"))
            askOpenFile(tr("Import image"), {{"Images", "*.png;*.jpg;*.jpeg;*.bmp;*.tga;*.gif"}}, [this](const std::string& p) { dropToImport(p); });
        if (ImGui::MenuItem(tr("Export Skin (PNG)..."), "Ctrl+E")) actionExport(false);
        if (ImGui::MenuItem(tr("Export Multiple Sizes..."), "Ctrl+Shift+E")) actionExport(true);
        ImGui::Separator();
        if (ImGui::MenuItem(tr("Exit"), "Alt+F4")) {
            quitRequested_ = true;
            if (!isModified()) {
                forceQuit_ = true;
                glfwSetWindowShouldClose(window_, GLFW_TRUE);
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("Edit"))) {
        if (ImGui::MenuItem(tr("Undo"), "Ctrl+Z", false, hist_.canUndo())) doUndo();
        if (ImGui::MenuItem(tr("Redo"), "Ctrl+Y", false, hist_.canRedo())) doRedo();
        ImGui::Separator();
        if (ImGui::MenuItem(tr("Cut"), "Ctrl+X")) opCopy(true);
        if (ImGui::MenuItem(tr("Copy"), "Ctrl+C")) opCopy(false);
        if (ImGui::MenuItem(tr("Paste"), "Ctrl+V")) pasteFromClipboard();
        ImGui::Separator();
        if (ImGui::MenuItem(tr("Select All"), "Ctrl+A")) opSelectAll();
        if (ImGui::MenuItem(tr("Deselect"), "Ctrl+D", false, !sel_.empty())) sel_.clear();
        if (ImGui::MenuItem(tr("Selection to New Part"), "Ctrl+J", false, !sel_.empty())) opSelectionToPart(true);
        if (ImGui::MenuItem(tr("Clear Selection Area"), "Del", false, !sel_.empty())) opClearSelection();
        ImGui::Separator();
        if (ImGui::MenuItem(tr("Dual Mode"), "D", dualMode_)) dualMode_ = !dualMode_;
        bool slim = doc_->slim();
        if (ImGui::MenuItem(tr("Slim arms (Alex model)"), nullptr, slim)) {
            StructSnap before = doc_->captureStruct();
            doc_->setSlim(!slim);
            commitStructChange(before, tr("Change arm model"));
            viewChanged();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("View"))) {
        if (ImGui::MenuItem(tr("Fit to Window"), "0")) viewInit_ = false;
        if (ImGui::MenuItem(tr("Zoom In"))) zoom_ = std::min(120.0f, zoom_ * 1.25f);
        if (ImGui::MenuItem(tr("Zoom Out"))) zoom_ = std::max(0.4f, zoom_ / 1.25f);
        ImGui::Separator();
        if (ImGui::MenuItem(cfg_.mainView3D ? tr("Make the 2D texture the main view") : tr("Make the 3D model the main view"), "Tab")) swapMainView();
        ImGui::Separator();
        ImGui::TextDisabled("%s", tr("3D view guides"));
        bool g3 = false;
        g3 |= ImGui::MenuItem(tr("Grid"), "Ctrl+G", &cfg_.grid3D);
        g3 |= ImGui::MenuItem(tr("Face borders"), nullptr, &cfg_.borders3D);
        g3 |= ImGui::MenuItem(tr("Center lines"), "Ctrl+Shift+G", &cfg_.centers3D);
        g3 |= ImGui::MenuItem(tr("Center points"), nullptr, &cfg_.points3D);
        if (g3) dirty3d_ = true;
        ImGui::TextDisabled("%s", tr("2D view guides"));
        ImGui::MenuItem(tr("Pixel Grid"), nullptr, &cfg_.showGrid);
        ImGui::MenuItem(tr("Face Guides"), nullptr, &cfg_.showGuides);
        ImGui::MenuItem(tr("Center lines"), nullptr, &cfg_.centers2D);
        ImGui::MenuItem(tr("Center points"), nullptr, &cfg_.points2D);
        if (ImGui::MenuItem(tr("My guides (Guide tool)"), nullptr, &cfg_.userGuides)) {
            dirty3d_ = true;
            saveSettings();
        }
        ImGui::Separator();
        if (ImGui::BeginMenu(tr("3D Camera"))) {
            const char* names[] = {"Front", "Back", "Right", "Left", "Top", "Default"};
            for (int i = 0; i < 6; i++)
                if (ImGui::MenuItem(tr(names[i]), std::to_string(i + 1).c_str())) {
                    cameraPreset(cam_, i);
                    dirty3d_ = true;
                }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(tr("Language"))) {
            if (ImGui::MenuItem("English", nullptr, language() == Lang::English)) {
                setLanguage(Lang::English);
                cfg_.language = "en";
            }
            if (ImGui::MenuItem("Italiano", nullptr, language() == Lang::Italian)) {
                setLanguage(Lang::Italian);
                cfg_.language = "it";
            }
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("Tools"))) {
        setAnchor("menu_tools", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        if (ImGui::MenuItem(tr("BetterUndo"), "Ctrl+H", showHistory_)) showHistory_ = !showHistory_;
        if (ImGui::MenuItem(tr("Roads (alternative versions)"), nullptr, &cfg_.roads)) saveSettings();
        if (ImGui::MenuItem(tr("Presets..."))) {
            refreshPresets();
            showPresetMgr_ = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem(tr("App Tutorial"), "F1")) startTutorial();
        if (ImGui::MenuItem(tr("Features Overview"))) showWelcome_ = true;
        ImGui::Separator();
        if (ImGui::MenuItem(tr("Preferences..."))) showPrefs_ = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("Help"))) {
        if (ImGui::MenuItem(tr("Check for Updates"))) checkForUpdates(true);
        if (ImGui::MenuItem(tr("Project page on GitHub"))) platform::openUrl(std::string("https://github.com/") + SKINEDITOR_REPO);
        if (ImGui::MenuItem(tr("Report a problem"))) platform::openUrl(std::string("https://github.com/") + SKINEDITOR_REPO + "/issues");
        ImGui::Separator();
        if (ImGui::MenuItem(tr("About SkinEditor"))) showAbout_ = true;
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

// ---- Color panel --------------------------------------------------------------------------------------------

void App::drawColorPanel(const ImVec2& pos, const ImVec2& size) {
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::Begin("##colors", nullptr, fl);
    colorPanelRect_ = ImRect(pos, ImVec2(pos.x + size.x, pos.y + size.y));
    setAnchor("colors", pos, ImVec2(pos.x + size.x, pos.y + size.y));
    ImGui::TextDisabled("%s", tr("COLOR"));
    ImGui::SameLine(size.x - S(170));
    if (ImGui::SmallButton(trId("Swap (X)", "swap"))) std::swap(primary_, secondary_);
    ImGui::SameLine();
    if (ImGui::SmallButton(trId("Pick", "pickbtn"))) tool_ = Tool::Picker;

    // swatches
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float sq = S(30);
    auto swatch = [&](ImVec2 a, Color c) {
        ImVec2 b(a.x + sq, a.y + sq);
        dl->AddRectFilled(a, b, IM_COL32(70, 70, 76, 255));
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++)
                if ((i + j) & 1) dl->AddRectFilled(ImVec2(a.x + i * sq / 4, a.y + j * sq / 4), ImVec2(a.x + (i + 1) * sq / 4, a.y + (j + 1) * sq / 4), IM_COL32(110, 110, 118, 255));
        dl->AddRectFilled(a, b, col32(c));
        dl->AddRect(a, b, IM_COL32(255, 255, 255, 200), 0, 0, 1.5f);
    };
    swatch(ImVec2(p.x + sq * 0.55f, p.y + sq * 0.55f), secondary_);
    swatch(p, primary_);
    ImGui::Dummy(ImVec2(sq * 1.6f, sq * 1.6f));
    ImGui::SameLine();
    // HEX field
    {
        ImGui::BeginGroup();
        ImGui::TextDisabled("HEX");
        char buf[16];
        std::snprintf(buf, sizeof buf, "%s", colorToHex(primary_, primary_.a != 255).c_str());
        if (!ImGui::IsAnyItemActive()) std::snprintf(hexBuf_, sizeof hexBuf_, "%s", buf);
        ImGui::SetNextItemWidth(S(120));
        bool enter = ImGui::InputText("##hex", hexBuf_, sizeof hexBuf_, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_CharsNoBlank);
        Color parsed;
        bool valid = parseHexColor(hexBuf_, parsed);
        if ((enter || ImGui::IsItemDeactivatedAfterEdit()) && valid) setPrimary(parsed, true);
        if (!valid && ImGui::IsItemActive()) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "%s", tr("Invalid code"));
        else ImGui::TextDisabled("%s", tr("Paste a code here"));
        ImGui::EndGroup();
    }

    float f[4] = {primary_.r / 255.0f, primary_.g / 255.0f, primary_.b / 255.0f, primary_.a / 255.0f};
    ImGui::SetNextItemWidth(size.x - S(60));
    ImGuiColorEditFlags cf = ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoSidePreview |
                             ImGuiColorEditFlags_NoSmallPreview | ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_DisplayHSV |
                             ImGuiColorEditFlags_InputRGB | ImGuiColorEditFlags_Uint8 | ImGuiColorEditFlags_AlphaPreviewHalf;
    if (ImGui::ColorPicker4("##picker", f, cf)) {
        primary_ = Color((uint8_t)std::lround(f[0] * 255), (uint8_t)std::lround(f[1] * 255), (uint8_t)std::lround(f[2] * 255), (uint8_t)std::lround(f[3] * 255));
    }
    if (ImGui::IsItemDeactivated()) rememberColor(primary_);

    // recent colors
    ImGui::TextDisabled("%s", tr("RECENT"));
    auto swatchRow = [&](const std::vector<Color>& cols, const char* idp) {
        const float cs = S(19);
        const int perRow = std::max(1, (int)((size.x - S(24)) / (cs + S(4))));
        int n = 0;
        for (size_t i = 0; i < cols.size(); i++) {
            if (n % perRow) ImGui::SameLine(0, S(4));
            ImGui::PushID((std::string(idp) + std::to_string(i)).c_str());
            ImVec4 cv = colVec(cols[i]);
            if (ImGui::ColorButton("##c", cv, ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_NoTooltip, ImVec2(cs, cs))) setPrimary(cols[i]);
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) secondary_ = cols[i];
            ImGui::PopID();
            n++;
        }
    };
    if (recent_.empty()) ImGui::TextDisabled("%s", tr("(colors you use appear here)"));
    else swatchRow(recent_, "r");
    ImGui::Spacing();
    ImGui::TextDisabled("%s", tr("PALETTE"));
    static const std::vector<Color> palette = {
        {255, 224, 189}, {241, 194, 125}, {224, 172, 105}, {198, 134, 66}, {141, 85, 36}, {92, 58, 36},
        {20, 20, 24},    {70, 70, 80},    {140, 140, 150}, {220, 220, 230}, {255, 255, 255}, {200, 40, 40},
        {236, 128, 40},  {240, 210, 60},  {90, 180, 70},   {40, 150, 120}, {50, 130, 210}, {90, 80, 200},
        {170, 80, 190},  {235, 110, 170}, {120, 60, 40},   {245, 238, 210}};
    swatchRow(palette, "p");
    ImGui::Spacing();
    ImGui::TextDisabled("%s", tr("Tip: drop an image here to pick colors from it."));
    ImGui::End();
    ImGui::PopStyleVar();
}

}  // namespace sk
