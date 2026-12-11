// Right column: 3D view, Skin Layers (hide / hold-to-focus) and the Parts list.
#include <algorithm>
#include <cmath>

#include "app.h"

namespace sk {

// ---- shared edit helpers --------------------------------------------------------------------------------

void App::commitStructChange(const StructSnap& before, const std::string& label) {
    StructSnap after = doc_->captureStruct();
    if (sameStruct(before, after)) return;
    if (!ensureFork([this, before, label] { commitStructChange(before, label); })) return;
    HistAction a;
    a.label = label;
    a.hasStruct = true;
    a.sb = before;
    a.sa = std::move(after);
    commitEdit(std::move(a));
}

void App::bucketAt(int x, int y) {
    bool ed[kBoxCount];
    editable(ed);
    const PartInfo* part = doc_->findPart(doc_->activePart);
    if (!part || !part->visible) {
        notify(tr("The active part is hidden. Show it (eye icon) to paint on it."), 3.0f);
        return;
    }
    int b = doc_->map().boxAt(x, y);
    if (b < 0 || !ed[b]) {
        if (b >= 0) notify(tr("That layer is hidden or not selected. Pick it in \"Skin Layers\" to edit it."), 3.0f);
        return;
    }
    if (!ensureFork(nullptr)) return;
    EditCapture cap(*doc_, {doc_->activePart}, false);
    FillParams fp;
    fp.color = primary_;
    fp.tolerance = ts_.bucketTolerance;
    fp.contiguous = ts_.bucketContiguous;
    fp.limit = (FillParams::Limit)ts_.bucketLimit;
    fp.sampleComposite = ts_.bucketSampleAll;
    fp.dual = dualMode_;
    floodFill(*doc_, doc_->activePart, x, y, fp, ed);
    syncDocument();
    commitEdit(cap.finish(*doc_, tr("Bucket fill")));
    rememberColor(primary_);
}

// ---- visibility rows with hold-to-focus ---------------------------------------------------------------------

// Returns 0 = nothing, 1 = clicked, 2 = eye toggled, 3 = held long enough (focus / solo).
int App::visRow(const char* label, const char* id, bool visible, bool active, bool soloed, float width) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float h = ImGui::GetFrameHeight() + S(2);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    const ImGuiID myId = ImGui::GetID("row");
    int result = 0;
    ImGui::InvisibleButton("eye", ImVec2(h, h));
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) result = 2;
    const bool eyeHover = ImGui::IsItemHovered();
    ImGui::SameLine(0, 0);
    ImGui::InvisibleButton("row", ImVec2(std::max(10.0f, width - h), h));
    const bool hov = ImGui::IsItemHovered();
    const bool act = ImGui::IsItemActive();
    float progress = 0.0f;
    const double now = ImGui::GetTime();
    if (act && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        if (holdId_ != (int)myId) {
            holdId_ = (int)myId;
            holdStart_ = now;
            holdFired_ = false;
        }
        progress = (float)std::min(1.0, (now - holdStart_) / 0.65);
        if (progress >= 1.0f && !holdFired_) {
            holdFired_ = true;
            result = 3;
        }
    } else if (holdId_ == (int)myId) {
        if (ImGui::IsItemDeactivated() && !holdFired_ && hov) result = 1;
        holdId_ = 0;
        holdFired_ = false;
    }
    // background
    ImVec2 q(p.x + width, p.y + h);
    ImU32 bg = active ? IM_COL32(44, 110, 88, 255) : hov ? IM_COL32(52, 58, 74, 255) : IM_COL32(34, 38, 49, 255);
    dl->AddRectFilled(p, q, bg, S(5));
    if (progress > 0.0f) {
        dl->AddRectFilled(p, ImVec2(p.x + width * progress, q.y), IM_COL32(120, 240, 190, 90), S(5));
        dl->AddRectFilled(ImVec2(p.x, q.y - S(3)), ImVec2(p.x + width * progress, q.y), IM_COL32(120, 240, 190, 255), S(2));
    }
    if (soloed) dl->AddRect(p, q, IM_COL32(255, 205, 80, 255), S(5), 0, 1.6f);
    // eye icon
    ImVec2 ec(p.x + h * 0.5f, p.y + h * 0.5f);
    ImU32 ic = visible ? IM_COL32(235, 240, 250, 255) : IM_COL32(110, 116, 130, 255);
    if (eyeHover) ic = IM_COL32(150, 255, 210, 255);
    const float ew = h * 0.30f;
    dl->PathClear();
    dl->PathArcTo(ImVec2(ec.x, ec.y + ew * 0.9f), ew * 1.35f, -2.35f, -0.79f, 12);
    dl->PathStroke(ic, 0, 1.6f);
    dl->PathArcTo(ImVec2(ec.x, ec.y - ew * 0.9f), ew * 1.35f, 0.79f, 2.35f, 12);
    dl->PathStroke(ic, 0, 1.6f);
    if (visible) dl->AddCircleFilled(ec, ew * 0.55f, ic);
    else dl->AddLine(ImVec2(ec.x - ew * 1.2f, ec.y + ew), ImVec2(ec.x + ew * 1.2f, ec.y - ew), ic, 1.8f);
    if (progress > 0.0f) {
        dl->PathArcTo(ec, h * 0.46f, -1.5708f, -1.5708f + 6.2832f * progress, 24);
        dl->PathStroke(IM_COL32(255, 220, 110, 255), 0, S(2.5f));
    }
    // label
    ImVec2 ts = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(p.x + h + S(4), p.y + (h - ts.y) * 0.5f), visible ? IM_COL32(240, 244, 250, 255) : IM_COL32(120, 126, 140, 255), label);
    if (soloed) {
        const char* badge = tr("FOCUS");
        ImVec2 bs = ImGui::CalcTextSize(badge);
        dl->AddText(ImVec2(q.x - bs.x - S(8), p.y + (h - bs.y) * 0.5f), IM_COL32(255, 205, 80, 255), badge);
    }
    if (hov && !soloed && progress == 0.0f && ImGui::GetIO().MouseDownDuration[0] < 0) {
        ImGui::SetTooltip("%s", tr("Click: select  |  Eye: hide/show  |  Hold: focus only on this one"));
    }
    ImGui::PopID();
    return result;
}

