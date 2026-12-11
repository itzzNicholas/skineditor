// SkinEditor - RGBA image primitives (CPU side, no GUI dependency).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace sk {

struct Color {
    uint8_t r = 0, g = 0, b = 0, a = 0;
    Color() = default;
    Color(uint8_t R, uint8_t G, uint8_t B, uint8_t A = 255) : r(R), g(G), b(B), a(A) {}
    bool operator==(const Color& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
    bool operator!=(const Color& o) const { return !(*this == o); }
};

struct IRect {
    int x = 0, y = 0, w = 0, h = 0;
    IRect() = default;
    IRect(int X, int Y, int W, int H) : x(X), y(Y), w(W), h(H) {}
    bool empty() const { return w <= 0 || h <= 0; }
    int right() const { return x + w; }
    int bottom() const { return y + h; }
    bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    IRect unite(const IRect& o) const {
        if (empty()) return o;
        if (o.empty()) return *this;
        int x0 = std::min(x, o.x), y0 = std::min(y, o.y);
        int x1 = std::max(right(), o.right()), y1 = std::max(bottom(), o.bottom());
        return IRect(x0, y0, x1 - x0, y1 - y0);
    }
    IRect intersect(const IRect& o) const {
        int x0 = std::max(x, o.x), y0 = std::max(y, o.y);
        int x1 = std::min(right(), o.right()), y1 = std::min(bottom(), o.bottom());
        if (x1 <= x0 || y1 <= y0) return IRect();
        return IRect(x0, y0, x1 - x0, y1 - y0);
    }
    bool operator==(const IRect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};

// Straight-alpha "source over" compositing.
Color blendOver(Color dst, Color src, float srcOpacity = 1.0f);

struct Image {
    int w = 0, h = 0;
    std::vector<Color> px;

    Image() = default;
    Image(int W, int H) : w(W), h(H), px((size_t)std::max(W, 0) * (size_t)std::max(H, 0)) {}

    bool valid() const { return w > 0 && h > 0; }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    Color& at(int x, int y) { return px[(size_t)y * w + x]; }
    const Color& at(int x, int y) const { return px[(size_t)y * w + x]; }
    Color get(int x, int y) const { return inside(x, y) ? at(x, y) : Color(); }
    IRect bounds() const { return IRect(0, 0, w, h); }
    void clear() { std::fill(px.begin(), px.end(), Color()); }
    void fill(Color c) { std::fill(px.begin(), px.end(), c); }

    Image crop(const IRect& r) const;                 // out-of-range areas become transparent
    void copyFrom(const Image& src, int dx, int dy);  // replace pixels (clipped)
    void blendFrom(const Image& src, int dx, int dy, float opacity = 1.0f);
    bool operator==(const Image& o) const { return w == o.w && h == o.h && px == o.px; }
    // Bounding box of non-transparent pixels (empty rect if none).
    IRect opaqueBounds() const;
};

// Resampling. `smooth` only matters when shrinking (area average); growing is always nearest.
Image resizeImage(const Image& src, int nw, int nh, bool smooth = true);

// PNG / image file helpers (UTF-8 paths).
bool decodeImage(const uint8_t* data, size_t len, Image& out);
bool loadImageFile(const std::string& path, Image& out);
std::vector<uint8_t> encodePNG(const Image& img);
bool savePNG(const std::string& path, const Image& img);

// Color-space helpers.
void rgbToHsl(float r, float g, float b, float& h, float& s, float& l);
void hslToRgb(float h, float s, float l, float& r, float& g, float& b);
inline float luma(Color c) { return (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) / 255.0f; }
std::string colorToHex(Color c, bool withAlpha);
bool parseHexColor(const std::string& s, Color& out);

}  // namespace sk
