#include "tools.h"

#include <algorithm>
#include <cmath>
#include <deque>

namespace sk {

static const float kPi = 3.14159265358979f;

void snapAngle45(float ax, float ay, float& x, float& y) {
    float dx = x - ax, dy = y - ay;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-4f) return;
    float ang = std::atan2(dy, dx);
    float snapped = std::round(ang / (kPi / 4)) * (kPi / 4);
    x = ax + std::cos(snapped) * len;
    y = ay + std::sin(snapped) * len;
}

// ---- Stroke -------------------------------------------------------------------------------

Stroke::Stroke(Document& doc, int partId, const StrokeParams& p, const bool allowedBoxes[kBoxCount])
    : doc_(doc), p_(p) {
    img_ = doc.partImage(partId);
    for (int i = 0; i < kBoxCount; i++) allowed_[i] = allowedBoxes ? allowedBoxes[i] : true;
    if (img_) {
        w_ = img_->w;
        base_ = *img_;
        cov_.v.assign((size_t)img_->w * img_->h, 0.0f);
        live_.v.assign((size_t)img_->w * img_->h, 0.0f);
    }
}

bool Stroke::allowed(size_t idx) const {
    int b = doc_.map().boxes()[idx];
    return b >= 0 && allowed_[b];
}

void Stroke::setCov(Buf& b, int x, int y, float c) {
    if (x < 0 || y < 0 || x >= w_ || y >= img_->h) return;
    size_t idx = (size_t)y * w_ + x;
    if (!allowed(idx)) return;
    if (c > b.v[idx]) {
        b.v[idx] = c;
        b.touched = b.touched.unite(IRect(x, y, 1, 1));
    }
    if (p_.dual) {
        int m = doc_.map().mirrorOf(idx);
        if (m >= 0 && allowed((size_t)m) && c > b.v[m]) {
            b.v[m] = c;
            b.touched = b.touched.unite(IRect(m % w_, m / w_, 1, 1));
        }
    }
}

void Stroke::stampPoint(Buf& b, float x, float y) {
    const bool pencil = p_.tool == Tool::Pencil && !p_.erase;
    if (pencil || (p_.size <= 1.0f && !p_.aa)) {
        int n = std::max(1, (int)std::lround(p_.size));
        int x0 = (int)std::floor(x) - n / 2, y0 = (int)std::floor(y) - n / 2;
        for (int j = 0; j < n; j++)
            for (int i = 0; i < n; i++) setCov(b, x0 + i, y0 + j, 1.0f);
        return;
    }
    float r = std::max(0.5f, p_.size * 0.5f);
    float cx = x, cy = y;
    if (p_.snap) {
        if ((int)std::lround(p_.size) % 2 == 1) {
            cx = std::floor(x) + 0.5f;
            cy = std::floor(y) + 0.5f;
        } else {
            cx = std::round(x);
            cy = std::round(y);
        }
    }
    const float ri = r * std::min(1.0f, std::max(0.0f, p_.hardness));
    int x0 = (int)std::floor(cx - r - 1), x1 = (int)std::ceil(cx + r + 1);
    int y0 = (int)std::floor(cy - r - 1), y1 = (int)std::ceil(cy + r + 1);
    for (int py = y0; py <= y1; py++)
        for (int px = x0; px <= x1; px++) {
            float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
            float d = std::sqrt(dx * dx + dy * dy);
            float edge = p_.aa ? std::min(1.0f, std::max(0.0f, r - d + 0.5f)) : (d <= r ? 1.0f : 0.0f);
            if (edge <= 0) continue;
            float fall = 1.0f;
            if (d > ri && r > ri) fall = std::max(0.0f, 1.0f - (d - ri) / (r - ri));
            float c = edge * fall;
            if (c > 0.002f) setCov(b, px, py, c);
        }
}

