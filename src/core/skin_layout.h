// Minecraft skin UV layout (modern 64x64 format, scaled to any multiple of 64).
#pragma once
#include <cstdint>
#include <vector>

#include "image.h"

namespace sk {

enum class SkinLayer : int { Base = 0, Outer = 1 };
enum class BodyPart : int { Head = 0, Body, RArm, LArm, RLeg, LLeg };
// Faces of a cuboid. "Right"/"Left" are the player's own right/left sides.
enum class Face : int { Right = 0, Front, Left, Back, Top, Bottom };

constexpr int kBoxCount = 12;
constexpr int kBodyPartCount = 6;
constexpr int kFaceCount = 6;

// World space used by the 3D view: +X = player's left (screen right from the front),
// +Y = up, +Z = the direction the player faces. 1 unit = 1 skin pixel at 64x64.
struct BoxDef {
    const char* name;
    SkinLayer layer;
    BodyPart part;
    int ox, oy;       // UV origin at 64x64
    int w, h, d;      // box dimensions in texels (UV net sizes)
    float mn[3], mx[3];  // 3D extents (already inflated for outer layers)
    int mirror;       // index of the box that mirrors this one across the X=0 plane
};

struct FaceRect {
    int x, y, w, h;
};

class SkinLayout {
public:
    explicit SkinLayout(bool slim = false);
    bool slim() const { return slim_; }
    const BoxDef& box(int i) const { return boxes_[i]; }
    // Texture rectangle of a face at 64x64 resolution.
    static FaceRect faceRect(const BoxDef& b, Face f);

private:
    bool slim_;
    BoxDef boxes_[kBoxCount];
};

const char* bodyPartName(BodyPart p);   // English identifiers (translated by the UI)
const char* faceName(Face f);
const char* boxName(int box);

// Per-resolution lookup tables.
class SkinMap {
public:
    SkinMap() = default;
    SkinMap(const SkinLayout& layout, int res);

    int res() const { return res_; }
    int scale() const { return scale_; }
    bool valid() const { return res_ > 0; }
    // Box index (0..11) at a texel or -1 if the texel is not used by the skin.
    int boxAt(int x, int y) const { return (x < 0 || y < 0 || x >= res_ || y >= res_) ? -1 : box_[(size_t)y * res_ + x]; }
    int faceAt(int x, int y) const { return (x < 0 || y < 0 || x >= res_ || y >= res_) ? -1 : face_[(size_t)y * res_ + x]; }
    // Index of the texel that mirrors (left <-> right) texel idx on the 3D model, or -1.
    int mirrorOf(size_t idx) const { return mirror_[idx]; }
    const std::vector<int8_t>& boxes() const { return box_; }
    const std::vector<int8_t>& faces() const { return face_; }
    // Pixel rectangle of a face at this resolution.
    IRect faceRectPx(int box, Face f) const;
    // Bounding rectangle of a whole box net at this resolution.
    IRect boxRectPx(int box) const;
    // Rectangle of the face under (x,y), or an empty rect.
    IRect faceRectAt(int x, int y) const;

private:
    const SkinLayout* unused_ = nullptr;
    int res_ = 0, scale_ = 0;
    std::vector<int8_t> box_, face_;
    std::vector<int32_t> mirror_;
    std::vector<FaceRect> faceRects_;  // [box*6 + face], at this resolution
};

// Convert a legacy 64x32 skin (scaled: w x w/2) into the modern square layout.
Image convertLegacySkin(const Image& legacy, const SkinMap& map);

// A valid skin resolution is a multiple of 64 between 64 and 1024.
bool isValidSkinRes(int res);
int nearestValidSkinRes(int v);

}  // namespace sk
