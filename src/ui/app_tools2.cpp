// Gradient tool (zones), Guide tool and the helpers for selecting in the 3D view.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "app.h"

namespace sk {

namespace {
const char* kGradTypeNames[kGradTypeCount] = {"Linear", "Reflected", "Radial", "Angular", "Diamond"};
const char* kGradSpanNames[kGradSpanCount] = {"Whole selection", "Each zone", "Each face", "3D model (continuous)"};
const char* kGradBlendNames[kGradBlendCount] = {"Replace", "Normal", "Multiply", "Screen", "Overlay"};
const char* kGradInterpNames[2] = {"RGB", "HSL"};

float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

Color fromVec(const float* f) {
    auto q = [](float v) { return (uint8_t)std::lround(clamp01(v) * 255.0f); };
    return Color(q(f[0]), q(f[1]), q(f[2]), q(f[3]));
}

struct GradPreset {
    const char* name;
    std::vector<GradStop> stops;
};
}  // namespace

// ====================================================================================================
// Gradient tool
// ====================================================================================================

void App::cancelGradient(bool restore) {
    if (!gradSession_) return;
    if (restore) {
        Image* img = doc_ ? doc_->partImage(gradPart_) : nullptr;
        if (img && !gradLast_.empty() && gradBase_.w == img->w) {
            IRect r = gradLast_.intersect(img->bounds());
            for (int y = r.y; y < r.bottom(); y++)
                for (int x = r.x; x < r.right(); x++) img->at(x, y) = gradBase_.at(x, y);
            doc_->markDirty(r);
            syncDocument();
        }
    }
    gradSession_ = false;
    gradCap_.reset();
    gradBase_ = Image();
    gradLast_ = IRect();
    gradSel_.clear();
}

void App::updateGradient() {
    if (!doc_) return;
    if (tool_ != Tool::Gradient || sel_.empty() || float_.active) {
        if (gradSession_) cancelGradient();
        gradDirty_ = tool_ == Tool::Gradient;  // preview again as soon as there is something to do
        return;
    }
    if (!gradInit_) {
        grad_.stops = {{0.0f, primary_}, {1.0f, secondary_}};
        gradInit_ = true;
    }
    if (gradSession_ && gradPart_ != doc_->activePart) cancelGradient();
    if (sel_ != gradSel_) gradDirty_ = true;
    if (!gradDirty_ || fork_.open || stroke_ || moveActive_) return;
    gradDirty_ = false;
    Image* img = doc_->activeImage();
    if (!img) return;
    if (!gradSession_) {
        gradBase_ = *img;
        gradCap_ = std::make_unique<EditCapture>(*doc_, std::vector<int>{doc_->activePart}, false);
        gradPart_ = doc_->activePart;
        gradSession_ = true;
        gradLast_ = IRect();
    } else if (!gradLast_.empty()) {
        IRect r = gradLast_.intersect(img->bounds());
        for (int y = r.y; y < r.bottom(); y++)
            for (int x = r.x; x < r.right(); x++) img->at(x, y) = gradBase_.at(x, y);
        doc_->markDirty(r);
    }
    gradSel_ = sel_;
    bool ed[kBoxCount];
    editable(ed);
    IRect before = gradLast_;
    gradLast_ = applyGradient(*doc_, gradPart_, sel_, grad_, ed);
    doc_->markDirty(before.unite(gradLast_));
    syncDocument();
}

void App::commitGradient() {
    if (!gradSession_) return;
    if (gradLast_.empty()) {
        notify(tr("Nothing to paint here: the selected zone is empty or on a locked layer."), 3.0f);
        cancelGradient();
        return;
    }
    gradCommitting_ = true;
    if (!ensureFork([this] { commitGradient(); })) {
        gradCommitting_ = false;
        return;
    }
    syncDocument();
    commitEdit(gradCap_->finish(*doc_, tr("Gradient")));
    gradSession_ = false;
    gradCap_.reset();
    gradBase_ = Image();
    gradLast_ = IRect();
    gradDirty_ = false;
    gradCommitting_ = false;
    notify(tr("Gradient applied."), 1.5f);
}

void App::setGradientAxis(float x0, float y0, float x1, float y1, bool finish) {
    grad_.useAxis = true;
    grad_.ax0 = x0;
    grad_.ay0 = y0;
    grad_.ax1 = x1;
    grad_.ay1 = y1;
    if (finish && std::fabs(x1 - x0) + std::fabs(y1 - y0) < 0.5f) grad_.useAxis = false;
    gradDirty_ = true;
}

void App::drawGradientAxis2D(ImDrawList* dl, const ImVec2& origin) {
    if (tool_ != Tool::Gradient || !gradSession_ || !grad_.useAxis || grad_.span == GradSpan::Model) return;
    ImVec2 a(origin.x + grad_.ax0 * zoom_, origin.y + grad_.ay0 * zoom_), b(origin.x + grad_.ax1 * zoom_, origin.y + grad_.ay1 * zoom_);
    dl->AddLine(a, b, IM_COL32(0, 0, 0, 200), 4.0f);
    dl->AddLine(a, b, IM_COL32(255, 255, 255, 240), 2.0f);
    dl->AddCircleFilled(a, S(5), IM_COL32(255, 255, 255, 255));
    dl->AddCircle(a, S(5), IM_COL32(0, 0, 0, 255), 0, 1.5f);
    dl->AddCircleFilled(b, S(5), IM_COL32(60, 200, 150, 255));
    dl->AddCircle(b, S(5), IM_COL32(0, 0, 0, 255), 0, 1.5f);
}

// The color ramp with its stops: click to add a stop, drag to move it, right-click to remove it.
void App::drawGradientBar(float width) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float bh = S(22), hh = S(15);
    ImGui::InvisibleButton("##gbar", ImVec2(width, bh + hh));
    const bool hov = ImGui::IsItemHovered();
    const ImGuiIO& io = ImGui::GetIO();
    // checker (so transparency is visible) + the ramp
    const float cs = S(6);
    for (float x = 0; x < width; x += cs)
        for (int r = 0; r < 4; r++) {
            float y = r * cs;
            if (y >= bh) break;
            bool dark = ((int)(x / cs) + r) & 1;
            dl->AddRectFilled(ImVec2(p.x + x, p.y + y), ImVec2(p.x + std::min(width, x + cs), p.y + std::min(bh, y + cs)),
                              dark ? IM_COL32(70, 74, 84, 255) : IM_COL32(104, 110, 124, 255));
        }
    const int N = std::max(8, (int)(width / 4));
    for (int i = 0; i < N; i++) {
        float t0 = (float)i / N, t1 = (float)(i + 1) / N;
        ImU32 c0 = col32(sampleGradient(grad_, t0)), c1 = col32(sampleGradient(grad_, t1));
        dl->AddRectFilledMultiColor(ImVec2(p.x + t0 * width, p.y), ImVec2(p.x + t1 * width + 1, p.y + bh), c0, c1, c1, c0);
    }
    dl->AddRect(p, ImVec2(p.x + width, p.y + bh), IM_COL32(0, 0, 0, 200));