void Stroke::segment(Buf& b, float x0, float y0, float x1, float y1) {
    const bool pencilLike = (p_.tool == Tool::Pencil && !p_.erase) || (p_.size <= 1.0f && !p_.aa);
    if (pencilLike) {
        int ax = (int)std::floor(x0), ay = (int)std::floor(y0);
        int bx = (int)std::floor(x1), by = (int)std::floor(y1);
        int dx = std::abs(bx - ax), dy = -std::abs(by - ay);
        int sx = ax < bx ? 1 : -1, sy = ay < by ? 1 : -1;
        int err = dx + dy;
        for (;;) {
            stampPoint(b, ax + 0.5f, ay + 0.5f);
            if (ax == bx && ay == by) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; ax += sx; }
            if (e2 <= dx) { err += dx; ay += sy; }
        }
        return;
    }
    float dx = x1 - x0, dy = y1 - y0;
    float dist = std::sqrt(dx * dx + dy * dy);
    float spacing = std::max(0.25f, std::min(1.0f, p_.size * 0.15f));
    int steps = std::max(1, (int)std::ceil(dist / spacing));
    float lastSx = 1e9f, lastSy = 1e9f;
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / steps;
        float x = x0 + dx * t, y = y0 + dy * t;
        // skip identical snapped stamps
        float kx = p_.snap ? std::floor(x) : x, ky = p_.snap ? std::floor(y) : y;
        if (p_.snap && kx == lastSx && ky == lastSy) continue;
        lastSx = kx;
        lastSy = ky;
        stampPoint(b, x, y);
    }
}

void Stroke::renderRect(const IRect& rr) {
    IRect r = rr.intersect(IRect(0, 0, w_, img_->h));
    if (r.empty()) return;
    const float op = p_.opacity;
    for (int y = r.y; y < r.bottom(); y++)
        for (int x = r.x; x < r.right(); x++) {
            size_t i = (size_t)y * w_ + x;
            float c = std::max(cov_.v[i], live_.v[i]);
            const Color& b0 = base_.px[i];
            if (c <= 0.0f) {
                img_->px[i] = b0;
                continue;
            }
            if (p_.erase) {
                Color o = b0;
                float na = b0.a * (1.0f - std::min(1.0f, c * op));
                o.a = (uint8_t)std::lround(std::max(0.0f, na));
                if (o.a == 0) o = Color();
                img_->px[i] = o;
            } else {
                img_->px[i] = blendOver(b0, p_.color, std::min(1.0f, c * op));
            }
        }
    dirty_ = dirty_.unite(r);
    doc_.markDirty(r);
}

void Stroke::begin(float x, float y) {
    if (!img_) return;
    lastX_ = anchorX_ = endX_ = x;
    lastY_ = anchorY_ = endY_ = y;
    moved_ = false;
    inPrecision_ = false;
    if (p_.tool == Tool::Line) return;  // shown as soon as the pointer moves
    cov_.touched = IRect();
    stampPoint(cov_, x, y);
    renderRect(cov_.touched);
}

void Stroke::snapLine(float ax, float ay, float& x, float& y, bool tolerant) const {
    if (!tolerant) {
        snapAngle45(ax, ay, x, y);
        return;
    }
    float dx = x - ax, dy = y - ay;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-4f) return;
    float ang = std::atan2(dy, dx);
    float snapped = std::round(ang / (kPi / 4)) * (kPi / 4);
    float diff = std::fabs(ang - snapped);
    if (diff < 15.0f * kPi / 180.0f) {
        // keep the projected length so a "slightly crooked" line becomes a perfect one
        float proj = len * std::cos(diff);
        x = ax + std::cos(snapped) * proj;
        y = ay + std::sin(snapped) * proj;
    }
}

void Stroke::rasterLive(float x0, float y0, float x1, float y1) {
    // clear previous live area
    IRect old = live_.touched;
    for (int y = old.y; y < old.bottom(); y++)
        for (int x = old.x; x < old.right(); x++) live_.v[(size_t)y * w_ + x] = 0.0f;
    live_.touched = IRect();
    segment(live_, x0, y0, x1, y1);
    renderRect(old.unite(live_.touched));
}

void Stroke::commitLive() {
    IRect t = live_.touched;
    for (int y = t.y; y < t.bottom(); y++)
        for (int x = t.x; x < t.right(); x++) {
            size_t i = (size_t)y * w_ + x;
            if (live_.v[i] > cov_.v[i]) cov_.v[i] = live_.v[i];
            live_.v[i] = 0.0f;
        }
    cov_.touched = cov_.touched.unite(t);
    live_.touched = IRect();
}

