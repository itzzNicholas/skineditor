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
        default: cam.yaw = -32; cam.pitch = 14; break;
    }
}

void render3D(const Image& tex, const SkinMap& map, const SkinLayout& layout, const Camera& cam,
              const Render3DOptions& opt, Image& out) {
    const int W = out.w, H = out.h;
    if (W <= 0 || H <= 0 || !tex.valid()) return;
    const Basis bs = makeBasis(cam, W, H);

    auto renderRows = [&](int y0, int y1) {
        for (int y = y0; y < y1; y++) {
            for (int x = 0; x < W; x++) {
                V3 d = rayDir(bs, W, H, x + 0.5f, y + 0.5f);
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
                float gy = (float)y / H;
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
                        if (!opt.ghost || layout.box(hits[i].box).layer != SkinLayer::Base) continue;
                        c = Color(205, 212, 224, 70);
                    }
                    float a = c.a / 255.0f;
                    float sh = kShade[(int)hits[i].face];
                    float w = a * (1.0f - aa);
                    ar += c.r * sh * w;
                    ag += c.g * sh * w;
                    ab += c.b * sh * w;
                    aa += w;
                }
                float rem = 1.0f - aa;
                Color o((uint8_t)std::min(255.0f, ar + br * rem), (uint8_t)std::min(255.0f, ag + bg * rem),
                        (uint8_t)std::min(255.0f, ab + bb * rem), 255);
                out.at(x, y) = o;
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