void App::toggleSolo(int kind, int idx) {
    Document& d = *doc_;
    if (kind == 0) {  // skin layer
        if (solo_.layer == idx) {
            for (int i = 0; i < 2; i++) d.view.layerVisible[i] = solo_.layerSaved[i];
            solo_.layer = -1;
        } else {
            if (solo_.layer < 0)
                for (int i = 0; i < 2; i++) solo_.layerSaved[i] = d.view.layerVisible[i];
            for (int i = 0; i < 2; i++) d.view.layerVisible[i] = i == idx;
            solo_.layer = idx;
            d.view.activeLayer = (SkinLayer)idx;
        }
    } else if (kind == 1) {  // body part
        if (solo_.body == idx) {
            for (int i = 0; i < kBodyPartCount; i++) d.view.bodyVisible[i] = solo_.bodySaved[i];
            solo_.body = -1;
        } else {
            if (solo_.body < 0)
                for (int i = 0; i < kBodyPartCount; i++) solo_.bodySaved[i] = d.view.bodyVisible[i];
            for (int i = 0; i < kBodyPartCount; i++) d.view.bodyVisible[i] = i == idx;
            solo_.body = idx;
        }
    } else {  // document part
        if (solo_.part == idx) {
            for (auto& p : d.parts) {
                auto it = solo_.partSaved.find(p.id);
                if (it != solo_.partSaved.end()) p.visible = it->second;
            }
            solo_.part = 0;
            solo_.partSaved.clear();
        } else {
            if (!solo_.part) {
                solo_.partSaved.clear();
                for (auto& p : d.parts) solo_.partSaved[p.id] = p.visible;
            }
            for (auto& p : d.parts) p.visible = p.id == idx;
            solo_.part = idx;
            d.activePart = idx;
        }
        d.markAllDirty();
    }
    viewChanged();
}

// ---- Skin layers ---------------------------------------------------------------------------------------------------