    auto stopX = [&](int i) { return p.x + grad_.stops[i].pos * width; };
    int hot = -1;
    if (hov)
        for (int i = (int)grad_.stops.size() - 1; i >= 0; i--)
            if (std::fabs(io.MousePos.x - stopX(i)) <= S(7) && io.MousePos.y >= p.y + bh - S(3)) {
                hot = i;
                break;
            }
    auto sortKeep = [&](int idx) {
        GradStop keep = grad_.stops[idx];
        std::stable_sort(grad_.stops.begin(), grad_.stops.end(), [](const GradStop& a, const GradStop& b) { return a.pos < b.pos; });
        for (int i = 0; i < (int)grad_.stops.size(); i++)
            if (grad_.stops[i].pos == keep.pos && grad_.stops[i].color == keep.color) return i;
        return idx;
    };
    if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (hot >= 0) {
            gradStop_ = hot;
            gradDragStop_ = hot;
        } else if (io.MousePos.y < p.y + bh) {
            float t = clamp01((io.MousePos.x - p.x) / width);
            grad_.stops.push_back({t, sampleGradient(grad_, t)});
            gradStop_ = sortKeep((int)grad_.stops.size() - 1);
            gradDragStop_ = gradStop_;
            gradDirty_ = true;
        }
    }
    if (hov && hot >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && grad_.stops.size() > 2) {
        grad_.stops.erase(grad_.stops.begin() + hot);
        gradStop_ = std::min(gradStop_, (int)grad_.stops.size() - 1);
        gradDragStop_ = -1;
        gradDirty_ = true;
    }
    if (gradDragStop_ >= 0) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && gradDragStop_ < (int)grad_.stops.size()) {
            float t = clamp01((io.MousePos.x - p.x) / width);
            if (std::fabs(t - grad_.stops[gradDragStop_].pos) > 1e-5f) {
                grad_.stops[gradDragStop_].pos = t;
                gradDragStop_ = sortKeep(gradDragStop_);
                gradStop_ = gradDragStop_;
                gradDirty_ = true;
            }
        } else {
            gradDragStop_ = -1;
        }
    }
    gradStop_ = std::max(0, std::min(gradStop_, (int)grad_.stops.size() - 1));
    for (int i = 0; i < (int)grad_.stops.size(); i++) {
        float x = stopX(i), y0 = p.y + bh, y1 = p.y + bh + hh;
        bool sel = i == gradStop_;
        dl->AddTriangleFilled(ImVec2(x, y0), ImVec2(x - S(6), y1), ImVec2(x + S(6), y1), col32(Color(grad_.stops[i].color.r, grad_.stops[i].color.g, grad_.stops[i].color.b, 255)));
        dl->AddTriangle(ImVec2(x, y0), ImVec2(x - S(6), y1), ImVec2(x + S(6), y1), sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(0, 0, 0, 220), sel ? 2.0f : 1.2f);
    }
    if (hov && hot >= 0) ImGui::SetTooltip("%s", tr("Drag to move, right-click to remove"));
    else if (hov) ImGui::SetTooltip("%s", tr("Click on the bar to add a color"));
}

