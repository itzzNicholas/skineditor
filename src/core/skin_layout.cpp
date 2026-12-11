#include "skin_layout.h"

#include <algorithm>
#include <cmath>

namespace sk {

bool isValidSkinRes(int res) { return res >= 64 && res <= 1024 && res % 64 == 0; }

int nearestValidSkinRes(int v) {
    int r = (int)std::lround(v / 64.0) * 64;
    return std::min(1024, std::max(64, r));
}

SkinLayout::SkinLayout(bool slim) : slim_(slim) {
    const int aw = slim ? 3 : 4;
    auto set = [&](int i, const char* name, SkinLayer layer, BodyPart part, int ox, int oy, int w,
                   int h, int d, float x0, float y0, float z0, float x1, float y1, float z1,
                   float inflate, int mirror) {
        boxes_[i] = BoxDef{name, layer, part, ox, oy, w, h, d,
                           {x0 - inflate, y0 - inflate, z0 - inflate},
                           {x1 + inflate, y1 + inflate, z1 + inflate}, mirror};
    };
    //  idx name        layer              part            ox  oy  w   h   d    x0   y0   z0   x1   y1  z1  inf  mirror
    set(0, "Head", SkinLayer::Base, BodyPart::Head, 0, 0, 8, 8, 8, -4, 24, -4, 4, 32, 4, 0.0f, 0);
    set(1, "Hat", SkinLayer::Outer, BodyPart::Head, 32, 0, 8, 8, 8, -4, 24, -4, 4, 32, 4, 0.5f, 1);
    set(2, "Body", SkinLayer::Base, BodyPart::Body, 16, 16, 8, 12, 4, -4, 12, -2, 4, 24, 2, 0.0f, 2);
    set(3, "Jacket", SkinLayer::Outer, BodyPart::Body, 16, 32, 8, 12, 4, -4, 12, -2, 4, 24, 2, 0.25f, 3);
    set(4, "Right Arm", SkinLayer::Base, BodyPart::RArm, 40, 16, aw, 12, 4, -4.0f - aw, 12, -2, -4, 24, 2, 0.0f, 6);
    set(5, "Right Sleeve", SkinLayer::Outer, BodyPart::RArm, 40, 32, aw, 12, 4, -4.0f - aw, 12, -2, -4, 24, 2, 0.25f, 7);
    set(6, "Left Arm", SkinLayer::Base, BodyPart::LArm, 32, 48, aw, 12, 4, 4, 12, -2, 4.0f + aw, 24, 2, 0.0f, 4);
    set(7, "Left Sleeve", SkinLayer::Outer, BodyPart::LArm, 48, 48, aw, 12, 4, 4, 12, -2, 4.0f + aw, 24, 2, 0.25f, 5);
    set(8, "Right Leg", SkinLayer::Base, BodyPart::RLeg, 0, 16, 4, 12, 4, -4, 0, -2, 0, 12, 2, 0.0f, 10);
    set(9, "Right Pants", SkinLayer::Outer, BodyPart::RLeg, 0, 32, 4, 12, 4, -4, 0, -2, 0, 12, 2, 0.25f, 11);
    set(10, "Left Leg", SkinLayer::Base, BodyPart::LLeg, 16, 48, 4, 12, 4, 0, 0, -2, 4, 12, 2, 0.0f, 8);
    set(11, "Left Pants", SkinLayer::Outer, BodyPart::LLeg, 0, 48, 4, 12, 4, 0, 0, -2, 4, 12, 2, 0.25f, 9);
}

FaceRect SkinLayout::faceRect(const BoxDef& b, Face f) {
    const int w = b.w, h = b.h, d = b.d;
    switch (f) {
        case Face::Right: return {b.ox, b.oy + d, d, h};
        case Face::Front: return {b.ox + d, b.oy + d, w, h};
        case Face::Left: return {b.ox + d + w, b.oy + d, d, h};
        case Face::Back: return {b.ox + d + w + d, b.oy + d, w, h};
        case Face::Top: return {b.ox + d, b.oy, w, d};
        case Face::Bottom: return {b.ox + d + w, b.oy, w, d};
    }
    return {0, 0, 0, 0};
}

const char* bodyPartName(BodyPart p) {
    switch (p) {
        case BodyPart::Head: return "Head";
        case BodyPart::Body: return "Body";
        case BodyPart::RArm: return "Right Arm";
        case BodyPart::LArm: return "Left Arm";
        case BodyPart::RLeg: return "Right Leg";
        case BodyPart::LLeg: return "Left Leg";
    }
    return "";
}

const char* faceName(Face f) {
    static const char* n[] = {"Right", "Front", "Left", "Back", "Top", "Bottom"};
    return n[(int)f];
}

const char* boxName(int box) {
    static const SkinLayout l(false);
    return (box >= 0 && box < kBoxCount) ? l.box(box).name : "";
}

SkinMap::SkinMap(const SkinLayout& layout, int res) : res_(res), scale_(res / 64) {
    const size_t n = (size_t)res * res;
    box_.assign(n, -1);
    face_.assign(n, -1);
    mirror_.assign(n, -1);
    faceRects_.resize(kBoxCount * kFaceCount);
    for (int b = 0; b < kBoxCount; b++) {
        for (int f = 0; f < kFaceCount; f++) {
            FaceRect r = SkinLayout::faceRect(layout.box(b), (Face)f);
            FaceRect s{r.x * scale_, r.y * scale_, r.w * scale_, r.h * scale_};
            faceRects_[b * kFaceCount + f] = s;
            for (int y = s.y; y < s.y + s.h && y < res; y++)
                for (int x = s.x; x < s.x + s.w && x < res; x++) {
                    size_t i = (size_t)y * res + x;
                    box_[i] = (int8_t)b;
                    face_[i] = (int8_t)f;
                }
        }
    }
    // Mirror: the 3D model is reflected through the X=0 plane. Every face keeps its kind except
    // Right<->Left, and the horizontal texture axis always runs along X (or Z, which keeps its
    // position under the reflection but flips direction between Right and Left), so the
    // mapping is simply "same row, mirrored column" inside the partner face.
    for (int b = 0; b < kBoxCount; b++) {
        const int pb = layout.box(b).mirror;
        for (int f = 0; f < kFaceCount; f++) {
            const FaceRect s = faceRects_[b * kFaceCount + f];
            int pf = f;
            if (f == (int)Face::Right) pf = (int)Face::Left;
            else if (f == (int)Face::Left) pf = (int)Face::Right;
            const FaceRect t = faceRects_[pb * kFaceCount + pf];
            for (int j = 0; j < s.h; j++)
                for (int i = 0; i < s.w; i++) {
                    int sx = s.x + i, sy = s.y + j;
                    int tx = t.x + (t.w - 1 - i), ty = t.y + j;
                    if (sx >= res || sy >= res || tx >= res || ty >= res) continue;
                    mirror_[(size_t)sy * res + sx] = (int32_t)((size_t)ty * res + tx);
                }
        }
    }
}

IRect SkinMap::faceRectPx(int box, Face f) const {
    const FaceRect& r = faceRects_[box * kFaceCount + (int)f];
    return IRect(r.x, r.y, r.w, r.h);
}

IRect SkinMap::boxRectPx(int box) const {
    IRect u;
    for (int f = 0; f < kFaceCount; f++) u = u.unite(faceRectPx(box, (Face)f));
    return u;
}

IRect SkinMap::faceRectAt(int x, int y) const {
    int b = boxAt(x, y), f = faceAt(x, y);
    if (b < 0 || f < 0) return IRect();
    return faceRectPx(b, (Face)f);
}

Image convertLegacySkin(const Image& legacy, const SkinMap& map) {
    const int res = map.res();
    Image out(res, res);
    for (int y = 0; y < std::min(legacy.h, res); y++)
        for (int x = 0; x < std::min(legacy.w, res); x++) out.at(x, y) = legacy.at(x, y);
    // Old skins only had one leg / one arm: mirror them onto the left side.
    for (int y = 0; y < res; y++)
        for (int x = 0; x < res; x++) {
            int b = map.boxAt(x, y);
            if (b != 4 && b != 8) continue;
            int m = map.mirrorOf((size_t)y * res + x);
            if (m >= 0) out.px[(size_t)m] = out.at(x, y);
        }
    return out;
}

}  // namespace sk