void App::drawSkinLayers() {
    Document& d = *doc_;
    const float w = ImGui::GetContentRegionAvail().x;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::TextDisabled("%s", tr("SKIN LAYERS"));
    struct L {
        int idx;
        const char* name;
    } rows[2] = {{1, "Outer layer (hat, jacket, sleeves, pants)"}, {0, "Base layer (head, body, arms, legs)"}};
    for (auto& r : rows) {
        int res = visRow(tr(r.name), r.idx == 1 ? "layer_outer" : "layer_base", d.view.layerVisible[r.idx], d.view.activeLayer == (SkinLayer)r.idx,
                         solo_.layer == r.idx, w);
        if (res == 1) {
            if (solo_.layer >= 0 && solo_.layer != r.idx) {
                for (int i = 0; i < 2; i++) d.view.layerVisible[i] = solo_.layerSaved[i];
                solo_.layer = -1;
            }
            d.view.activeLayer = (SkinLayer)r.idx;
            d.view.layerVisible[r.idx] = true;
            viewChanged();
        } else if (res == 2) {
            d.view.layerVisible[r.idx] = !d.view.layerVisible[r.idx];
            solo_.layer = -1;
            viewChanged();
        } else if (res == 3) {
            toggleSolo(0, r.idx);
        }
    }
    ImGui::Spacing();
    ImGui::TextDisabled("%s", tr("BODY PARTS"));
    const float cw = (w - S(6)) / 2.0f;
    static const BodyPart order[6] = {BodyPart::Head, BodyPart::Body, BodyPart::RArm, BodyPart::LArm, BodyPart::RLeg, BodyPart::LLeg};
    for (int i = 0; i < 6; i++) {
        int bp = (int)order[i];
        if (i % 2) ImGui::SameLine(0, S(6));
        int res = visRow(tr(bodyPartName(order[i])), (std::string("body") + std::to_string(bp)).c_str(), d.view.bodyVisible[bp], false, solo_.body == bp, cw);
        if (res == 1 || res == 2) {
            if (solo_.body >= 0) {
                for (int k = 0; k < kBodyPartCount; k++) d.view.bodyVisible[k] = solo_.bodySaved[k];
                solo_.body = -1;
            } else {
                d.view.bodyVisible[bp] = !d.view.bodyVisible[bp];
            }
            viewChanged();
        } else if (res == 3) {
            toggleSolo(1, bp);
        }
    }
    setAnchor("layers", a, ImVec2(a.x + w, ImGui::GetCursorScreenPos().y));
}

// ---- Parts ---------------------------------------------------------------------------------------------------------

void App::drawPartsPanel() {
    Document& d = *doc_;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::TextDisabled("%s", tr("PARTS"));
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - S(188) + ImGui::GetCursorPosX());
    float bw = S(26);
    auto tb = [&](const char* label, const char* tip, bool enabled) {
        if (!enabled) ImGui::BeginDisabled();
        bool r = ImGui::Button(label, ImVec2(bw, 0));
        if (!enabled) ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", tip);
        return r;
    };
    int ai = d.indexOf(d.activePart);
    if (tb("+", tr("New part"), true)) opNewPart();
    ImGui::SameLine(0, S(3));
    if (tb("D", tr("Duplicate part"), true)) opDuplicatePart();
    ImGui::SameLine(0, S(3));
    if (tb("-", tr("Delete part"), d.parts.size() > 1)) opDeletePart();
    ImGui::SameLine(0, S(3));
    if (tb("^", tr("Move up (above)"), ai >= 0 && ai < (int)d.parts.size() - 1)) opMovePart(+1);
    ImGui::SameLine(0, S(3));
    if (tb("v", tr("Move down (below)"), ai > 0)) opMovePart(-1);
    ImGui::SameLine(0, S(3));
    if (tb("M", tr("Merge down"), ai > 0)) opMergeDown();

    // list (top of the stack first)
    const float listH = std::max(S(70), std::min(S(190), ImGui::GetContentRegionAvail().y - S(158)));
    ImGui::BeginChild("##parts", ImVec2(0, listH), true);
    const float w = ImGui::GetContentRegionAvail().x;
    for (int i = (int)d.parts.size() - 1; i >= 0; i--) {
        PartInfo& p = d.parts[i];
        if (renamePart_ == p.id) {
            ImGui::SetNextItemWidth(w);
            if (renameFocus_) {
                ImGui::SetKeyboardFocusHere();
                renameFocus_ = false;
            }
            bool done = ImGui::InputText("##ren", renameBuf_, sizeof renameBuf_, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
            if (done || (ImGui::IsItemDeactivated() && !ImGui::IsItemActive())) {
                std::string nn = renameBuf_;
                if (!nn.empty() && nn != p.name) {
                    StructSnap before = d.captureStruct();
                    p.name = nn;
                    commitStructChange(before, tr("Rename part"));
                }
                renamePart_ = 0;
            }
            continue;
        }
        int res = visRow(p.name.c_str(), (std::string("part") + std::to_string(p.id)).c_str(), p.visible, d.activePart == p.id, solo_.part == p.id, w);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
            renamePart_ = p.id;
            renameFocus_ = true;
            std::snprintf(renameBuf_, sizeof renameBuf_, "%s", p.name.c_str());
        }
        if (res == 1) {
            if (solo_.part) toggleSolo(2, solo_.part);
            d.activePart = p.id;
        } else if (res == 2) {
            if (solo_.part) {
                toggleSolo(2, solo_.part);
            }
            p.visible = !p.visible;
            d.markAllDirty();
        } else if (res == 3) {
            toggleSolo(2, p.id);
        }
    }
    ImGui::EndChild();

    PartInfo* ap = d.findPart(d.activePart);
    if (ap) {
        // properties: apply live, record one undo step when the control is released
        if (!propEditing_) propBefore_ = d.captureStruct();
        float op = ap->opacity * 100.0f;
        ImGui::SetNextItemWidth(S(150));
        if (ImGui::SliderFloat(trId("Opacity", "pop"), &op, 0, 100, "%.0f%%")) {
            ap->opacity = op / 100.0f;
            d.markAllDirty();
        }
        if (ImGui::IsItemActivated()) propEditing_ = true;
        if (ImGui::IsItemDeactivated()) {
            propEditing_ = false;
            commitStructChange(propBefore_, tr("Part opacity"));
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(S(110));
        const char* modes[kBlendModeCount];
        for (int i = 0; i < kBlendModeCount; i++) modes[i] = tr(blendModeName((BlendMode)i));
        int bm = (int)ap->blend;
        if (ImGui::Combo(trId("Blend", "pbl"), &bm, modes, kBlendModeCount)) {
            StructSnap before = d.captureStruct();
            ap->blend = (BlendMode)bm;
            d.markAllDirty();
            commitStructChange(before, tr("Part blend mode"));
        }
    }
    // Smart parts
    {
        if (!propEditing_) propBefore_ = d.captureStruct();
        bool en = d.smartEnabled;
        if (ImGui::Checkbox(trId("Smart Parts", "smart"), &en)) {
            StructSnap before = d.captureStruct();
            d.smartEnabled = en;
            d.markAllDirty();
            commitStructChange(before, en ? tr("Smart Parts on") : tr("Smart Parts off"));
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("A smart part adapts to the part right below it: put \"Eyes\" under \"Hair\" and the hair keeps its color but hints at the eyes underneath, as if it were hiding them."));
        ImGui::SameLine();
        if (ap) {
            bool sm = ap->smart;
            if (!en) ImGui::BeginDisabled();
            if (ImGui::Checkbox(trId("This part is smart", "psmart"), &sm)) {
                StructSnap before = d.captureStruct();
                ap->smart = sm;
                d.markAllDirty();
                commitStructChange(before, tr("Smart part toggle"));
            }
            if (!en) ImGui::EndDisabled();
        }
        if (en) {
            float st = d.smartStrength * 100.0f;
            ImGui::SetNextItemWidth(S(180));
            if (ImGui::SliderFloat(trId("Smart strength", "sst"), &st, 0, 100, "%.0f%%")) {
                d.smartStrength = st / 100.0f;
                d.markAllDirty();
            }
            if (ImGui::IsItemActivated()) propEditing_ = true;
            if (ImGui::IsItemDeactivated()) {
                propEditing_ = false;
                commitStructChange(propBefore_, tr("Smart strength"));
            }
        }
    }
    setAnchor("parts", a, ImVec2(a.x + ImGui::GetContentRegionAvail().x, ImGui::GetCursorScreenPos().y));
}

