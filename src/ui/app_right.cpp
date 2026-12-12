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
    drawSkinLayers();
    ImGui::Spacing();
    drawPartsPanel();
    ImGui::End();
    ImGui::PopStyleVar();
}

void App::swapMainView() {
    cfg_.mainView3D = !cfg_.mainView3D;
    viewInit_ = false;
    dirty3d_ = true;
    notify(cfg_.mainView3D ? tr("Main view: 3D model") : tr("Main view: 2D texture"), 1.5f);
}

// Small "swap" button in the corner of a view. Returns true while the mouse is over it.
bool App::drawSwapButton(const ImVec2& pos, const ImVec2& size, bool bottom) {
    const char* label = cfg_.mainView3D ? tr("Make 2D the main view") : tr("Make 3D the main view");
    ImVec2 ts = ImGui::CalcTextSize(label);
    const float bw = ts.x + S(16);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - bw - S(8), bottom ? pos.y + size.y - S(30) : pos.y + S(6)));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.14f, 0.18f, 0.75f));
    bool clicked = ImGui::Button(trId(label, "swapview"), ImVec2(bw, 0));
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s  (Tab)", tr("Swap the big and the small view"));
    const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
    if (clicked) swapMainView();
    return hot;
}

// ---- 3D view -------------------------------------------------------------------------------------------------------

void App::render3DNow(int w, int h, bool highQuality) {
    if (w < 8 || h < 8) return;
    if (img3d_.w != w || img3d_.h != h) {
        img3d_ = Image(w, h);
        tex3d_.create(w, h, false, false);
    }
    Render3DOptions opt;
    opt.ghost = true;
    opt.grid = cfg_.grid3D;
    opt.faceBorders = cfg_.borders3D;
    opt.centerLines = cfg_.centers3D;
    opt.centerPoints = cfg_.points3D;
    opt.ssaa = highQuality ? 2 : 1;
    opt.guides = renderGuides();
    if (selMaskOn_ && !lastSel3d_.empty()) opt.selection = &selMask_;
    doc_->visibleBoxes(opt.boxVisible);
    render3D(doc_->composite(), doc_->map(), doc_->layout(), cam_, opt, img3d_);
    tex3d_.upload(img3d_);
    dirty3d_ = false;
}

// Outline of the brush footprint on the model (white) and on the mirrored side (blue, Dual Mode).
void App::drawBrushFootprint3D(ImDrawList* dl, const ImVec2& pos, int pw, int ph, int tx, int ty, float fx, float fy, ImU32 col) {
    const SkinMap& m = doc_->map();
    const int res = doc_->res();
    if (tx < 0 || ty < 0 || tx >= res || ty >= res) return;
    int box = m.boxAt(tx, ty);
    if (box < 0) return;
    Face face = (Face)m.faceAt(tx, ty);
    IRect fr = m.faceRectPx(box, face);
    if (fr.w <= 0 || fr.h <= 0) return;
    float sz = tool_ == Tool::Pencil ? (float)ts_.pencilSize : tool_ == Tool::Brush ? ts_.brushSize : tool_ == Tool::Eraser ? ts_.eraserSize : tool_ == Tool::Line ? ts_.lineSize : 1.0f;
    const bool round = tool_ != Tool::Pencil && sz > 1.0f;
    std::vector<ImVec2> pts;
    auto add = [&](float x, float y) {
        float s = std::min(1.0f, std::max(0.0f, (x - fr.x) / fr.w)), t = std::min(1.0f, std::max(0.0f, (y - fr.y) / fr.h));
        float p[3], sx, sy;
        facePoint(doc_->layout(), box, face, s, t, p);
        if (projectPoint(cam_, pw, ph, p[0], p[1], p[2], sx, sy)) pts.push_back(ImVec2(pos.x + sx, pos.y + sy));
    };
    if (round) {
        float cx = fx, cy = fy;
        if (ts_.snap) {
            if ((int)std::lround(sz) % 2 == 1) { cx = std::floor(fx) + 0.5f; cy = std::floor(fy) + 0.5f; }
            else { cx = std::round(fx); cy = std::round(fy); }
        }
        const int N = 40;
        for (int i = 0; i <= N; i++) {
            float a = 6.2831853f * i / N;
            add(cx + std::cos(a) * sz * 0.5f, cy + std::sin(a) * sz * 0.5f);
        }
    } else {
        int n = std::max(1, (int)std::lround(sz));
        float x0 = std::floor(fx) - n / 2, y0 = std::floor(fy) - n / 2;
        // sample the square edges so it bends correctly across the projection
        for (int i = 0; i <= 4; i++) add(x0 + n * i / 4.0f, y0);
        for (int i = 1; i <= 4; i++) add(x0 + n, y0 + n * i / 4.0f);
        for (int i = 1; i <= 4; i++) add(x0 + n * (4 - i) / 4.0f, y0 + n);
        for (int i = 1; i <= 4; i++) add(x0, y0 + n * (4 - i) / 4.0f);
    }
    if (pts.size() > 1) {
        dl->AddPolyline(pts.data(), (int)pts.size(), IM_COL32(0, 0, 0, 200), ImDrawFlags_None, 3.0f);
        dl->AddPolyline(pts.data(), (int)pts.size(), col, ImDrawFlags_None, 1.5f);
    }
}