void Stroke::move(float x, float y, bool precision, bool jump) {
    if (!img_) return;
    moved_ = true;
    if (p_.tool == Tool::Line) {
        float ex = x, ey = y;
        if (precision) snapLine(anchorX_, anchorY_, ex, ey, false);
        endX_ = ex;
        endY_ = ey;
        rasterLive(anchorX_, anchorY_, ex, ey);
        return;
    }
    if (precision) {
        if (!inPrecision_) {
            inPrecision_ = true;
            anchorX_ = lastX_;
            anchorY_ = lastY_;
        }
        float ex = x, ey = y;
        snapLine(anchorX_, anchorY_, ex, ey, true);
        endX_ = ex;
        endY_ = ey;
        rasterLive(anchorX_, anchorY_, ex, ey);
        return;
    }
    if (inPrecision_) {
        // Shift released: keep the corrected line and carry on freehand from its end.
        commitLive();
        inPrecision_ = false;
        lastX_ = endX_;
        lastY_ = endY_;
    }
    if (jump) {
        lastX_ = x;
        lastY_ = y;
    }
    IRect before = cov_.touched;
    cov_.touched = IRect();
    if (jump)
        stampPoint(cov_, x, y);
    else
        segment(cov_, lastX_, lastY_, x, y);
    IRect t = cov_.touched;
    cov_.touched = before.unite(t);
    lastX_ = x;
    lastY_ = y;
    renderRect(t);
}

void Stroke::end() {
    if (!img_) return;
    if (p_.tool == Tool::Line) {
        if (!moved_) {
            cov_.touched = IRect();
            stampPoint(cov_, anchorX_, anchorY_);
            renderRect(cov_.touched);
        } else {
            commitLive();
        }
        return;
    }
    if (inPrecision_) {
        commitLive();
        inPrecision_ = false;
    }
}

IRect Stroke::takeDirty() {
    IRect d = dirty_;
    dirty_ = IRect();
    return d;
}

// ---- Fill ---------------------------------------------------------------------------------

static bool colorsClose(Color a, Color b, int tol) {
    return std::abs((int)a.r - b.r) <= tol && std::abs((int)a.g - b.g) <= tol &&
           std::abs((int)a.b - b.b) <= tol && std::abs((int)a.a - b.a) <= tol;
}

IRect floodFill(Document& doc, int partId, int sx, int sy, const FillParams& fp,
                const bool allowedBoxes[kBoxCount]) {
    Image* img = doc.partImage(partId);
    if (!img) return IRect();
    const SkinMap& map = doc.map();
    const int w = img->w, h = img->h;
    if (sx < 0 || sy < 0 || sx >= w || sy >= h) return IRect();
    const int seedBox = map.boxAt(sx, sy), seedFace = map.faceAt(sx, sy);
    if (seedBox < 0 || (allowedBoxes && !allowedBoxes[seedBox])) return IRect();
    const Image& sample = fp.sampleComposite ? doc.composite() : *img;
    const Color seed = sample.at(sx, sy);
    const int tol = (int)std::lround(fp.tolerance * 2.55f);

    auto inRegion = [&](int x, int y) {
        int b = map.boxAt(x, y);
        if (b < 0 || (allowedBoxes && !allowedBoxes[b])) return false;
        switch (fp.limit) {
            case FillParams::Face: return b == seedBox && map.faceAt(x, y) == seedFace;
            case FillParams::BodyPart: return b == seedBox;
            default: return true;
        }
    };
    std::vector<uint8_t> mark((size_t)w * h, 0);
    std::vector<size_t> hits;
    auto accept = [&](int x, int y) { return inRegion(x, y) && colorsClose(sample.at(x, y), seed, tol); };
    if (fp.contiguous) {
        std::deque<std::pair<int, int>> q;
        q.emplace_back(sx, sy);
        mark[(size_t)sy * w + sx] = 1;
        while (!q.empty()) {
            auto [x, y] = q.front();
            q.pop_front();
            hits.push_back((size_t)y * w + x);
            const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; k++) {
                int nx = x + dx[k], ny = y + dy[k];
                if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                size_t ni = (size_t)ny * w + nx;
                if (mark[ni]) continue;
                if (!accept(nx, ny)) continue;
                mark[ni] = 1;
                q.emplace_back(nx, ny);
            }
        }
    } else {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                if (accept(x, y)) hits.push_back((size_t)y * w + x);
    }
    IRect changed;
    auto put = [&](size_t i) {
        if (img->px[i] == fp.color) return;
        img->px[i] = fp.color;
        changed = changed.unite(IRect((int)(i % w), (int)(i / w), 1, 1));
    };
    for (size_t i : hits) {
        put(i);
        if (fp.dual) {
            int m = map.mirrorOf(i);
            if (m >= 0) {
                int mb = map.boxes()[m];
                if (mb >= 0 && (!allowedBoxes || allowedBoxes[mb])) put((size_t)m);
            }
        }
    }
    doc.markDirty(changed);
    return changed;
}