// ---- Right column --------------------------------------------------------------------------------------------------

void App::drawRightPanel(const ImVec2& pos, const ImVec2& size) {
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::Begin("##right", nullptr, fl);
    const float pad = ImGui::GetStyle().WindowPadding.x;
    const float side = std::min(size.x - pad * 2, size.y * 0.47f);
    drawView3D(ImGui::GetCursorScreenPos(), ImVec2(size.x - pad * 2, side));
    ImGui::Spacing();
    drawSkinLayers();
    ImGui::Spacing();
    drawPartsPanel();
    ImGui::End();
    ImGui::PopStyleVar();
}

// ---- 3D view -------------------------------------------------------------------------------------------------------

void App::render3DNow(int w, int h) {
    if (w < 8 || h < 8) return;
    if (img3d_.w != w || img3d_.h != h) {
        img3d_ = Image(w, h);
        tex3d_.create(w, h, false, false);
    }
    Render3DOptions opt;
    opt.ghost = true;
    doc_->visibleBoxes(opt.boxVisible);
    render3D(doc_->composite(), doc_->map(), doc_->layout(), cam_, opt, img3d_);
    tex3d_.upload(img3d_);
    dirty3d_ = false;
}

void App::drawView3D(const ImVec2& pos, const ImVec2& sizeIn) {
    ImGuiIO& io = ImGui::GetIO();
    const int pw = std::max(8, (int)sizeIn.x), ph = std::max(8, (int)(sizeIn.y - S(30)));
    const ImVec2 size((float)pw, (float)ph);
    pos3d_ = pos;
    size3d_ = size;
    if (dirty3d_ || last3dW_ != pw || last3dH_ != ph || !tex3d_.valid()) {
        render3DNow(pw, ph);
        last3dW_ = pw;
        last3dH_ = ph;
    }
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton("##v3d", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddImageRounded(tex3d_.tid(), pos, ImVec2(pos.x + size.x, pos.y + size.y), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, S(6));
    dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(60, 66, 80, 255), S(6));
    setAnchor("view3d", pos, ImVec2(pos.x + size.x, pos.y + size.y));

    const ImVec2 local(io.MousePos.x - pos.x, io.MousePos.y - pos.y);
    bool ed[kBoxCount], vis[kBoxCount];
    editable(ed);
    doc_->visibleBoxes(vis);
    hover3dValid_ = false;
    if (hovered && !float_.active) {
        Hit h;
        if (pick3D(doc_->map(), doc_->layout(), cam_, pw, ph, local.x, local.y, vis, &doc_->composite(), h)) {
            hover3d_ = h;
            hover3dValid_ = true;
        }
    }
    if (hovered && io.MouseWheel != 0 && !io.KeyCtrl) {
        cam_.dist = std::min(220.0f, std::max(28.0f, cam_.dist * std::pow(0.9f, io.MouseWheel)));
        dirty3d_ = true;
    }
    // orbit: right / middle mouse, Alt+left, or left drag that started off the model
    if (hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Middle) ||
                    (io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left))))
        orbit_ = true;
    const bool tool3D = tool_ == Tool::Pencil || tool_ == Tool::Brush || tool_ == Tool::Eraser || tool_ == Tool::Line;
    if (hovered && !orbit_ && !stroke_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !float_.active) {
        Hit h;
        if (tool3D || tool_ == Tool::Bucket) {
            bool hit = pick3D(doc_->map(), doc_->layout(), cam_, pw, ph, local.x, local.y, ed, nullptr, h);
            if (hit) {
                if (tool3D) {
                    beginStroke(h.fx, h.fy, tool_, true);
                } else {
                    bucketAt(h.tx, h.ty);
                }
            } else {
                orbit_ = true;  // dragging the background rotates the model
            }
        } else if (tool_ == Tool::Picker) {
            if (pick3D(doc_->map(), doc_->layout(), cam_, pw, ph, local.x, local.y, vis, &doc_->composite(), h)) {
                Color c = pickAt(h.tx, h.ty);
                if (c.a) setPrimary(c, true);
            }
        } else {
            orbit_ = true;
        }
    }
    if (orbit_) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle) || ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            cam_.yaw -= io.MouseDelta.x * 0.55f;
            cam_.pitch = std::min(89.0f, std::max(-89.0f, cam_.pitch + io.MouseDelta.y * 0.45f));
            if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) dirty3d_ = true;
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else {
            orbit_ = false;
        }
    }
    if (stroke_ && strokeFrom3D_) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            Hit h;
            if (pick3D(doc_->map(), doc_->layout(), cam_, pw, ph, local.x, local.y, ed, nullptr, h)) {
                bool jump = h.box != stroke3DBox_ || (int)h.face != stroke3DFace_;
                if (strokeTool_ == Tool::Line && jump) {
                    // lines only make sense inside a single face
                } else {
                    updateStroke(h.fx, h.fy, jump);
                    stroke3DBox_ = h.box;
                    stroke3DFace_ = (int)h.face;
                }
            }
        } else {
            endStroke();
        }
    }
    if (hovered && !io.WantTextInput) {
        for (int i = 0; i < 6; i++)
            if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + i), false)) {
                cameraPreset(cam_, i);
                dirty3d_ = true;
            }
    }
    // view buttons
    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + size.y + S(4)));
    const char* names[] = {"Front", "Back", "Right", "Left", "Top", "Reset"};
    const float bw = (sizeIn.x - S(5) * 5) / 6.0f;
    for (int i = 0; i < 6; i++) {
        if (i) ImGui::SameLine(0, S(5));
        if (ImGui::Button(trId(names[i], names[i]), ImVec2(bw, 0))) {
            cameraPreset(cam_, i == 5 ? 5 : i);
            dirty3d_ = true;
        }
    }
    // hint overlay
    dl->AddText(ImVec2(pos.x + S(8), pos.y + S(6)), IM_COL32(255, 255, 255, 120), tr("3D - drag to paint, right-drag to rotate"));
    if (dualMode_) dl->AddText(ImVec2(pos.x + S(8), pos.y + size.y - S(22)), IM_COL32(120, 220, 255, 220), tr("Dual Mode on"));
}

}  // namespace sk
