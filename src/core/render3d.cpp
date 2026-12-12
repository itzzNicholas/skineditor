#include "render3d.h"

#include <algorithm>
#include <cmath>
#include <thread>
#include <vector>

namespace sk {

namespace {

struct V3 {
    float x, y, z;
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V3 norm(V3 a) {
    float l = std::sqrt(dot(a, a));
    return l > 0 ? a * (1.0f / l) : a;
}

struct Basis {
    V3 eye, fwd, right, up;
    float tanH, aspect;
};

Basis makeBasis(const Camera& c, int w, int h) {
    const float d2r = 3.14159265f / 180.0f;
    float yaw = c.yaw * d2r, pitch = c.pitch * d2r;
    V3 target{c.tx, c.ty, c.tz};
    V3 eye = target + V3{std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)} * c.dist;
    Basis b;
    b.eye = eye;
    b.fwd = norm(target - eye);
    b.right = norm(cross(b.fwd, V3{0, 1, 0}));
    b.up = cross(b.right, b.fwd);
    b.tanH = std::tan(c.fov * d2r * 0.5f);
    b.aspect = (float)w / (float)h;
    return b;
}

inline V3 rayDir(const Basis& b, int w, int h, float px, float py) {
    float nx = 2.0f * px / w - 1.0f, ny = 1.0f - 2.0f * py / h;
    return norm(b.fwd + b.right * (nx * b.tanH * b.aspect) + b.up * (ny * b.tanH));
}

struct BoxHit {
    float t;
    int box;
    Face face;
    V3 p;
    float tie;  // distance of the hit from the box centre line (breaks ties between overlapping boxes)
};

bool intersectBox(const BoxDef& bx, V3 o, V3 d, BoxHit& out) {
    const float* mn = bx.mn;
    const float* mx = bx.mx;
    float oo[3] = {o.x, o.y, o.z}, dd[3] = {d.x, d.y, d.z};
    float tmin = -1e30f, tmax = 1e30f;
    int axis = -1;
    bool fromMin = false;
    for (int a = 0; a < 3; a++) {
        if (std::fabs(dd[a]) < 1e-9f) {
            if (oo[a] < mn[a] || oo[a] > mx[a]) return false;
            continue;
        }
        float inv = 1.0f / dd[a];
        float t1 = (mn[a] - oo[a]) * inv, t2 = (mx[a] - oo[a]) * inv;
        bool enterMin = dd[a] > 0;
        if (t1 > t2) std::swap(t1, t2);
        if (t1 > tmin) {
            tmin = t1;
            axis = a;
            fromMin = enterMin;
        }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    if (axis < 0 || tmin < 0) return false;
    out.t = tmin;
    out.p = o + d * tmin;
    out.tie = std::fabs(out.p.x - 0.5f * (mn[0] + mx[0]));
    if (axis == 0) out.face = fromMin ? Face::Right : Face::Left;
    else if (axis == 1) out.face = fromMin ? Face::Bottom : Face::Top;
    else out.face = fromMin ? Face::Back : Face::Front;
    return true;
}

// Texture coordinates (in texel units) of point p on a face.
void faceUV(const BoxDef& b, Face f, V3 p, float& s, float& t) {
    float ex = b.mx[0] - b.mn[0], ey = b.mx[1] - b.mn[1], ez = b.mx[2] - b.mn[2];
    switch (f) {
        case Face::Front: s = (p.x - b.mn[0]) / ex; t = (b.mx[1] - p.y) / ey; break;
        case Face::Back: s = (b.mx[0] - p.x) / ex; t = (b.mx[1] - p.y) / ey; break;
        case Face::Right: s = (p.z - b.mn[2]) / ez; t = (b.mx[1] - p.y) / ey; break;
        case Face::Left: s = (b.mx[2] - p.z) / ez; t = (b.mx[1] - p.y) / ey; break;
        case Face::Top:
        case Face::Bottom: s = (p.x - b.mn[0]) / ex; t = (p.z - b.mn[2]) / ez; break;
    }
    s = std::min(1.0f, std::max(0.0f, s));
    t = std::min(1.0f, std::max(0.0f, t));
}

void texelOf(const SkinMap& map, const SkinLayout& layout, const BoxHit& h, Hit& out) {
    float s = 0, t = 0;
    faceUV(layout.box(h.box), h.face, h.p, s, t);
    IRect r = map.faceRectPx(h.box, h.face);
    out.fx = r.x + s * r.w;
    out.fy = r.y + t * r.h;
    out.tx = r.x + std::min(r.w - 1, (int)std::floor(s * r.w));
    out.ty = r.y + std::min(r.h - 1, (int)std::floor(t * r.h));
    out.box = h.box;
    out.face = h.face;
    out.t = h.t;
    out.hit = true;
}

inline void sortHits(BoxHit* h, int n) {
    for (int i = 1; i < n; i++) {
        BoxHit k = h[i];
        int j = i - 1;
        while (j >= 0 && (h[j].t > k.t + 1e-4f || (std::fabs(h[j].t - k.t) <= 1e-4f && h[j].tie > k.tie))) {
            h[j + 1] = h[j];
            j--;
        }
        h[j + 1] = k;
    }
}

const float kShade[6] = {0.80f, 0.92f, 0.80f, 0.74f, 1.00f, 0.56f};  // Right Front Left Back Top Bottom

}  // namespace

void cameraPreset(Camera& cam, int preset) {
    switch (preset) {
        case 0: cam.yaw = 0; cam.pitch = 4; break;
        case 1: cam.yaw = 180; cam.pitch = 4; break;
        case 2: cam.yaw = -90; cam.pitch = 4; break;   // looking at the right side
        case 3: cam.yaw = 90; cam.pitch = 4; break;
        case 4: cam.yaw = 0; cam.pitch = 85; break;
        default: { Camera d; cam = d; break; }  // Reset: also recentres and re-zooms
    }
}

bool projectPoint(const Camera& cam, int w, int h, float x, float y, float z, float& sx, float& sy) {
    Basis b = makeBasis(cam, w, h);
    V3 d = V3{x, y, z} - b.eye;
    float zf = dot(d, b.fwd);
    if (zf <= 1e-3f) return false;
    float nx = dot(d, b.right) / (zf * b.tanH * b.aspect), ny = dot(d, b.up) / (zf * b.tanH);
    sx = (nx + 1.0f) * 0.5f * w;
    sy = (1.0f - ny) * 0.5f * h;
    return true;
}

void facePoint(const SkinLayout& layout, int box, Face f, float s, float t, float out[3]) {
    const BoxDef& b = layout.box(box);
    float ex = b.mx[0] - b.mn[0], ey = b.mx[1] - b.mn[1], ez = b.mx[2] - b.mn[2];
    V3 p{0, 0, 0};
    switch (f) {
        case Face::Front: p = {b.mn[0] + s * ex, b.mx[1] - t * ey, b.mx[2]}; break;
        case Face::Back: p = {b.mx[0] - s * ex, b.mx[1] - t * ey, b.mn[2]}; break;
        case Face::Right: p = {b.mn[0], b.mx[1] - t * ey, b.mn[2] + s * ez}; break;
        case Face::Left: p = {b.mx[0], b.mx[1] - t * ey, b.mx[2] - s * ez}; break;
        case Face::Top: p = {b.mn[0] + s * ex, b.mx[1], b.mn[2] + t * ez}; break;
        case Face::Bottom: p = {b.mn[0] + s * ex, b.mn[1], b.mn[2] + t * ez}; break;
    }
    out[0] = p.x; out[1] = p.y; out[2] = p.z;
}

void cameraEye(const Camera& cam, float out[3]) {
    Basis b = makeBasis(cam, 16, 16);
    out[0] = b.eye.x; out[1] = b.eye.y; out[2] = b.eye.z;
}

bool facePlaneHit(const SkinLayout& layout, const Camera& cam, int w, int h, float px, float py, int box,
                  Face face, float& s, float& t) {
    float a[3], b[3], c[3];
    facePoint(layout, box, face, 0, 0, a);
    facePoint(layout, box, face, 1, 0, b);
    facePoint(layout, box, face, 0, 1, c);
    V3 p00{a[0], a[1], a[2]}, e1 = V3{b[0], b[1], b[2]} - p00, e2 = V3{c[0], c[1], c[2]} - p00;
    V3 n = cross(e1, e2);
    Basis bs = makeBasis(cam, w, h);
    V3 d = rayDir(bs, w, h, px, py);
    float den = dot(n, d);
    if (std::fabs(den) < 1e-9f) return false;
    float tt = dot(n, p00 - bs.eye) / den;
    if (tt <= 0) return false;
    V3 x = bs.eye + d * tt - p00;
    s = dot(x, e1) / dot(e1, e1);
    t = dot(x, e2) / dot(e2, e2);
    return true;
}

bool faceFacesCamera(const SkinLayout& layout, const Camera& cam, int box, Face face) {
    const BoxDef& bd = layout.box(box);
    float c[3];
    facePoint(layout, box, face, 0.5f, 0.5f, c);
    V3 centre{0.5f * (bd.mn[0] + bd.mx[0]), 0.5f * (bd.mn[1] + bd.mx[1]), 0.5f * (bd.mn[2] + bd.mx[2])};
    V3 nrm = V3{c[0], c[1], c[2]} - centre;
    Basis bs = makeBasis(cam, 16, 16);
    return dot(nrm, bs.eye - V3{c[0], c[1], c[2]}) > 0;
}

void panCamera(Camera& cam, float dxPx, float dyPx, int viewH) {
    Basis b = makeBasis(cam, 16, 16);
    float k = 2.0f * b.tanH * cam.dist / (float)std::max(1, viewH);
    V3 mv = b.right * (-dxPx * k) + b.up * (dyPx * k);
    cam.tx += mv.x;
    cam.ty += mv.y;
    cam.tz += mv.z;
    cam.tx = std::min(40.0f, std::max(-40.0f, cam.tx));
    cam.ty = std::min(60.0f, std::max(-10.0f, cam.ty));
    cam.tz = std::min(40.0f, std::max(-40.0f, cam.tz));
}

void render3D(const Image& tex, const SkinMap& map, const SkinLayout& layout, const Camera& cam,
              const Render3DOptions& opt, Image& out) {
    const int W = out.w, H = out.h;
    if (W <= 0 || H <= 0 || !tex.valid()) return;
    const Basis bs = makeBasis(cam, W, H);

    const float pxAngle = 2.0f * bs.tanH / (float)H;  // world size of one screen pixel per unit of distance
    const int ss = std::max(1, std::min(3, opt.ssaa));
    const bool anyGuide = opt.grid || opt.faceBorders || opt.centerLines || opt.centerPoints || !opt.guides.empty() || opt.selection;

    // Colours drawn on top of a texel by the guides (returns true if the colour was changed).
    auto guideColor = [&](const BoxHit& bh, const Hit& th, Color& c) {
        const BoxDef& bd = layout.box(bh.box);
        IRect fr = map.faceRectPx(bh.box, bh.face);
        float ex = bd.mx[0] - bd.mn[0], ey = bd.mx[1] - bd.mn[1], ez = bd.mx[2] - bd.mn[2];
        float wu, wv;  // world size of one texel along the face's u and v
        switch (bh.face) {
            case Face::Front: case Face::Back: wu = ex / fr.w; wv = ey / fr.h; break;
            case Face::Right: case Face::Left: wu = ez / fr.w; wv = ey / fr.h; break;
            default: wu = ex / fr.w; wv = ez / fr.h; break;
        }
        const float foot = bh.t * pxAngle;                // world size of a pixel here
        const float fu = foot / wu, fv = foot / wv;       // ... in texels
        const float lx = th.fx - fr.x, ly = th.fy - fr.y;
        auto mix = [&](int r, int g, int b2, float a) {
            c.r = (uint8_t)(c.r + (r - c.r) * a);
            c.g = (uint8_t)(c.g + (g - c.g) * a);
            c.b = (uint8_t)(c.b + (b2 - c.b) * a);
            c.a = 255;
        };
        if (c.a == 0) c = Color(40, 44, 54, 255);
        bool lightBg = luma(c) > 0.55f;
        if (opt.grid && fu < 0.75f && fv < 0.75f) {
            float du = std::fabs(lx - std::round(lx)), dv = std::fabs(ly - std::round(ly));
            if (du < fu * 0.5f + 0.01f || dv < fv * 0.5f + 0.01f) {
                float a = fu < 0.3f ? 0.34f : 0.24f;
                if (lightBg) mix(0, 0, 0, a); else mix(255, 255, 255, a);
            }
        }
        if (opt.faceBorders) {
            if (lx < fu * 0.8f || lx > fr.w - fu * 0.8f || ly < fv * 0.8f || ly > fr.h - fv * 0.8f) mix(255, 255, 255, 0.55f);
        }
        if (opt.centerLines) {
            if (std::fabs(lx - fr.w * 0.5f) < fu * 0.7f) mix(70, 200, 255, 0.85f);
            if (std::fabs(ly - fr.h * 0.5f) < fv * 0.7f) mix(255, 100, 200, 0.85f);
        }
        if (opt.centerPoints) {
            float dx = (lx - fr.w * 0.5f) / fu, dy = (ly - fr.h * 0.5f) / fv;
            float d2 = dx * dx + dy * dy;
            if (d2 < 5.0f * 5.0f) mix(255, 230, 60, d2 < 3.4f * 3.4f ? 1.0f : 0.8f);
        }
        for (const RenderGuide& g : opt.guides) {
            if (g.box != bh.box || g.face != (int)bh.face) continue;
            if (g.vertical ? std::fabs(lx - g.pos * fr.w) < fu * 0.7f : std::fabs(ly - g.pos * fr.h) < fv * 0.7f) mix(255, 170, 40, 0.95f);
        }
        if (opt.selection && (int)opt.selection->size() == map.res() * map.res()) {
            const int R = map.res();
            const std::vector<uint8_t>& sm = *opt.selection;
            auto sel = [&](int x, int y) { return x >= 0 && y >= 0 && x < R && y < R && sm[(size_t)y * R + x]; };
            if (sel(th.tx, th.ty)) {
                mix(90, 170, 255, 0.30f);
                float fxp = th.fx - th.tx, fyp = th.fy - th.ty;  // position inside the texel
                bool edge = (!sel(th.tx - 1, th.ty) && fxp < fu * 0.9f) || (!sel(th.tx + 1, th.ty) && 1 - fxp < fu * 0.9f) ||
                            (!sel(th.tx, th.ty - 1) && fyp < fv * 0.9f) || (!sel(th.tx, th.ty + 1) && 1 - fyp < fv * 0.9f);
                if (edge) mix(255, 255, 255, 0.85f);
            }
        }
    };

    auto shadeAt = [&](float px, float py, float& outR, float& outG, float& outB) {
        V3 d = rayDir(bs, W, H, px, py);
        BoxHit hits[kBoxCount];
        int n = 0;
        for (int b = 0; b < kBoxCount; b++) {
            if (!opt.boxVisible[b]) continue;
            BoxHit bh;
            bh.box = b;
            if (intersectBox(layout.box(b), bs.eye, d, bh)) hits[n++] = bh;
        }
        sortHits(hits, n);
        // background
        float gy = py / H;
        float br = 46 + 22 * (1 - gy), bg = 50 + 22 * (1 - gy), bb = 62 + 26 * (1 - gy);
        if (opt.floorShadow && d.y < -1e-4f) {
            float tt = -bs.eye.y / d.y;
            float fxp = bs.eye.x + d.x * tt, fzp = bs.eye.z + d.z * tt;
            float r = std::sqrt(fxp * fxp + fzp * fzp);
            float k = std::min(1.0f, std::max(0.0f, (18.0f - r) / 14.0f));
            k = k * k * (3 - 2 * k);
            float sh = 1.0f - 0.38f * k;
            br *= sh; bg *= sh; bb *= sh;
            if (r < 40.0f && std::fabs(r - 22.0f) < 0.18f) { br += 14; bg += 14; bb += 14; }
        }
        float ar = 0, ag = 0, ab = 0, aa = 0;  // premultiplied accumulation front-to-back
        for (int i = 0; i < n && aa < 0.999f; i++) {
            Hit th;
            texelOf(map, layout, hits[i], th);
            Color c = tex.at(th.tx, th.ty);
            if (c.a == 0) {
                const bool base = layout.box(hits[i].box).layer == SkinLayer::Base;
                if (!(opt.ghost && base)) {
                    if (anyGuide && base) { /* guides on empty base texels still show */ } else continue;
                } else {
                    c = Color(205, 212, 224, 70);
                }
            }
            if (anyGuide && layout.box(hits[i].box).layer == SkinLayer::Base) guideColor(hits[i], th, c);
            else if (anyGuide && c.a) guideColor(hits[i], th, c);
            float a = c.a / 255.0f;
            float sh = kShade[(int)hits[i].face];
            float w = a * (1.0f - aa);
            ar += c.r * sh * w;
            ag += c.g * sh * w;
            ab += c.b * sh * w;
            aa += w;
        }
        float rem = 1.0f - aa;
        outR = ar + br * rem;
        outG = ag + bg * rem;
        outB = ab + bb * rem;
    };

    auto renderRows = [&](int y0, int y1) {
        for (int y = y0; y < y1; y++) {
            for (int x = 0; x < W; x++) {
                float r = 0, g = 0, b = 0;
                for (int sy = 0; sy < ss; sy++)
                    for (int sx = 0; sx < ss; sx++) {
                        float rr, gg, bb2;
                        shadeAt(x + (sx + 0.5f) / ss, y + (sy + 0.5f) / ss, rr, gg, bb2);
                        r += rr; g += gg; b += bb2;
                    }
                float inv = 1.0f / (ss * ss);
                out.at(x, y) = Color((uint8_t)std::min(255.0f, r * inv), (uint8_t)std::min(255.0f, g * inv),
                                     (uint8_t)std::min(255.0f, b * inv), 255);
            }
        }
    };
    unsigned nt = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
    if (nt <= 1 || H < 64) {
        renderRows(0, H);
    } else {
        std::vector<std::thread> th;
        int per = (H + (int)nt - 1) / (int)nt;
        for (unsigned i = 0; i < nt; i++) {
            int a = (int)i * per, b = std::min(H, a + per);
            if (a >= b) break;
            th.emplace_back(renderRows, a, b);
        }
        for (auto& t : th) t.join();
    }
}

bool pick3D(const SkinMap& map, const SkinLayout& layout, const Camera& cam, int w, int h, float px,
            float py, const bool accept[kBoxCount], const Image* tex, Hit& out) {
    if (w <= 0 || h <= 0) return false;
    const Basis bs = makeBasis(cam, w, h);
    V3 d = rayDir(bs, w, h, px, py);
    BoxHit hits[kBoxCount];
    int n = 0;
    for (int b = 0; b < kBoxCount; b++) {
        if (!accept[b]) continue;
        BoxHit bh;
        bh.box = b;
        if (intersectBox(layout.box(b), bs.eye, d, bh)) hits[n++] = bh;
    }
    sortHits(hits, n);
    for (int i = 0; i < n; i++) {
        Hit th;
        texelOf(map, layout, hits[i], th);
        if (tex && tex->at(th.tx, th.ty).a == 0) continue;
        out = th;
        return true;
    }
    return false;
}

}  // namespace sk