void App::drawGradientWindow() {
    if (tool_ != Tool::Gradient || !doc_) return;
    ImGui::SetNextWindowPos(ImVec2(mainViewPos_.x + S(14), mainViewPos_.y + S(84)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(S(350), 0), ImGuiCond_Always);
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing;
    if (!ImGui::Begin((std::string(tr("Gradient")) + "###gradwin").c_str(), nullptr, fl)) {
        ImGui::End();
        return;
    }
    setAnchor("gradient", ImGui::GetWindowPos(), ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth(), ImGui::GetWindowPos().y + ImGui::GetWindowHeight()));
    const float W = ImGui::GetContentRegionAvail().x;
    bool ch = false;
    auto names = [](const char* const* arr, int n, std::vector<std::string>& out) {
        out.clear();
        for (int i = 0; i < n; i++) out.push_back(tr(arr[i]));
    };
    auto combo = [&](const char* label, const char* id, auto& ev, const char* const* arr, int n) {
        int v = (int)ev;
        std::vector<std::string> tmp;
        names(arr, n, tmp);
        ImGui::SetNextItemWidth(W * 0.58f);
        if (ImGui::BeginCombo(trId(label, id), tmp[v].c_str())) {
            for (int i = 0; i < n; i++)
                if (ImGui::Selectable(tmp[i].c_str(), i == v)) {
                    v = i;
                    ch = true;
                }
            ImGui::EndCombo();
        }
        ev = static_cast<std::remove_reference_t<decltype(ev)>>(v);
    };

    if (sel_.empty()) {
        ImGui::TextWrapped("%s", tr("Select a zone first: use the Select tool in the 2D skin or directly on the 3D model (click a face to select it all)."));
        if (ImGui::Button(trId("Select everything", "gsa2"))) opSelectAll();
        ImGui::Separator();
    }

    // ---- colors
    drawGradientBar(W);
    gradStop_ = std::max(0, std::min(gradStop_, (int)grad_.stops.size() - 1));
    {
        GradStop& st = grad_.stops[gradStop_];
        float col[4] = {st.color.r / 255.0f, st.color.g / 255.0f, st.color.b / 255.0f, st.color.a / 255.0f};
        ImGui::SetNextItemWidth(W - S(4));
        if (ImGui::ColorEdit4("##stopcol", col, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_Uint8 | ImGuiColorEditFlags_PickerHueWheel)) {
            st.color = fromVec(col);
            ch = true;
        }
        float pos = st.pos * 100.0f;
        ImGui::SetNextItemWidth(W * 0.58f);
        if (ImGui::SliderFloat(trId("Position", "gpos"), &pos, 0, 100, "%.0f%%")) {
            st.pos = pos / 100.0f;
            GradStop keep = st;
            std::stable_sort(grad_.stops.begin(), grad_.stops.end(), [](const GradStop& a, const GradStop& b) { return a.pos < b.pos; });
            for (int i = 0; i < (int)grad_.stops.size(); i++)
                if (grad_.stops[i].pos == keep.pos && grad_.stops[i].color == keep.color) gradStop_ = i;
            ch = true;
        }
    }
    if (ImGui::SmallButton(trId("Use my colors", "gmine"))) {
        grad_.stops.front().color = primary_;
        grad_.stops.back().color = secondary_;
        ch = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("First stop = primary color, last stop = secondary color"));
    ImGui::SameLine();
    if (ImGui::SmallButton(trId("Add color", "gadd"))) {
        float t = 0.5f;
        grad_.stops.push_back({t, sampleGradient(grad_, t)});
        std::stable_sort(grad_.stops.begin(), grad_.stops.end(), [](const GradStop& a, const GradStop& b) { return a.pos < b.pos; });
        ch = true;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(trId("Remove", "grem")) && grad_.stops.size() > 2) {
        grad_.stops.erase(grad_.stops.begin() + gradStop_);
        gradStop_ = 0;
        ch = true;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(trId("Flip", "gflip"))) {
        for (auto& s : grad_.stops) s.pos = 1.0f - s.pos;
        std::stable_sort(grad_.stops.begin(), grad_.stops.end(), [](const GradStop& a, const GradStop& b) { return a.pos < b.pos; });
        gradStop_ = (int)grad_.stops.size() - 1 - gradStop_;
        ch = true;
    }
    {
        ImGui::SetNextItemWidth(W * 0.58f);
        if (ImGui::BeginCombo(trId("Presets", "gpre"), tr("Pick..."))) {
            Color tr0 = primary_;
            tr0.a = 0;
            static const char* kGradPresetNames[] = {"Primary to secondary", "Black to white", "Primary to transparent", "Rainbow", "Sunset", "Ocean", "Fire", "Skin shade"};
            std::vector<std::vector<GradStop>> sets = {
                {{0, primary_}, {1, secondary_}},
                {{0, Color(0, 0, 0, 255)}, {1, Color(255, 255, 255, 255)}},
                {{0, primary_}, {1, tr0}},
                {{0, Color(255, 60, 60, 255)}, {0.2f, Color(255, 190, 40, 255)}, {0.4f, Color(90, 220, 90, 255)}, {0.6f, Color(60, 200, 230, 255)}, {0.8f, Color(80, 90, 240, 255)}, {1, Color(200, 80, 230, 255)}},
                {{0, Color(255, 214, 120, 255)}, {0.5f, Color(240, 90, 110, 255)}, {1, Color(70, 40, 130, 255)}},
                {{0, Color(150, 235, 235, 255)}, {0.5f, Color(40, 140, 200, 255)}, {1, Color(15, 40, 110, 255)}},
                {{0, Color(255, 245, 160, 255)}, {0.4f, Color(255, 150, 30, 255)}, {0.75f, Color(200, 40, 20, 255)}, {1, Color(50, 10, 10, 255)}},
                {{0, Color(255, 224, 189, 255)}, {1, Color(140, 90, 60, 255)}},
            };
            for (int i = 0; i < 8; i++)
                if (ImGui::Selectable(tr(kGradPresetNames[i]))) {
                    grad_.stops = sets[i];
                    gradStop_ = 0;
                    ch = true;
                }
            ImGui::EndCombo();
        }
    }
    ImGui::Separator();

    // ---- shape
    combo("Shape", "gtype", grad_.type, kGradTypeNames, kGradTypeCount);
    const bool linearish = grad_.type == GradType::Linear || grad_.type == GradType::Reflected;
    const bool centered = grad_.type == GradType::Radial || grad_.type == GradType::Angular || grad_.type == GradType::Diamond;
    const bool byHand = grad_.useAxis && grad_.span != GradSpan::Model;
    if (byHand) {
        ImGui::TextColored(ImVec4(0.55f, 0.95f, 0.75f, 1), "%s", tr("Using the line you drew."));
        ImGui::SameLine();
        if (ImGui::SmallButton(trId("Reset line", "grst"))) {
            grad_.useAxis = false;
            ch = true;
        }
    } else {
        if (linearish || grad_.type == GradType::Angular) {
            ImGui::SetNextItemWidth(W * 0.58f);
            if (ImGui::SliderFloat(trId("Angle", "gang"), &grad_.angle, 0, 360, "%.0f deg")) ch = true;
        }
        if (centered) {
            float cx = grad_.cx * 100, cy = grad_.cy * 100;
            ImGui::SetNextItemWidth(W * 0.58f);
            if (ImGui::SliderFloat(trId("Center X", "gcx"), &cx, 0, 100, "%.0f%%")) { grad_.cx = cx / 100; ch = true; }
            ImGui::SetNextItemWidth(W * 0.58f);
            if (ImGui::SliderFloat(trId("Center Y", "gcy"), &cy, 0, 100, "%.0f%%")) { grad_.cy = cy / 100; ch = true; }
        }
    }
    {
        float sc = grad_.scale * 100, of = grad_.offset * 100;
        ImGui::SetNextItemWidth(W * 0.58f);
        if (ImGui::SliderFloat(trId("Size", "gscale"), &sc, 10, 400, "%.0f%%")) { grad_.scale = sc / 100; ch = true; }
        ImGui::SetNextItemWidth(W * 0.58f);
        if (ImGui::SliderFloat(trId("Shift", "goff"), &of, -100, 100, "%.0f%%")) { grad_.offset = of / 100; ch = true; }
    }
    if (!byHand && grad_.span != GradSpan::Model) {
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled("%s", tr("Tip: drag on the skin or the model to draw the line yourself."));
        ImGui::PopTextWrapPos();
    }
    ImGui::Separator();

    // ---- zone behaviour
    combo("Spread over", "gspan", grad_.span, kGradSpanNames, kGradSpanCount);
    if (ImGui::IsItemHovered() || ImGui::IsItemActive())
        ImGui::SetTooltip("%s", tr("Whole selection: one gradient over everything. Each zone / face: every rectangle or face gets its own. 3D model: follows the real height and width of the body across all faces."));
    if (ImGui::Checkbox(trId("Reverse", "grev"), &grad_.reverse)) ch = true;
    ImGui::SameLine();
    if (ImGui::Checkbox(trId("Keep transparency", "gkeep"), &grad_.keepAlpha)) ch = true;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Only recolor pixels that already have paint; empty pixels stay empty."));
    ImGui::Separator();

    // ---- look
    combo("Blend", "gblend", grad_.blend, kGradBlendNames, kGradBlendCount);
    {
        float op = grad_.opacity * 100;
        ImGui::SetNextItemWidth(W * 0.58f);
        if (ImGui::SliderFloat(trId("Opacity", "gop"), &op, 1, 100, "%.0f%%")) { grad_.opacity = op / 100; ch = true; }
        ImGui::SetNextItemWidth(W * 0.58f);
        if (ImGui::SliderInt(trId("Bands", "gsteps"), &grad_.steps, 0, 16, grad_.steps < 2 ? "smooth" : "%d")) ch = true;
        if (grad_.steps == 1) grad_.steps = 2;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Smooth, or a number of flat bands (nice for pixel art shading)."));
        ImGui::BeginDisabled(grad_.steps < 2);
        float dt = grad_.dither * 100;
        ImGui::SetNextItemWidth(W * 0.58f);
        if (ImGui::SliderFloat(trId("Dither", "gdith"), &dt, 0, 100, "%.0f%%")) { grad_.dither = dt / 100; ch = true; }
        ImGui::EndDisabled();
    }
    combo("Blend colors in", "ginterp", grad_.interp, kGradInterpNames, 2);
    ImGui::Separator();

    ImGui::BeginDisabled(!gradSession_);
    if (ImGui::Button(trId("Apply", "gok"), ImVec2(W * 0.48f, 0))) commitGradient();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(trId("Cancel", "gno"), ImVec2(W * 0.48f, 0))) {
        cancelGradient();
        sel_.clear();
    }
    if (ch) gradDirty_ = true;
    ImGui::End();
}

