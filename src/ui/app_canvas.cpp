// 2D texture canvas: zoom / pan, painting tools, selection, move, context menu.
#include <algorithm>
#include <cmath>

#include "app.h"

namespace sk {

namespace {
void dashedRect(ImDrawList* dl, ImVec2 a, ImVec2 b, double t, float th = 1.0f) {
    dl->AddRect(a, b, IM_COL32(0, 0, 0, 220), 0, 0, th + 1.5f);
    const float dash = 6.0f;
    float phase = (float)std::fmod(t * 20.0, dash * 2);
    auto edge = [&](ImVec2 p0, ImVec2 p1) {
        ImVec2 d(p1.x - p0.x, p1.y - p0.y);
        float len = std::sqrt(d.x * d.x + d.y * d.y);
        if (len < 1e-3f) return;
        ImVec2 u(d.x / len, d.y / len);
        for (float s = -phase; s < len; s += dash * 2) {
            float s0 = std::max(0.0f, s), s1 = std::min(len, s + dash);
            if (s1 <= s0) continue;
            dl->AddLine(ImVec2(p0.x + u.x * s0, p0.y + u.y * s0), ImVec2(p0.x + u.x * s1, p0.y + u.y * s1), IM_COL32(255, 255, 255, 255), th);
        }
    };
    edge(a, ImVec2(b.x, a.y));
    edge(ImVec2(b.x, a.y), b);
    edge(b, ImVec2(a.x, b.y));
    edge(ImVec2(a.x, b.y), a);
}
}  // namespace

ImVec2 App::toTexel(const ImVec2& s) const {
    const float res = (float)doc_->res();
    ImVec2 origin(canvasPos_.x + canvasSize_.x * 0.5f - res * zoom_ * 0.5f + pan_.x,
                  canvasPos_.y + canvasSize_.y * 0.5f - res * zoom_ * 0.5f + pan_.y);
    return ImVec2((s.x - origin.x) / zoom_, (s.y - origin.y) / zoom_);
}

void App::fitView(const ImVec2& size) {
    zoom_ = std::max(0.5f, std::min(size.x, size.y) / (float)doc_->res() * 0.94f);
    pan_ = ImVec2(0, 0);
    viewInit_ = true;
}

// ---- stroke helpers -------------------------------------------------------------------------------

void App::beginStroke(float x, float y, Tool t, bool from3D) {
    const PartInfo* part = doc_->findPart(doc_->activePart);
    if (!part || !part->visible) {
        notify(tr("The active part is hidden. Show it (eye icon) to paint on it."), 3.0f);
        return;
    }
    bool ed[kBoxCount];
    editable(ed);
    int b = doc_->map().boxAt((int)std::floor(x), (int)std::floor(y));
    if (b < 0 || !ed[b]) {
        if (b >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) notify(tr("That layer is hidden or not selected. Pick it in \"Skin Layers\" to edit it."), 3.0f);
        return;
    }
    if (!ensureFork(nullptr)) return;
    strokePending_ = false;
    ImGuiIO& io = ImGui::GetIO();
    bool eraseMod = io.KeyCtrl && (t == Tool::Pencil || t == Tool::Brush || t == Tool::Line);
    StrokeParams sp = makeStrokeParams(t, eraseMod);
    strokeCap_ = std::make_unique<EditCapture>(*doc_, std::vector<int>{doc_->activePart}, false);
    stroke_ = std::make_unique<Stroke>(*doc_, doc_->activePart, sp, ed);
    stroke_->begin(x, y);
    strokeTool_ = t;
    strokeFrom3D_ = from3D;
    strokeColor_ = sp.erase ? Color() : sp.color;
    stroke3DBox_ = b;
    stroke3DFace_ = doc_->map().faceAt((int)std::floor(x), (int)std::floor(y));
}

void App::updateStroke(float x, float y, bool jump) {
    if (!stroke_) return;
    stroke_->move(x, y, ImGui::GetIO().KeyShift, jump);
}

void App::endStroke() {
    if (!stroke_) return;
    stroke_->end();
    stroke_.reset();
    syncDocument();
    const char* label = tr("Brush");
    switch (strokeTool_) {
        case Tool::Pencil: label = tr("Pencil"); break;
        case Tool::Brush: label = tr("Brush"); break;
        case Tool::Eraser: label = tr("Eraser"); break;
        case Tool::Line: label = tr("Line"); break;
        default: break;
    }
    if (strokeCap_) commitEdit(strokeCap_->finish(*doc_, label));
    strokeCap_.reset();
    if (strokeColor_.a) rememberColor(strokeColor_);
}

// ---- main canvas -------------------------------------------------------------------------------------

void App::drawCanvas(const ImVec2& pos, const ImVec2& size) {
    canvasPos_ = pos;
    canvasSize_ = size;
    if (!viewInit_ || std::fabs(lastCanvasSize_.x - size.x) > 1 || std::fabs(lastCanvasSize_.y - size.y) > 1) {
        fitView(size);
        lastCanvasSize_ = size;
    }
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                          ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar |
                          ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.055f, 0.06f, 0.075f, 1.0f));
    ImGui::Begin("##canvas", nullptr, fl);
    setAnchor("canvas", pos, ImVec2(pos.x + size.x, pos.y + size.y));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), true);

    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton("##cv", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    canvasHovered_ = hovered;

    const float res = (float)doc_->res();
    const ImVec2 origin(pos.x + size.x * 0.5f - res * zoom_ * 0.5f + pan_.x, pos.y + size.y * 0.5f - res * zoom_ * 0.5f + pan_.y);
    const ImVec2 end(origin.x + res * zoom_, origin.y + res * zoom_);

    // checkerboard + skin
    if (!texChecker_.valid()) {
        texChecker_.create(2, 2, true, true);
        Image c(2, 2);
        c.at(0, 0) = c.at(1, 1) = Color(52, 56, 66, 255);
        c.at(1, 0) = c.at(0, 1) = Color(64, 69, 81, 255);
        texChecker_.upload(c);
    }
    const float tile = S(9);
    dl->AddImage(texChecker_.tid(), origin, end, ImVec2(0, 0), ImVec2((end.x - origin.x) / (2 * tile), (end.y - origin.y) / (2 * tile)));
    dl->AddImage(texDisplay_.tid(), origin, end);
    dl->AddImage(texMask_.tid(), origin, end);

    // pixel grid
    if (cfg_.showGrid && zoom_ >= 7.0f) {
        ImVec2 a = toTexel(pos), b = toTexel(ImVec2(pos.x + size.x, pos.y + size.y));
        int x0 = std::max(0, (int)std::floor(a.x)), x1 = std::min((int)res, (int)std::ceil(b.x));
        int y0 = std::max(0, (int)std::floor(a.y)), y1 = std::min((int)res, (int)std::ceil(b.y));
        ImU32 gc = IM_COL32(255, 255, 255, zoom_ >= 14 ? 30 : 18);
        for (int x = x0; x <= x1; x++) dl->AddLine(ImVec2(origin.x + x * zoom_, origin.y + y0 * zoom_), ImVec2(origin.x + x * zoom_, origin.y + y1 * zoom_), gc);
        for (int y = y0; y <= y1; y++) dl->AddLine(ImVec2(origin.x + x0 * zoom_, origin.y + y * zoom_), ImVec2(origin.x + x1 * zoom_, origin.y + y * zoom_), gc);
    }

    // face guides
    if (cfg_.showGuides) {
        bool vis[kBoxCount];
        doc_->visibleBoxes(vis);
        const SkinMap& m = doc_->map();
        for (int b = 0; b < kBoxCount; b++) {
            if (!vis[b]) continue;
            bool ed = doc_->layout().box(b).layer == doc_->view.activeLayer;
            for (int f = 0; f < kFaceCount; f++) {
                IRect r = m.faceRectPx(b, (Face)f);
                ImVec2 a(origin.x + r.x * zoom_, origin.y + r.y * zoom_), c(origin.x + r.right() * zoom_, origin.y + r.bottom() * zoom_);
                dl->AddRect(a, c, ed ? IM_COL32(120, 220, 170, 70) : IM_COL32(255, 255, 255, 28), 0, 0, 1.0f);
                if ((c.x - a.x) > S(54) && (c.y - a.y) > S(18)) {
                    const char* fn = tr(faceName((Face)f));
                    ImVec2 ts = ImGui::CalcTextSize(fn);
                    dl->AddText(ImVec2((a.x + c.x - ts.x) * 0.5f, (a.y + c.y - ts.y) * 0.5f), ed ? IM_COL32(200, 255, 225, 70) : IM_COL32(255, 255, 255, 40), fn);
                }
            }
        }
    }
    // center lines / center points of every visible face
    if (cfg_.centers2D || cfg_.points2D) {
        bool vis[kBoxCount];
        doc_->visibleBoxes(vis);
        const SkinMap& m = doc_->map();
        for (int b = 0; b < kBoxCount; b++) {
            if (!vis[b]) continue;
            for (int f = 0; f < kFaceCount; f++) {
                IRect r = m.faceRectPx(b, (Face)f);
                if (r.w <= 0 || r.h <= 0) continue;
                const float cx = origin.x + (r.x + r.w * 0.5f) * zoom_, cy = origin.y + (r.y + r.h * 0.5f) * zoom_;
                const ImVec2 a(origin.x + r.x * zoom_, origin.y + r.y * zoom_), c(origin.x + r.right() * zoom_, origin.y + r.bottom() * zoom_);
                if (cfg_.centers2D) {
                    dl->AddLine(ImVec2(cx, a.y), ImVec2(cx, c.y), IM_COL32(70, 200, 255, 150));
                    dl->AddLine(ImVec2(a.x, cy), ImVec2(c.x, cy), IM_COL32(255, 100, 200, 150));
                }
                if (cfg_.points2D) {
                    dl->AddCircleFilled(ImVec2(cx, cy), std::max(2.0f, S(2.5f)), IM_COL32(255, 220, 60, 230));
                    dl->AddCircle(ImVec2(cx, cy), std::max(2.0f, S(2.5f)), IM_COL32(0, 0, 0, 160));
                }
            }
        }
    }
    drawGuides2D(dl, origin, hovered);
    dl->AddRect(origin, end, IM_COL32(255, 255, 255, 60));

    // selection
    const double now = ImGui::GetTime();
    for (auto& r : sel_)
        dashedRect(dl, ImVec2(origin.x + r.x * zoom_, origin.y + r.y * zoom_), ImVec2(origin.x + r.right() * zoom_, origin.y + r.bottom() * zoom_), now);

    drawGradientAxis2D(dl, origin);
    canvasInput(origin, hovered);

    // brush outline / hover texel
    ImVec2 mp = ImGui::GetIO().MousePos;
    ImVec2 tx = toTexel(mp);
    hoverTexel_ = ImVec2(std::floor(tx.x), std::floor(tx.y));
    const bool inside = hovered && tx.x >= 0 && tx.y >= 0 && tx.x < res && tx.y < res;
    if (inside && !float_.active && !panning_) {
        auto drawCursor = [&](float cx, float cy, ImU32 col) {
            if (tool_ == Tool::Brush || tool_ == Tool::Eraser || tool_ == Tool::Line || tool_ == Tool::Pencil) {
                float sz = tool_ == Tool::Pencil ? (float)ts_.pencilSize : tool_ == Tool::Brush ? ts_.brushSize : tool_ == Tool::Eraser ? ts_.eraserSize : ts_.lineSize;
                if (tool_ == Tool::Pencil || sz <= 1.0f) {
                    int n = std::max(1, (int)std::lround(sz));
                    float x0 = std::floor(cx) - n / 2, y0 = std::floor(cy) - n / 2;
                    dl->AddRect(ImVec2(origin.x + x0 * zoom_, origin.y + y0 * zoom_), ImVec2(origin.x + (x0 + n) * zoom_, origin.y + (y0 + n) * zoom_), col, 0, 0, 1.5f);
                } else {
                    float px = cx, py = cy;
                    if (ts_.snap) {
                        if ((int)std::lround(sz) % 2 == 1) { px = std::floor(cx) + 0.5f; py = std::floor(cy) + 0.5f; }
                        else { px = std::round(cx); py = std::round(cy); }
                    }
                    dl->AddCircle(ImVec2(origin.x + px * zoom_, origin.y + py * zoom_), sz * 0.5f * zoom_, col, 48, 1.5f);
                }
            } else {
                float x0 = std::floor(cx), y0 = std::floor(cy);
                dl->AddRect(ImVec2(origin.x + x0 * zoom_, origin.y + y0 * zoom_), ImVec2(origin.x + (x0 + 1) * zoom_, origin.y + (y0 + 1) * zoom_), col, 0, 0, 1.5f);
            }
        };
        drawCursor(tx.x, tx.y, IM_COL32(255, 255, 255, 230));
        if (dualMode_) {
            int mi = doc_->map().mirrorOf((size_t)(int)hoverTexel_.y * doc_->res() + (int)hoverTexel_.x);
            if (mi >= 0) drawCursor((float)(mi % doc_->res()) + 0.5f, (float)(mi / doc_->res()) + 0.5f, IM_COL32(120, 220, 255, 200));
        }
    }
    // lasso path
    if (lassoActive_ && lasso_.size() > 1) {
        std::vector<ImVec2> pts;
        for (auto& p : lasso_) pts.push_back(ImVec2(origin.x + p.first * zoom_, origin.y + p.second * zoom_));
        dl->AddPolyline(pts.data(), (int)pts.size(), IM_COL32(0, 0, 0, 220), ImDrawFlags_None, 3.0f);
        dl->AddPolyline(pts.data(), (int)pts.size(), IM_COL32(255, 235, 90, 255), ImDrawFlags_None, 1.5f);
    }
    drawFloatingOverlay(dl, origin);

    {
        const bool uiHot = drawSwapButton(pos, size);
        if (uiHot) canvasHovered_ = false;
    }
    dl->PopClipRect();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    drawContextMenu();
    drawFloatingBar();
}