void App::drawFaceLine3D(ImDrawList* dl, const ImVec2& pos, int pw, int ph, int box, int face, bool vertical, float frac, ImU32 col, float width) {
    float a[3], b[3], ax, ay, bx, by;
    facePoint(doc_->layout(), box, (Face)face, vertical ? frac : 0.0f, vertical ? 0.0f : frac, a);
    facePoint(doc_->layout(), box, (Face)face, vertical ? frac : 1.0f, vertical ? 1.0f : frac, b);
    if (!projectPoint(cam_, pw, ph, a[0], a[1], a[2], ax, ay) || !projectPoint(cam_, pw, ph, b[0], b[1], b[2], bx, by)) return;
    dl->AddLine(ImVec2(pos.x + ax, pos.y + ay), ImVec2(pos.x + bx, pos.y + by), IM_COL32(0, 0, 0, 170), width + 1.5f);
    dl->AddLine(ImVec2(pos.x + ax, pos.y + ay), ImVec2(pos.x + bx, pos.y + by), col, width);
}

void App::drawView3D(const ImVec2& pos, const ImVec2& size) {
    ImGuiIO& io = ImGui::GetIO();
    const bool big = cfg_.mainView3D;
    const int pw = std::max(8, (int)size.x), ph = std::max(8, (int)size.y);
    pos3d_ = pos;
    size3d_ = size;

    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGuiWindowFlags wf = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                          ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::Begin("##view3d", nullptr, wf);
    setAnchor("view3d", pos, ImVec2(pos.x + size.x, pos.y + size.y));

    // Render: fast (scaled down, no supersampling) while the user is moving the camera or painting,
    // crisp (2x2 supersampling) as soon as things are still.
    buildSelectionMask();
    const bool interacting = orbit_ || pan3D_ || (stroke_ && strokeFrom3D_);
    const bool hq = !interacting && (double)pw * ph < 2.4e6;
    const float scale = interacting ? (big ? 0.55f : 0.8f) : 1.0f;
    const int rw = std::max(8, (int)(pw * scale)), rh = std::max(8, (int)(ph * scale));
    if (dirty3d_ || last3dW_ != rw || last3dH_ != rh || !tex3d_.valid() || last3dHQ_ != hq) {
        render3DNow(rw, rh, hq);
        last3dW_ = rw;
        last3dH_ = rh;
        last3dHQ_ = hq;
    }

    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton("##v3d", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), true);
    dl->AddImage(tex3d_.tid(), pos, ImVec2(pos.x + size.x, pos.y + size.y));

    // ---- overlay buttons (they take priority over the model underneath)
    bool uiHot = drawSwapButton(pos, size, !big);
    {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + S(8), pos.y + S(6)));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.14f, 0.18f, 0.75f));
        const char* names[] = {"Front", "Back", "Right", "Left", "Top", "Reset"};
        for (int i = 0; i < 6; i++) {
            if (i) ImGui::SameLine(0, S(4));
            if (ImGui::SmallButton(trId(names[i], names[i]))) {
                cameraPreset(cam_, i);
                dirty3d_ = true;
            }
            uiHot |= ImGui::IsItemHovered() || ImGui::IsItemActive();
        }
        ImGui::PopStyleColor();
        if (big) {
            ImGui::SetCursorScreenPos(ImVec2(pos.x + S(8), pos.y + S(34)));
            auto toggle = [&](const char* label, const char* id, bool& v, const char* tip) {
                ImGui::PushStyleColor(ImGuiCol_Button, v ? ImVec4(0.20f, 0.55f, 0.42f, 0.90f) : ImVec4(0.12f, 0.14f, 0.18f, 0.75f));
                if (ImGui::SmallButton(trId(label, id))) {
                    v = !v;
                    dirty3d_ = true;
                }
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
                uiHot |= ImGui::IsItemHovered() || ImGui::IsItemActive();
                ImGui::SameLine(0, S(4));
            };
            toggle("Grid", "g3grid", cfg_.grid3D, tr("Show the pixel grid on the model (Ctrl+G)"));
            toggle("Borders", "g3bord", cfg_.borders3D, tr("Outline every face of the model"));
            toggle("Center lines", "g3cl", cfg_.centers3D, tr("Vertical and horizontal center line of every face (Ctrl+Shift+G)"));
            toggle("Center points", "g3cp", cfg_.points3D, tr("A dot in the center of every face"));
            ImGui::NewLine();
        }
    }
    if (uiHot) hovered = false;

    const ImVec2 local(io.MousePos.x - pos.x, io.MousePos.y - pos.y);
    bool ed[kBoxCount], vis[kBoxCount];
    editable(ed);
    doc_->visibleBoxes(vis);
    const bool tool3D = tool_ == Tool::Pencil || tool_ == Tool::Brush || tool_ == Tool::Eraser || tool_ == Tool::Line;
    hover3dValid_ = false;
    Hit hoverEd;
    bool hoverEdValid = false;
    if (hovered && !float_.active && !orbit_ && !pan3D_) {
        if (tool3D || tool_ == Tool::Bucket) hoverEdValid = pick3D(doc_->map(), doc_->layout(), cam_, pw, ph, local.x, local.y, ed, nullptr, hoverEd);
        Hit h;
        if (pick3D(doc_->map(), doc_->layout(), cam_, pw, ph, local.x, local.y, vis, &doc_->composite(), h)) {
            hover3d_ = h;
            hover3dValid_ = true;
        } else if (hoverEdValid) {
            hover3d_ = hoverEd;
            hover3dValid_ = true;
        }
    }
    // what the Select / Gradient / Guide tools act on: the face of the layer you are editing (like painting does), or else any visible face
    Hit selHit;
    bool selHitValid = false;
    if (hovered && !float_.active && !orbit_ && !pan3D_ && (tool_ == Tool::Select || tool_ == Tool::Gradient || tool_ == Tool::Guide)) {
        selHitValid = pick3D(doc_->map(), doc_->layout(), cam_, pw, ph, local.x, local.y, ed, nullptr, selHit) ||
                      pick3D(doc_->map(), doc_->layout(), cam_, pw, ph, local.x, local.y, vis, nullptr, selHit);
        if (selHitValid) {
            hover3d_ = selHit;
            hover3dValid_ = true;
        }
    }
    if (hovered && io.MouseWheel != 0 && !io.KeyCtrl) {
        cam_.dist = std::min(260.0f, std::max(14.0f, cam_.dist * std::pow(0.9f, io.MouseWheel)));
        dirty3d_ = true;
    }
    // camera: right drag = orbit, middle drag (or Space + left drag) = move, Alt + left drag = orbit
    const bool space = ImGui::IsKeyDown(ImGuiKey_Space) && !io.WantTextInput;
    if (hovered && !orbit_ && !pan3D_) {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || (io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left))) orbit_ = true;
        else if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) || (space && ImGui::IsMouseClicked(ImGuiMouseButton_Left))) pan3D_ = true;
    }
    if (hovered && !orbit_ && !pan3D_ && !stroke_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !float_.active) {
        Hit h;
        if (tool3D || tool_ == Tool::Bucket) {
            bool hit = hoverEdValid;
            if (hit) {
                h = hoverEd;
                if (tool3D) beginStroke(h.fx, h.fy, tool_, true);
                else bucketAt(h.tx, h.ty);
            } else {
                orbit_ = true;  // dragging the background rotates the model
            }
        } else if (tool_ == Tool::Select) {
            if (selHitValid) {
                sel3dActive_ = true;
                sel3dMoved_ = false;
                sel3dAdd_ = io.KeyShift;
                sel3dBox_ = selHit.box;
                sel3dFace_ = (int)selHit.face;
                sel3dPress_ = io.MousePos;
                sel3dStart_ = ImVec2(selHit.fx, selHit.fy);
                sel3dPreview_ = IRect();
            } else {
                orbit_ = true;  // empty space: rotate; a plain click there deselects
                selBgClick_ = true;
                sel3dPress_ = io.MousePos;
            }
        } else if (tool_ == Tool::Gradient) {
            if (selHitValid && !sel_.empty() && grad_.span != GradSpan::Model) {
                gradAxisDrag_ = true;
                gradAxisBox_ = selHit.box;
                gradAxisFace_ = (int)selHit.face;
                sel3dPress_ = io.MousePos;
                setGradientAxis(selHit.fx, selHit.fy, selHit.fx, selHit.fy, false);
                grad_.useAxis = false;
            } else {
                orbit_ = true;
            }
        } else if (tool_ == Tool::Guide) {
            if (selHitValid) {
                IRect fr = doc_->map().faceRectPx(selHit.box, selHit.face);
                if (io.KeyCtrl) removeGuideNear(selHit.box, (int)selHit.face, selHit.fx - fr.x, selHit.fy - fr.y, 0.8f);
                else addGuidesAt(selHit.box, (int)selHit.face, selHit.fx - fr.x, selHit.fy - fr.y);
            } else {
                orbit_ = true;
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
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            cam_.yaw -= io.MouseDelta.x * 0.55f;
            cam_.pitch = std::min(89.0f, std::max(-89.0f, cam_.pitch + io.MouseDelta.y * 0.45f));
            if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) dirty3d_ = true;
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else {
            orbit_ = false;
            if (selBgClick_) {
                ImVec2 d(io.MousePos.x - sel3dPress_.x, io.MousePos.y - sel3dPress_.y);
                if (d.x * d.x + d.y * d.y < S(4) * S(4)) sel_.clear();
            }
            selBgClick_ = false;
            dirty3d_ = true;  // re-render in full quality
        }
    }
    // rectangle selection on one face of the model
    if (sel3dActive_) {
        const Face f = (Face)sel3dFace_;
        IRect fr = doc_->map().faceRectPx(sel3dBox_, f);
        float s = 0.5f, t = 0.5f;
        bool ok = facePlaneHit(doc_->layout(), cam_, pw, ph, local.x, local.y, sel3dBox_, f, s, t);
        if (!ok) {
            s = (sel3dStart_.x - fr.x) / std::max(1, fr.w);
            t = (sel3dStart_.y - fr.y) / std::max(1, fr.h);
        }
        s = std::min(1.0f, std::max(0.0f, s));
        t = std::min(1.0f, std::max(0.0f, t));
        const float cx = fr.x + s * fr.w, cy = fr.y + t * fr.h;
        ImVec2 d(io.MousePos.x - sel3dPress_.x, io.MousePos.y - sel3dPress_.y);
        if (d.x * d.x + d.y * d.y > S(4) * S(4)) sel3dMoved_ = true;
        int x0 = (int)std::floor(std::min(sel3dStart_.x, cx)), y0 = (int)std::floor(std::min(sel3dStart_.y, cy));
        int x1 = (int)std::ceil(std::max(sel3dStart_.x, cx)), y1 = (int)std::ceil(std::max(sel3dStart_.y, cy));
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        IRect rect = IRect(x0, y0, x1 - x0, y1 - y0).intersect(fr);
        IRect result = sel3dMoved_ ? rect : fr;  // a plain click selects the whole face
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            sel3dPreview_ = result;
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        } else {
            if (!sel3dAdd_) sel_.clear();
            if (!result.empty()) sel_.push_back(result);
            sel3dActive_ = false;
            sel3dPreview_ = IRect();
        }
    }
    // gradient line drawn on a face of the model
    if (gradAxisDrag_ && gradAxisBox_ >= 0) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            IRect fr = doc_->map().faceRectPx(gradAxisBox_, (Face)gradAxisFace_);
            float s, t;
            if (facePlaneHit(doc_->layout(), cam_, pw, ph, local.x, local.y, gradAxisBox_, (Face)gradAxisFace_, s, t)) {
                ImVec2 d(io.MousePos.x - sel3dPress_.x, io.MousePos.y - sel3dPress_.y);
                if (d.x * d.x + d.y * d.y > S(3) * S(3) || grad_.useAxis) setGradientAxis(grad_.ax0, grad_.ay0, fr.x + s * fr.w, fr.y + t * fr.h, false);
            }
        } else {
            gradAxisDrag_ = false;
            setGradientAxis(grad_.ax0, grad_.ay0, grad_.ax1, grad_.ay1, true);
        }
    }
    if (pan3D_) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || (space && ImGui::IsMouseDown(ImGuiMouseButton_Left))) {
            panCamera(cam_, io.MouseDelta.x, io.MouseDelta.y, ph);
            if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) dirty3d_ = true;
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else {
            pan3D_ = false;
            dirty3d_ = true;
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
            dirty3d_ = true;
        }
    }
    if (hovered && !io.WantTextInput && !io.KeyCtrl) {
        for (int i = 0; i < 6; i++)
            if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + i), false)) {
                cameraPreset(cam_, i);
                dirty3d_ = true;
            }
    }

    // ---- the Guide tool: where a click would put the lines, and how far they are from the edges
    if (tool_ == Tool::Guide && selHitValid && !orbit_ && !pan3D_) {
        IRect fr = doc_->map().faceRectPx(selHit.box, selHit.face);
        const float lu = selHit.fx - fr.x, lv = selHit.fy - fr.y;
        float u = snapGuide(std::min(std::max(lu, 0.0f), (float)fr.w)), v = snapGuide(std::min(std::max(lv, 0.0f), (float)fr.h));
        const ImU32 pc = IM_COL32(255, 205, 100, 235);
        const int fc = (int)selHit.face;
        if (guideDir_ == 0 || guideDir_ == 2) {
            drawFaceLine3D(dl, pos, pw, ph, selHit.box, fc, true, u / fr.w, pc, 2.0f);
            if (guideSym_ && std::fabs(u - fr.w * 0.5f) > 1e-3f) drawFaceLine3D(dl, pos, pw, ph, selHit.box, fc, true, 1.0f - u / fr.w, pc, 2.0f);
        }
        if (guideDir_ == 1 || guideDir_ == 2) drawFaceLine3D(dl, pos, pw, ph, selHit.box, fc, false, v / fr.h, pc, 2.0f);
        ImGui::SetTooltip("%s", guideReadout(selHit.box, fc, lu, lv).c_str());
    }
    // gradient line
    const int axBox = doc_->map().boxAt((int)std::floor(grad_.ax0), (int)std::floor(grad_.ay0));
    const int axFace = doc_->map().faceAt((int)std::floor(grad_.ax0), (int)std::floor(grad_.ay0));
    if (tool_ == Tool::Gradient && gradSession_ && grad_.useAxis && grad_.span != GradSpan::Model && axBox >= 0 && axFace >= 0 &&
        faceFacesCamera(doc_->layout(), cam_, axBox, (Face)axFace)) {
        IRect fr = doc_->map().faceRectPx(axBox, (Face)axFace);
        float a[3], b[3], sx0, sy0, sx1, sy1;
        facePoint(doc_->layout(), axBox, (Face)axFace, (grad_.ax0 - fr.x) / fr.w, (grad_.ay0 - fr.y) / fr.h, a);
        facePoint(doc_->layout(), axBox, (Face)axFace, (grad_.ax1 - fr.x) / fr.w, (grad_.ay1 - fr.y) / fr.h, b);
        if (projectPoint(cam_, pw, ph, a[0], a[1], a[2], sx0, sy0) && projectPoint(cam_, pw, ph, b[0], b[1], b[2], sx1, sy1)) {
            dl->AddLine(ImVec2(pos.x + sx0, pos.y + sy0), ImVec2(pos.x + sx1, pos.y + sy1), IM_COL32(0, 0, 0, 200), 4.0f);
            dl->AddLine(ImVec2(pos.x + sx0, pos.y + sy0), ImVec2(pos.x + sx1, pos.y + sy1), IM_COL32(255, 255, 255, 240), 2.0f);
            dl->AddCircleFilled(ImVec2(pos.x + sx0, pos.y + sy0), S(5), IM_COL32(255, 255, 255, 255));
            dl->AddCircleFilled(ImVec2(pos.x + sx1, pos.y + sy1), S(5), IM_COL32(60, 200, 150, 255));
        }
    }

    // ---- brush footprint on the model (what you see is where the paint lands)
    if (hoverEdValid && !orbit_ && !pan3D_ && !stroke_ && !tutorialActive_ && !showWelcome_) {
        drawBrushFootprint3D(dl, pos, pw, ph, hoverEd.tx, hoverEd.ty, hoverEd.fx, hoverEd.fy, IM_COL32(255, 255, 255, 235));
        if (dualMode_) {
            int mi = doc_->map().mirrorOf((size_t)hoverEd.ty * doc_->res() + hoverEd.tx);
            if (mi >= 0) {
                int mx = mi % doc_->res(), my = mi / doc_->res();
                drawBrushFootprint3D(dl, pos, pw, ph, mx, my, mx + 0.5f, my + 0.5f, IM_COL32(120, 220, 255, 230));
            }
        }
    }

    // hints
    if (big) {
        dl->AddText(ImVec2(pos.x + S(10), pos.y + size.y - S(22)), IM_COL32(255, 255, 255, 110),
                    tr("Paint on the model  |  Right-drag: rotate  |  Middle-drag: move  |  Wheel: zoom"));
        if (dualMode_) dl->AddText(ImVec2(pos.x + size.x - S(110), pos.y + size.y - S(22)), IM_COL32(120, 220, 255, 230), tr("Dual Mode on"));
    }
    dl->PopClipRect();
    ImGui::End();
    ImGui::PopStyleVar(2);
}

}  // namespace sk