// ====================================================================================================
// Guides
// ====================================================================================================

float App::snapGuide(float u) const {
    switch (guideSnap_) {
        case 0: return std::round(u);
        case 1: return std::floor(u) + 0.5f;
        default: return std::round(u * 2.0f) / 2.0f;
    }
}

void App::addGuide(int box, int face, bool vertical, float frac) {
    box &= ~1;  // a guide belongs to the body part: it shows on the base and on the outer layer
    frac = clamp01(frac);
    for (auto& g : doc_->guides)
        if (g.box == box && g.face == face && g.vertical == vertical && std::fabs(g.pos - frac) < 1e-4f) return;
    Guide g;
    g.box = box;
    g.face = face;
    g.vertical = vertical;
    g.pos = frac;
    doc_->guides.push_back(g);
    dirty3d_ = true;
}

void App::addGuidesAt(int box, int face, float lu, float lv) {
    IRect fr = doc_->map().faceRectPx(box, (Face)face);
    if (fr.empty()) return;
    if (guideDir_ == 0 || guideDir_ == 2) {
        float f = snapGuide(std::min(std::max(lu, 0.0f), (float)fr.w)) / fr.w;
        addGuide(box, face, true, f);
        if (guideSym_ && std::fabs(f - 0.5f) > 1e-4f) addGuide(box, face, true, 1.0f - f);
    }
    if (guideDir_ == 1 || guideDir_ == 2) addGuide(box, face, false, snapGuide(std::min(std::max(lv, 0.0f), (float)fr.h)) / fr.h);
}