void App::canvasInput(const ImVec2& origin, bool hovered) {
    ImGuiIO& io = ImGui::GetIO();
    const float res = (float)doc_->res();
    // zoom with the wheel, centered on the cursor
    if (hovered && io.MouseWheel != 0.0f && !io.KeyCtrl) {
        ImVec2 before = toTexel(io.MousePos);
        zoom_ = std::min(120.0f, std::max(0.4f, zoom_ * std::pow(1.15f, io.MouseWheel)));
        ImVec2 o2(io.MousePos.x - before.x * zoom_, io.MousePos.y - before.y * zoom_);
        pan_.x = o2.x - (canvasPos_.x + canvasSize_.x * 0.5f - res * zoom_ * 0.5f);
        pan_.y = o2.y - (canvasPos_.y + canvasSize_.y * 0.5f - res * zoom_ * 0.5f);
    }
    // pan: middle mouse, or Space + left mouse
    const bool space = ImGui::IsKeyDown(ImGuiKey_Space) && !io.WantTextInput;
    if (hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) || (space && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))) panning_ = true;
    if (panning_) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || (space && ImGui::IsMouseDown(ImGuiMouseButton_Left))) {
            pan_.x += io.MouseDelta.x;
            pan_.y += io.MouseDelta.y;
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else {
            panning_ = false;
        }
        return;
    }
    if (float_.active) return;  // handled by drawFloatingOverlay

    ImVec2 tx = toTexel(io.MousePos);
    const bool leftClick = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool leftDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);

    // right click without dragging opens the context menu
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !(tool_ == Tool::Guide && hitGuide2D(origin, io.MousePos) >= 0)) {
        rmbTracking_ = true;
        rmbDown_ = io.MousePos;
    }
    if (rmbTracking_ && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
        rmbTracking_ = false;
        float dx = io.MousePos.x - rmbDown_.x, dy = io.MousePos.y - rmbDown_.y;
        if (hovered && dx * dx + dy * dy < 25.0f) {
            ctxTexel_ = ImVec2(std::floor(tx.x), std::floor(tx.y));
            openContext_ = true;
        }
    }

    // temporary color picker: Alt + click, any tool
    Tool t = tool_;
    if (io.KeyAlt) t = Tool::Picker;
    if (stroke_ && !strokeFrom3D_) t = strokeTool_;

    switch (t) {
        case Tool::Pencil:
        case Tool::Brush:
        case Tool::Eraser:
        case Tool::Line: {
            if (leftClick && !stroke_) strokePending_ = true;
            if (!leftDown) strokePending_ = false;
            if (strokePending_ && !stroke_ && hovered) {
                // a click that starts outside the model keeps trying while the button is held,
                // so dragging into the skin starts painting as soon as the pointer gets there
                beginStroke(tx.x, tx.y, t, false);
                if (!stroke_ && fork_.open) strokePending_ = false;
            } else if (stroke_ && !strokeFrom3D_) {
                if (leftDown) updateStroke(tx.x, tx.y, false);
                else endStroke();
            }
            break;
        }
        case Tool::Bucket: {
            if (leftClick && !lassoActive_) {
                if (io.KeyShift) {
                    lassoActive_ = true;
                    lasso_.clear();
                    lasso_.emplace_back(tx.x, tx.y);
                } else {
                    bucketAt((int)std::floor(tx.x), (int)std::floor(tx.y));
                }
            } else if (lassoActive_) {
                if (leftDown) {
                    if (lasso_.empty() || std::fabs(lasso_.back().first - tx.x) + std::fabs(lasso_.back().second - tx.y) > 0.2f)
                        lasso_.emplace_back(tx.x, tx.y);
                } else {
                    lassoActive_ = false;
                    if (lasso_.size() >= 3 && ensureFork(nullptr)) {
                        bool ed[kBoxCount];
                        editable(ed);
                        EditCapture cap(*doc_, {doc_->activePart}, false);
                        fillPolygon(*doc_, doc_->activePart, lasso_, primary_, dualMode_, ed);
                        syncDocument();
                        commitEdit(cap.finish(*doc_, tr("Freehand fill")));
                        rememberColor(primary_);
                    }
                    lasso_.clear();
                }
            }
            break;
        }
        case Tool::Picker: {
            if (hovered && leftDown && (ImGui::IsMouseClicked(0) || ImGui::IsMouseDragging(0, 0.0f))) {
                int x = (int)std::floor(tx.x), y = (int)std::floor(tx.y);
                Color c = pickAt(x, y);
                if (c.a) setPrimary(c, ImGui::IsMouseClicked(0));
            }
            break;
        }
        case Tool::Select: {
            if (leftClick) {
                selDragging_ = true;
                selAdd_ = io.KeyShift;
                selStart_ = ImVec2(std::min(std::max(tx.x, 0.0f), res), std::min(std::max(tx.y, 0.0f), res));
            }
            break;
        }
        case Tool::Gradient: {
            if (leftClick && !sel_.empty() && grad_.span != GradSpan::Model) {
                gradAxisDrag_ = true;
                gradAxisBox_ = gradAxisFace_ = -1;
                setGradientAxis(tx.x, tx.y, tx.x, tx.y, false);
                grad_.useAxis = false;  // becomes active once the pointer really moves
            }
            break;
        }
        case Tool::Guide:
            guideInput2D(origin, hovered, tx);
            break;
        case Tool::Move: {
            if (leftClick && !moveActive_) {
                Image* img = doc_->activeImage();
                if (img && ensureFork(nullptr)) {
                    moveActive_ = true;
                    moveBase_ = *img;
                    moveSel_ = sel_;
                    moveStart_ = io.MousePos;
                    moveDx_ = moveDy_ = 0;
                    moveCap_ = std::make_unique<EditCapture>(*doc_, std::vector<int>{doc_->activePart}, false);
                }
            }
            break;
        }
    }

    // gradient line drag
    if (gradAxisDrag_ && gradAxisBox_ < 0) {
        if (leftDown) {
            if (std::fabs(tx.x - grad_.ax0) + std::fabs(tx.y - grad_.ay0) > 0.4f || grad_.useAxis) setGradientAxis(grad_.ax0, grad_.ay0, tx.x, tx.y, false);
        } else {
            gradAxisDrag_ = false;
            setGradientAxis(grad_.ax0, grad_.ay0, grad_.ax1, grad_.ay1, true);
            if (std::fabs(grad_.ax1 - grad_.ax0) + std::fabs(grad_.ay1 - grad_.ay0) < 0.5f) grad_.useAxis = false;
        }
    }

    // selection drag (can leave the canvas while the button is held)
    if (selDragging_) {
        ImVec2 cur(std::min(std::max(tx.x, 0.0f), res), std::min(std::max(tx.y, 0.0f), res));
        int x0 = (int)std::floor(std::min(selStart_.x, cur.x)), y0 = (int)std::floor(std::min(selStart_.y, cur.y));
        int x1 = (int)std::ceil(std::max(selStart_.x, cur.x)), y1 = (int)std::ceil(std::max(selStart_.y, cur.y));
        if (leftDown) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dashedRect(dl, ImVec2(origin.x + x0 * zoom_, origin.y + y0 * zoom_), ImVec2(origin.x + x1 * zoom_, origin.y + y1 * zoom_), ImGui::GetTime());
        } else {
            selDragging_ = false;
            float dxx = std::fabs(cur.x - selStart_.x), dyy = std::fabs(cur.y - selStart_.y);
            if (dxx < 0.5f && dyy < 0.5f) {
                if (!selAdd_) sel_.clear();
            } else {
                IRect r(x0, y0, x1 - x0, y1 - y0);
                if (!selAdd_) sel_.clear();
                sel_.push_back(r);
            }
        }
    }

    // move drag
    if (moveActive_) {
        if (leftDown) {
            int dx = (int)std::lround((io.MousePos.x - moveStart_.x) / zoom_), dy = (int)std::lround((io.MousePos.y - moveStart_.y) / zoom_);
            if (dx != moveDx_ || dy != moveDy_) {
                moveDx_ = dx;
                moveDy_ = dy;
                if (Image* img = doc_->activeImage()) {
                    IRect ch = applyMove(moveBase_, *img, moveSel_, dx, dy);
                    doc_->markDirty(ch.unite(moveLastDirty_));
                    moveLastDirty_ = ch;
                }
            }
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else {
            moveActive_ = false;
            moveLastDirty_ = IRect();
            if (moveDx_ || moveDy_) {
                for (auto& r : sel_) {
                    r.x += moveDx_;
                    r.y += moveDy_;
                }
                syncDocument();
                if (moveCap_) commitEdit(moveCap_->finish(*doc_, tr("Move")));
            }
            moveCap_.reset();
            moveBase_ = Image();
        }
    }
}

}  // namespace sk
