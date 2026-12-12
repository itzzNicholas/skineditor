#include "gradient.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "render3d.h"

namespace sk {

namespace {

const float kPi = 3.14159265358979f;

float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

Color lerpColor(Color a, Color b, float k, GradInterp mode) {
    const float aa = a.a / 255.0f, ba = b.a / 255.0f;
    const float oa = aa + (ba - aa) * k;
    float r, g, bl;
    if (mode == GradInterp::HSL) {
        float h0, s0, l0, h1, s1, l1;
        rgbToHsl(a.r / 255.0f, a.g / 255.0f, a.b / 255.0f, h0, s0, l0);
        rgbToHsl(b.r / 255.0f, b.g / 255.0f, b.b / 255.0f, h1, s1, l1);
        if (s0 < 0.01f) h0 = h1;
        if (s1 < 0.01f) h1 = h0;
        float dh = h1 - h0;
        if (dh > 0.5f) dh -= 1.0f;
        if (dh < -0.5f) dh += 1.0f;
        float h = h0 + dh * k;
        h -= std::floor(h);
        hslToRgb(h, s0 + (s1 - s0) * k, l0 + (l1 - l0) * k, r, g, bl);
    } else {
        // weight by alpha so a transparent stop does not darken the color
        float wa = aa * (1 - k), wb = ba * k, ws = wa + wb;
        if (ws < 1e-6f) {
            r = a.r / 255.0f;
            g = a.g / 255.0f;
            bl = a.b / 255.0f;
        } else {
            r = (a.r * wa + b.r * wb) / ws / 255.0f;
            g = (a.g * wa + b.g * wb) / ws / 255.0f;
            bl = (a.b * wa + b.b * wb) / ws / 255.0f;
        }
    }
    auto q = [](float v) { return (uint8_t)std::lround(clamp01(v) * 255.0f); };
    return Color(q(r), q(g), q(bl), q(oa));
}

const float kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

float chBlend(GradBlend m, float d, float s) {
    switch (m) {
        case GradBlend::Multiply: return d * s;
        case GradBlend::Screen: return 1 - (1 - d) * (1 - s);
        case GradBlend::Overlay: return d < 0.5f ? 2 * d * s : 1 - 2 * (1 - d) * (1 - s);
        default: return s;
    }
}

struct Group {
    std::vector<int> idx;           // texel indices
    std::vector<float> u, v;        // coordinates of every texel (centre)
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
};

}  // namespace

void normalizeStops(GradientParams& g) {
    for (auto& s : g.stops) s.pos = clamp01(s.pos);
    std::stable_sort(g.stops.begin(), g.stops.end(), [](const GradStop& a, const GradStop& b) { return a.pos < b.pos; });
    while (g.stops.size() < 2) g.stops.push_back(g.stops.empty() ? GradStop{0, Color(0, 0, 0, 255)} : GradStop{1, g.stops.back().color});
}

Color sampleGradient(const GradientParams& g, float t) {
    if (g.stops.empty()) return Color();
    if (g.stops.size() == 1 || t <= g.stops.front().pos) return g.stops.front().color;
    if (t >= g.stops.back().pos) return g.stops.back().color;
    for (size_t i = 1; i < g.stops.size(); i++) {
        if (t <= g.stops[i].pos) {
            const GradStop &a = g.stops[i - 1], &b = g.stops[i];
            float span = b.pos - a.pos;
            float k = span < 1e-6f ? 1.0f : (t - a.pos) / span;
            return lerpColor(a.color, b.color, k, g.interp);
        }
    }
    return g.stops.back().color;
}

IRect applyGradient(Document& doc, int partId, const std::vector<IRect>& zones, const GradientParams& gIn,
                    const bool allowed[kBoxCount]) {
    Image* img = doc.partImage(partId);
    if (!img || zones.empty()) return IRect();
    GradientParams g = gIn;
    normalizeStops(g);
    const SkinMap& map = doc.map();
    const SkinLayout& layout = doc.layout();
    const int res = img->w;

    // ---- which texels, grouped by "span"
    std::map<int, Group> groups;
    std::vector<char> taken((size_t)res * res, 0);
    for (size_t zi = 0; zi < zones.size(); zi++) {
        IRect r = zones[zi].intersect(img->bounds());
        for (int y = r.y; y < r.bottom(); y++) {
            for (int x = r.x; x < r.right(); x++) {
                size_t idx = (size_t)y * res + x;
                if (taken[idx]) continue;
                int box = map.boxAt(x, y);
                if (box < 0 || !allowed[box]) continue;
                taken[idx] = 1;
                int key = 0;
                if (g.span == GradSpan::Zone) key = (int)zi;
                else if (g.span == GradSpan::Face) key = box * 8 + map.faceAt(x, y);
                Group& gr = groups[key];
                float u = x + 0.5f, v = y + 0.5f;
                if (g.span == GradSpan::Model) {
                    IRect fr = map.faceRectPx(box, (Face)map.faceAt(x, y));
                    float p[3];
                    facePoint(layout, box, (Face)map.faceAt(x, y), (u - fr.x) / std::max(1, fr.w), (v - fr.y) / std::max(1, fr.h), p);
                    u = -p[0];  // screen right when looking at the front of the model
                    v = -p[1];  // down
                }
                gr.idx.push_back((int)idx);
                gr.u.push_back(u);
                gr.v.push_back(v);
                gr.x0 = std::min(gr.x0, u);
                gr.x1 = std::max(gr.x1, u);
                gr.y0 = std::min(gr.y0, v);
                gr.y1 = std::max(gr.y1, v);
            }
        }
    }

    const float th = g.angle * kPi / 180.0f;
    const float dx = std::cos(th), dy = std::sin(th);
    const float op = clamp01(g.opacity);
    IRect changed;
    const bool axis = g.useAxis && g.span != GradSpan::Model;
    const float adx = g.ax1 - g.ax0, ady = g.ay1 - g.ay0;
    const float alen2 = adx * adx + ady * ady;

    for (auto& kv : groups) {
        Group& gr = kv.second;
        const float bw = gr.x1 - gr.x0, bh = gr.y1 - gr.y0;
        const float ccx = gr.x0 + bw * 0.5f, ccy = gr.y0 + bh * 0.5f;
        const float len = std::fabs(bw * dx) + std::fabs(bh * dy);
        const float px0 = gr.x0 + g.cx * bw, py0 = gr.y0 + g.cy * bh;
        float rad = 0, radD = 0;
        {
            float mx = std::max(g.cx, 1 - g.cx) * bw, my = std::max(g.cy, 1 - g.cy) * bh;
            rad = std::sqrt(mx * mx + my * my);
            radD = mx + my;
        }
        for (size_t i = 0; i < gr.idx.size(); i++) {
            const float u = gr.u[i], v = gr.v[i];
            float t = 0.5f;
            if (axis && alen2 > 1e-8f) {
                float rx = u - g.ax0, ry = v - g.ay0;
                switch (g.type) {
                    case GradType::Linear: t = (rx * adx + ry * ady) / alen2; break;
                    case GradType::Reflected: t = std::fabs((rx * adx + ry * ady) / alen2); break;
                    case GradType::Radial: t = std::sqrt(rx * rx + ry * ry) / std::sqrt(alen2); break;
                    case GradType::Diamond: t = (std::fabs(rx) + std::fabs(ry)) / std::max(1e-6f, std::fabs(adx) + std::fabs(ady)); break;
                    case GradType::Angular: {
                        float a = std::atan2(ry, rx) - std::atan2(ady, adx);
                        t = a / (2 * kPi);
                        t -= std::floor(t);
                        break;
                    }
                }
                t = g.type == GradType::Angular ? t - g.offset : t - g.offset;
            } else {
                switch (g.type) {
                    case GradType::Linear:
                    case GradType::Reflected: {
                        float tl = len < 1e-6f ? 0.5f : 0.5f + ((u - ccx) * dx + (v - ccy) * dy) / (len * std::max(0.05f, g.scale));
                        t = g.type == GradType::Linear ? tl : std::fabs(2 * tl - 1);
                        break;
                    }
                    case GradType::Radial: {
                        float r = std::sqrt((u - px0) * (u - px0) + (v - py0) * (v - py0));
                        t = rad < 1e-6f ? 0.0f : r / (rad * std::max(0.05f, g.scale));
                        break;
                    }
                    case GradType::Diamond: {
                        float r = std::fabs(u - px0) + std::fabs(v - py0);
                        t = radD < 1e-6f ? 0.0f : r / (radD * std::max(0.05f, g.scale));
                        break;
                    }
                    case GradType::Angular: {
                        float a = std::atan2(v - py0, u - px0) - th;
                        t = a / (2 * kPi) * std::max(0.05f, g.scale);
                        t -= std::floor(t);
                        break;
                    }
                }
                t -= g.offset;
            }
            if (g.type == GradType::Angular) t -= std::floor(t);
            t = clamp01(t);
            if (g.reverse) t = 1 - t;
            if (g.steps >= 2) {
                const int x = gr.idx[i] % res, y = gr.idx[i] / res;
                float b = kBayer[(y & 3) * 4 + (x & 3)] / 16.0f + 1.0f / 32.0f - 0.5f;
                float q = (t + b * g.dither / g.steps) * g.steps;
                int band = (int)std::floor(q);
                band = std::max(0, std::min(g.steps - 1, band));
                t = (float)band / (float)(g.steps - 1);
            }
            Color src = sampleGradient(g, t);
            Color& dst = img->px[gr.idx[i]];
            if (g.keepAlpha && dst.a == 0) continue;
            Color out = dst;
            const float sa = src.a / 255.0f * op;
            switch (g.blend) {
                case GradBlend::Replace: {
                    Color base = dst.a == 0 ? Color(src.r, src.g, src.b, 0) : dst;
                    out = lerpColor(base, src, op, GradInterp::RGB);
                    if (g.keepAlpha) out.a = dst.a;
                    break;
                }
                case GradBlend::Normal:
                    out = blendOver(dst, src, op);
                    if (g.keepAlpha) out.a = dst.a;
                    break;
                default: {
                    if (dst.a == 0) {
                        out = blendOver(dst, src, op);
                    } else {
                        auto ch = [&](uint8_t d, uint8_t s) {
                            float df = d / 255.0f, sf = s / 255.0f;
                            float m = chBlend(g.blend, df, sf);
                            return (uint8_t)std::lround(clamp01(df + (m - df) * sa) * 255.0f);
                        };
                        out = Color(ch(dst.r, src.r), ch(dst.g, src.g), ch(dst.b, src.b), dst.a);
                    }
                    break;
                }
            }
            if (!(out == dst)) {
                dst = out;
                int x = gr.idx[i] % res, y = gr.idx[i] / res;
                changed = changed.unite(IRect(x, y, 1, 1));
            }
        }
    }
    doc.markDirty(changed);
    return changed;
}

}  // namespace sk