void App::removeGuideNear(int box, int face, float lu, float lv, float tolerance) {
    IRect fr = doc_->map().faceRectPx(box, (Face)face);
    if (fr.empty()) return;
    int best = -1;
    float bd = tolerance;
    for (int i = 0; i < (int)doc_->guides.size(); i++) {
        const Guide& g = doc_->guides[i];
        if (g.box != (box & ~1) || g.face != face) continue;
        float d = g.vertical ? std::fabs(lu - g.pos * fr.w) : std::fabs(lv - g.pos * fr.h);
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    if (best < 0) return;
    Guide gone = doc_->guides[best];
    doc_->guides.erase(doc_->guides.begin() + best);
    if (guideSym_ && gone.vertical)
        for (int i = 0; i < (int)doc_->guides.size(); i++) {
            const Guide& g = doc_->guides[i];
            if (g.box == gone.box && g.face == gone.face && g.vertical && std::fabs(g.pos - (1.0f - gone.pos)) < 1e-3f) {
                doc_->guides.erase(doc_->guides.begin() + i);
                break;
            }
        }
    dirty3d_ = true;
}

// Ready-made guide sets for the front of the head (positions are in 64x64 skin pixels).
void App::guideTemplate(int which) {
    auto V = [&](float x) { addGuide(0, (int)Face::Front, true, x / 8.0f); };
    auto H = [&](float y) { addGuide(0, (int)Face::Front, false, y / 8.0f); };
    switch (which) {
        case 0: V(1); V(3); V(5); V(7); H(4); H(5); break;
        case 1: V(1); V(3); V(5); V(7); H(3); H(5); break;
        case 2: V(2); V(3); V(5); V(6); H(3); H(5); break;
        case 3: V(1); V(3); V(5); V(7); H(4); H(5); H(6); H(7); break;
        default: V(4); H(4); break;
    }
    cfg_.userGuides = true;
    dirty3d_ = true;
    notify(tr("Guides added to the front of the head. Both eyes line up with them."), 3.0f);
}

std::vector<RenderGuide> App::renderGuides() const {
    std::vector<RenderGuide> out;
    if (!cfg_.userGuides || !doc_) return out;
    for (const Guide& g : doc_->guides) {
        out.push_back({g.box, g.face, g.vertical, g.pos});
        out.push_back({g.box | 1, g.face, g.vertical, g.pos});
    }
    return out;
}

std::string App::guideReadout(int box, int face, float lu, float lv) const {
    IRect fr = doc_->map().faceRectPx(box, (Face)face);
    if (fr.empty()) return "";
    float u = snapGuide(std::min(std::max(lu, 0.0f), (float)fr.w)), v = snapGuide(std::min(std::max(lv, 0.0f), (float)fr.h));
    char a[160], b[160];
    std::snprintf(a, sizeof a, tr("x: %.1f from the left, %.1f from the right"), u, fr.w - u);
    std::snprintf(b, sizeof b, tr("y: %.1f from the top, %.1f from the bottom"), v, fr.h - v);
    std::string s = std::string(tr(doc_->layout().box(box).name)) + " / " + tr(faceName((Face)face)) + "\n" + a + "\n" + b;
    if (guideSym_ && guideDir_ != 1) {
        char c[120];
        std::snprintf(c, sizeof c, tr("mirrored x: %.1f"), fr.w - u);
        s += std::string("\n") + c;
    }
    return s;
}

int App::hitGuide2D(const ImVec2& origin, const ImVec2& mouse) const {
    if (!cfg_.userGuides || !doc_) return -1;
    bool vis[kBoxCount];
    doc_->visibleBoxes(vis);
    int best = -1;
    float bd = S(6);
    for (int i = 0; i < (int)doc_->guides.size(); i++) {
        const Guide& g = doc_->guides[i];
        for (int b = g.box; b <= (g.box | 1); b++) {
            if (!vis[b]) continue;
            IRect fr = doc_->map().faceRectPx(b, (Face)g.face);
            if (fr.empty()) continue;
            float x0 = origin.x + fr.x * zoom_, x1 = origin.x + fr.right() * zoom_, y0 = origin.y + fr.y * zoom_, y1 = origin.y + fr.bottom() * zoom_;
            if (mouse.x < x0 - bd || mouse.x > x1 + bd || mouse.y < y0 - bd || mouse.y > y1 + bd) continue;
            float d = g.vertical ? std::fabs(mouse.x - (x0 + g.pos * (x1 - x0))) : std::fabs(mouse.y - (y0 + g.pos * (y1 - y0)));
            if (d < bd) {
                bd = d;
                best = i;
            }
        }
    }
    return best;
}

void App::drawGuides2D(ImDrawList* dl, const ImVec2& origin, bool hovered) {
    if (!cfg_.userGuides || !doc_) return;
    bool vis[kBoxCount];
    doc_->visibleBoxes(vis);
    const SkinMap& m = doc_->map();
    const int hot = (tool_ == Tool::Guide && hovered) ? (guideDrag_ >= 0 ? guideDrag_ : hitGuide2D(origin, ImGui::GetIO().MousePos)) : -1;
    for (int i = 0; i < (int)doc_->guides.size(); i++) {
        const Guide& g = doc_->guides[i];
        for (int b = g.box; b <= (g.box | 1); b++) {
            if (!vis[b]) continue;
            IRect fr = m.faceRectPx(b, (Face)g.face);
            if (fr.empty()) continue;
            ImVec2 a, c;
            if (g.vertical) {
                float x = origin.x + (fr.x + g.pos * fr.w) * zoom_;
                a = ImVec2(x, origin.y + fr.y * zoom_);
                c = ImVec2(x, origin.y + fr.bottom() * zoom_);
            } else {
                float y = origin.y + (fr.y + g.pos * fr.h) * zoom_;
                a = ImVec2(origin.x + fr.x * zoom_, y);
                c = ImVec2(origin.x + fr.right() * zoom_, y);
            }
            const bool h = i == hot;
            dl->AddLine(a, c, IM_COL32(0, 0, 0, 150), h ? 4.0f : 3.0f);
            dl->AddLine(a, c, h ? IM_COL32(255, 235, 170, 255) : IM_COL32(255, 170, 40, 235), h ? 2.2f : 1.5f);
        }
    }
    // preview of the guide that a click would add (and its mirror)
    if (tool_ == Tool::Guide && hovered && hot < 0 && guideDrag_ < 0 && !float_.active) {
        ImVec2 tx = toTexel(ImGui::GetIO().MousePos);
        int bx = m.boxAt((int)std::floor(tx.x), (int)std::floor(tx.y)), fc = m.faceAt((int)std::floor(tx.x), (int)std::floor(tx.y));
        if (bx >= 0 && fc >= 0) {
            IRect fr = m.faceRectPx(bx, (Face)fc);
            float lu = tx.x - fr.x, lv = tx.y - fr.y;
            float u = snapGuide(std::min(std::max(lu, 0.0f), (float)fr.w)), v = snapGuide(std::min(std::max(lv, 0.0f), (float)fr.h));
            const ImU32 pc = IM_COL32(255, 200, 90, 190);
            auto vline = [&](float uu) {
                float x = origin.x + (fr.x + uu) * zoom_;
                dl->AddLine(ImVec2(x, origin.y + fr.y * zoom_), ImVec2(x, origin.y + fr.bottom() * zoom_), pc, 1.5f);
            };
            if (guideDir_ == 0 || guideDir_ == 2) {
                vline(u);
                if (guideSym_ && std::fabs(u - fr.w * 0.5f) > 1e-3f) vline(fr.w - u);
            }
            if (guideDir_ == 1 || guideDir_ == 2) {
                float y = origin.y + (fr.y + v) * zoom_;
                dl->AddLine(ImVec2(origin.x + fr.x * zoom_, y), ImVec2(origin.x + fr.right() * zoom_, y), pc, 1.5f);
            }
            ImGui::SetTooltip("%s", guideReadout(bx, fc, lu, lv).c_str());
        }
    }
}

void App::guideInput2D(const ImVec2& origin, bool hovered, const ImVec2& tx) {
    const ImGuiIO& io = ImGui::GetIO();
    const SkinMap& m = doc_->map();
    if (guideDrag_ >= 0) {
        if (guideDrag_ >= (int)doc_->guides.size()) {
            guideDrag_ = guideDragPartner_ = -1;
            return;
        }
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            Guide& g = doc_->guides[guideDrag_];
            IRect fr = m.faceRectPx(g.box, (Face)g.face);
            if (!fr.empty()) {
                float size = g.vertical ? fr.w : fr.h;
                float u = g.vertical ? tx.x - fr.x : tx.y - fr.y;
                float f = snapGuide(std::min(std::max(u, 0.0f), size)) / size;
                if (std::fabs(f - g.pos) > 1e-5f) {
                    g.pos = f;
                    if (guideDragPartner_ >= 0 && guideDragPartner_ < (int)doc_->guides.size()) doc_->guides[guideDragPartner_].pos = 1.0f - f;
                    dirty3d_ = true;
                }
            }
            ImGui::SetMouseCursor(g.vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
        } else {
            guideDrag_ = guideDragPartner_ = -1;
        }
        return;
    }
    if (!hovered) return;
    const int hot = hitGuide2D(origin, io.MousePos);
    if (hot >= 0) ImGui::SetMouseCursor(doc_->guides[hot].vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && hot >= 0) {
        Guide gone = doc_->guides[hot];
        doc_->guides.erase(doc_->guides.begin() + hot);
        if (guideSym_ && gone.vertical)
            for (int i = 0; i < (int)doc_->guides.size(); i++) {
                const Guide& g = doc_->guides[i];
                if (g.box == gone.box && g.face == gone.face && g.vertical && std::fabs(g.pos - (1.0f - gone.pos)) < 1e-3f) {
                    doc_->guides.erase(doc_->guides.begin() + i);
                    break;
                }
            }
        dirty3d_ = true;
        return;
    }
    if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return;
    if (hot >= 0) {
        guideDrag_ = hot;
        guideDragPartner_ = -1;
        const Guide& g = doc_->guides[hot];
        if (guideSym_ && g.vertical)
            for (int i = 0; i < (int)doc_->guides.size(); i++) {
                const Guide& o = doc_->guides[i];
                if (i != hot && o.box == g.box && o.face == g.face && o.vertical && std::fabs(o.pos - (1.0f - g.pos)) < 1e-3f) guideDragPartner_ = i;
            }
        return;
    }
    int x = (int)std::floor(tx.x), y = (int)std::floor(tx.y);
    int bx = m.boxAt(x, y), fc = m.faceAt(x, y);
    if (bx < 0 || fc < 0) return;
    IRect fr = m.faceRectPx(bx, (Face)fc);
    addGuidesAt(bx, fc, tx.x - fr.x, tx.y - fr.y);
}

// ====================================================================================================
// Selection in the 3D view
// ====================================================================================================

void App::buildSelectionMask() {
    const bool wanted = tool_ == Tool::Select || tool_ == Tool::Gradient || tool_ == Tool::Move;
    std::vector<IRect> now = sel_;
    if (sel3dActive_ && !sel3dPreview_.empty()) now.push_back(sel3dPreview_);
    if (!wanted) now.clear();
    if (now != lastSel3d_ || wanted != selMaskOn_) {
        lastSel3d_ = now;
        selMaskOn_ = wanted;
        dirty3d_ = true;
        const int res = doc_->res();
        selMask_.assign((size_t)res * res, 0);
        for (const IRect& r0 : now) {
            IRect r = r0.intersect(IRect(0, 0, res, res));
            for (int y = r.y; y < r.bottom(); y++)
                for (int x = r.x; x < r.right(); x++) selMask_[(size_t)y * res + x] = 1;
        }
    }
}

}  // namespace sk
