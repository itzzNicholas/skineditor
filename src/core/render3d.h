// CPU ray-cast renderer + picking for the player model (no GPU needed; fully testable).
#pragma once
#include "image.h"
#include "skin_layout.h"

namespace sk {

struct Camera {
    float yaw = -32.0f;    // degrees, 0 = looking at the front of the model
    float pitch = 14.0f;   // degrees above the horizon
    float dist = 78.0f;
    float tx = 0.0f, ty = 15.5f, tz = 0.0f;  // look-at target
    float fov = 30.0f;     // vertical field of view in degrees
};

struct Hit {
    bool hit = false;
    int box = -1;
    Face face = Face::Front;
    int tx = 0, ty = 0;      // texel under the pointer
    float fx = 0, fy = 0;    // fractional texel coordinates (texel units)
    float t = 0;
};

struct Render3DOptions {
    bool boxVisible[kBoxCount];
    bool floorShadow = true;
    bool ghost = false;  // show empty (transparent) texels of the base layer as a faint ghost
    Render3DOptions() {
        for (bool& b : boxVisible) b = true;
    }
};

void render3D(const Image& tex, const SkinMap& map, const SkinLayout& layout, const Camera& cam,
              const Render3DOptions& opt, Image& out);

// Finds the first box (among `accept`) crossed by the ray through pixel (px,py).
// If `tex` is given, fully transparent texels are skipped (used by the color picker).
bool pick3D(const SkinMap& map, const SkinLayout& layout, const Camera& cam, int w, int h, float px,
            float py, const bool accept[kBoxCount], const Image* tex, Hit& out);

void cameraPreset(Camera& cam, int preset);  // 0 front, 1 back, 2 right, 3 left, 4 top, 5 default

}  // namespace sk