IRect fillPolygon(Document& doc, int partId, const std::vector<std::pair<float, float>>& pts,
                  Color color, bool dual, const bool allowedBoxes[kBoxCount]) {
    Image* img = doc.partImage(partId);
    if (!img || pts.size() < 3) return IRect();
    const SkinMap& map = doc.map();
    float minY = 1e9f, maxY = -1e9f;
    for (auto& p : pts) {
        minY = std::min(minY, p.second);
        maxY = std::max(maxY, p.second);
    }
    int y0 = std::max(0, (int)std::floor(minY)), y1 = std::min(img->h - 1, (int)std::ceil(maxY));
    IRect changed;
    auto allowedAt = [&](size_t i) {
        int b = map.boxes()[i];
        return b >= 0 && (!allowedBoxes || allowedBoxes[b]);
    };
    auto put = [&](size_t i) {
        if (!allowedAt(i) || img->px[i] == color) return;
        img->px[i] = color;
        changed = changed.unite(IRect((int)(i % img->w), (int)(i / img->w), 1, 1));
    };
    std::vector<float> xs;
    for (int y = y0; y <= y1; y++) {
        float cy = y + 0.5f;
        xs.clear();
        for (size_t i = 0; i < pts.size(); i++) {
            auto a = pts[i], b = pts[(i + 1) % pts.size()];
            if ((a.second <= cy && b.second > cy) || (b.second <= cy && a.second > cy)) {
                float t = (cy - a.second) / (b.second - a.second);
                xs.push_back(a.first + t * (b.first - a.first));
            }
        }
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2) {
            int xa = (int)std::ceil(xs[k] - 0.5f), xb = (int)std::floor(xs[k + 1] - 0.5f);
            for (int x = std::max(0, xa); x <= std::min(img->w - 1, xb); x++) {
                size_t i = (size_t)y * img->w + x;
                put(i);
                if (dual) {
                    int m = map.mirrorOf(i);
                    if (m >= 0) put((size_t)m);
                }
            }
        }
    }
    doc.markDirty(changed);
    return changed;
}

IRect fillRect(Document& doc, int partId, const IRect& rr, Color c) {
    Image* img = doc.partImage(partId);
    if (!img) return IRect();
    IRect r = rr.intersect(img->bounds());
    for (int y = r.y; y < r.bottom(); y++)
        for (int x = r.x; x < r.right(); x++) img->at(x, y) = c;
    doc.markDirty(r);
    return r;
}

IRect clearRects(Document& doc, int partId, const std::vector<IRect>& rects) {
    IRect all;
    for (auto& r : rects) all = all.unite(fillRect(doc, partId, r, Color()));
    return all;
}

IRect applyMove(const Image& base, Image& target, const std::vector<IRect>& sel, int dx, int dy) {
    const IRect full = base.bounds();
    if (sel.empty()) {
        // whole layer: plain translation
        target.clear();
        for (int y = 0; y < base.h; y++) {
            int ty = y + dy;
            if (ty < 0 || ty >= base.h) continue;
            for (int x = 0; x < base.w; x++) {
                int tx = x + dx;
                if (tx < 0 || tx >= base.w) continue;
                target.at(tx, ty) = base.at(x, y);
            }
        }
        return full;
    }
    target = base;
    IRect changed;
    // lift everything first, then drop it
    for (auto& r0 : sel) {
        IRect r = r0.intersect(full);
        for (int y = r.y; y < r.bottom(); y++)
            for (int x = r.x; x < r.right(); x++) target.at(x, y) = Color();
        changed = changed.unite(r);
    }
    for (auto& r0 : sel) {
        IRect r = r0.intersect(full);
        for (int y = r.y; y < r.bottom(); y++)
            for (int x = r.x; x < r.right(); x++) {
                Color s = base.at(x, y);
                if (s.a == 0) continue;
                int tx = x + dx, ty = y + dy;
                if (!target.inside(tx, ty)) continue;
                target.at(tx, ty) = blendOver(target.at(tx, ty), s);
            }
        changed = changed.unite(IRect(r.x + dx, r.y + dy, r.w, r.h).intersect(full));
    }
    return changed;
}

}  // namespace sk
