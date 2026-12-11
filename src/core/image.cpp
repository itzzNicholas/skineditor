#include "image.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_ONLY_TGA
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../third_party/stb/stb_image.h"
#include "../../third_party/stb/stb_image_write.h"

namespace sk {

namespace fs = std::filesystem;

static inline uint8_t clamp8(float v) {
    return (uint8_t)std::lround(std::min(255.0f, std::max(0.0f, v)));
}

Color blendOver(Color d, Color s, float so) {
    float sa = (s.a / 255.0f) * so;
    if (sa <= 0.0f) return d;
    if (d.a == 0 || sa >= 1.0f) return Color(s.r, s.g, s.b, clamp8(sa * 255.0f));
    float da = d.a / 255.0f;
    float k = da * (1.0f - sa);
    float oa = sa + k;
    if (oa <= 0.0f) return Color();
    return Color(clamp8((s.r * sa + d.r * k) / oa), clamp8((s.g * sa + d.g * k) / oa),
                 clamp8((s.b * sa + d.b * k) / oa), clamp8(oa * 255.0f));
}

Image Image::crop(const IRect& r) const {
    Image out(std::max(r.w, 0), std::max(r.h, 0));
    for (int y = 0; y < out.h; y++)
        for (int x = 0; x < out.w; x++) out.at(x, y) = get(r.x + x, r.y + y);
    return out;
}

void Image::copyFrom(const Image& src, int dx, int dy) {
    for (int y = 0; y < src.h; y++) {
        int ty = dy + y;
        if (ty < 0 || ty >= h) continue;
        for (int x = 0; x < src.w; x++) {
            int tx = dx + x;
            if (tx < 0 || tx >= w) continue;
            at(tx, ty) = src.at(x, y);
        }
    }
}

void Image::blendFrom(const Image& src, int dx, int dy, float opacity) {
    for (int y = 0; y < src.h; y++) {
        int ty = dy + y;
        if (ty < 0 || ty >= h) continue;
        for (int x = 0; x < src.w; x++) {
            int tx = dx + x;
            if (tx < 0 || tx >= w) continue;
            Color s = src.at(x, y);
            if (s.a == 0) continue;
            at(tx, ty) = blendOver(at(tx, ty), s, opacity);
        }
    }
}

IRect Image::opaqueBounds() const {
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (at(x, y).a) {
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x);
                y1 = std::max(y1, y);
            }
    if (x1 < 0) return IRect();
    return IRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}

// ---- Resampling -------------------------------------------------------------------------

namespace {
struct Acc {
    float r = 0, g = 0, b = 0, a = 0;
};

// Resample one axis. Returns premultiplied-free (straight) result.
Image resizeAxis(const Image& src, int nw, int nh, bool smooth) {
    // Horizontal pass when nw != w, vertical when nh != h; called with only one differing.
    Image out(nw, nh);
    if (nw != src.w) {
        for (int y = 0; y < nh; y++) {
            for (int x = 0; x < nw; x++) {
                double s0 = (double)x * src.w / nw, s1 = (double)(x + 1) * src.w / nw;
                if (src.w <= nw || !smooth) {
                    int sx = std::min(src.w - 1, (int)std::floor((x + 0.5) * src.w / nw));
                    out.at(x, y) = src.at(sx, y);
                    continue;
                }
                Acc a;
                double wsum = 0;
                for (int sx = (int)std::floor(s0); sx < (int)std::ceil(s1) && sx < src.w; sx++) {
                    double wgt = std::min<double>(sx + 1, s1) - std::max<double>(sx, s0);
                    if (wgt <= 0) continue;
                    Color c = src.at(sx, y);
                    float pa = c.a / 255.0f * (float)wgt;
                    a.r += c.r * pa;
                    a.g += c.g * pa;
                    a.b += c.b * pa;
                    a.a += pa;
                    wsum += wgt;
                }
                if (a.a <= 0 || wsum <= 0) {
                    out.at(x, y) = Color();
                } else {
                    out.at(x, y) = Color(clamp8(a.r / a.a), clamp8(a.g / a.a), clamp8(a.b / a.a),
                                         clamp8(a.a / (float)wsum * 255.0f));
                }
            }
        }
    } else {
        for (int y = 0; y < nh; y++) {
            for (int x = 0; x < nw; x++) {
                double s0 = (double)y * src.h / nh, s1 = (double)(y + 1) * src.h / nh;
                if (src.h <= nh || !smooth) {
                    int sy = std::min(src.h - 1, (int)std::floor((y + 0.5) * src.h / nh));
                    out.at(x, y) = src.at(x, sy);
                    continue;
                }
                Acc a;
                double wsum = 0;
                for (int sy = (int)std::floor(s0); sy < (int)std::ceil(s1) && sy < src.h; sy++) {
                    double wgt = std::min<double>(sy + 1, s1) - std::max<double>(sy, s0);
                    if (wgt <= 0) continue;
                    Color c = src.at(x, sy);
                    float pa = c.a / 255.0f * (float)wgt;
                    a.r += c.r * pa;
                    a.g += c.g * pa;
                    a.b += c.b * pa;
                    a.a += pa;
                    wsum += wgt;
                }
                if (a.a <= 0 || wsum <= 0) {
                    out.at(x, y) = Color();
                } else {
                    out.at(x, y) = Color(clamp8(a.r / a.a), clamp8(a.g / a.a), clamp8(a.b / a.a),
                                         clamp8(a.a / (float)wsum * 255.0f));
                }
            }
        }
    }
    return out;
}
}  // namespace

Image resizeImage(const Image& src, int nw, int nh, bool smooth) {
    if (!src.valid() || nw <= 0 || nh <= 0) return Image(std::max(nw, 0), std::max(nh, 0));
    if (nw == src.w && nh == src.h) return src;
    Image tmp = src;
    if (nw != tmp.w) tmp = resizeAxis(tmp, nw, tmp.h, smooth);
    if (nh != tmp.h) tmp = resizeAxis(tmp, tmp.w, nh, smooth);
    return tmp;
}

// ---- I/O --------------------------------------------------------------------------------

bool decodeImage(const uint8_t* data, size_t len, Image& out) {
    int w = 0, h = 0, n = 0;
    unsigned char* p = stbi_load_from_memory(data, (int)len, &w, &h, &n, 4);
    if (!p) return false;
    out = Image(w, h);
    std::memcpy(out.px.data(), p, (size_t)w * h * 4);
    stbi_image_free(p);
    return true;
}

bool loadImageFile(const std::string& path, Image& out) {
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f) return false;
    std::vector<uint8_t> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (buf.empty()) return false;
    return decodeImage(buf.data(), buf.size(), out);
}

std::vector<uint8_t> encodePNG(const Image& img) {
    std::vector<uint8_t> out;
    if (!img.valid()) return out;
    stbi_write_png_compression_level = 9;
    int len = 0;
    unsigned char* p = stbi_write_png_to_mem((const unsigned char*)img.px.data(), img.w * 4, img.w,
                                             img.h, 4, &len);
    if (!p) return out;
    out.assign(p, p + len);
    STBIW_FREE(p);
    return out;
}

bool savePNG(const std::string& path, const Image& img) {
    auto bytes = encodePNG(img);
    if (bytes.empty()) return false;
    std::error_code ec;
    fs::path p = fs::u8path(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write((const char*)bytes.data(), (std::streamsize)bytes.size());
    return (bool)f;
}

// ---- Color helpers ----------------------------------------------------------------------

void rgbToHsl(float r, float g, float b, float& h, float& s, float& l) {
    float mx = std::max({r, g, b}), mn = std::min({r, g, b});
    l = (mx + mn) * 0.5f;
    float d = mx - mn;
    if (d < 1e-6f) {
        h = 0;
        s = 0;
        return;
    }
    s = l > 0.5f ? d / (2.0f - mx - mn) : d / (mx + mn);
    if (mx == r)
        h = (g - b) / d + (g < b ? 6.0f : 0.0f);
    else if (mx == g)
        h = (b - r) / d + 2.0f;
    else
        h = (r - g) / d + 4.0f;
    h /= 6.0f;
}

static float hue2rgb(float p, float q, float t) {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1.0f / 6) return p + (q - p) * 6 * t;
    if (t < 0.5f) return q;
    if (t < 2.0f / 3) return p + (q - p) * (2.0f / 3 - t) * 6;
    return p;
}

void hslToRgb(float h, float s, float l, float& r, float& g, float& b) {
    if (s <= 1e-6f) {
        r = g = b = l;
        return;
    }
    float q = l < 0.5f ? l * (1 + s) : l + s - l * s;
    float p = 2 * l - q;
    r = hue2rgb(p, q, h + 1.0f / 3);
    g = hue2rgb(p, q, h);
    b = hue2rgb(p, q, h - 1.0f / 3);
}

std::string colorToHex(Color c, bool withAlpha) {
    char buf[16];
    if (withAlpha)
        std::snprintf(buf, sizeof buf, "#%02X%02X%02X%02X", c.r, c.g, c.b, c.a);
    else
        std::snprintf(buf, sizeof buf, "#%02X%02X%02X", c.r, c.g, c.b);
    return buf;
}

bool parseHexColor(const std::string& in, Color& out) {
    std::string s;
    for (char ch : in)
        if (!std::isspace((unsigned char)ch)) s += ch;
    if (!s.empty() && s[0] == '#') s.erase(0, 1);
    if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s.erase(0, 2);
    if (s.size() == 3 || s.size() == 4) {
        std::string e;
        for (char ch : s) {
            e += ch;
            e += ch;
        }
        s = e;
    }
    if (s.size() != 6 && s.size() != 8) return false;
    for (char ch : s)
        if (!std::isxdigit((unsigned char)ch)) return false;
    auto hx = [&](int i) { return (uint8_t)std::stoi(s.substr(i, 2), nullptr, 16); };
    out = Color(hx(0), hx(2), hx(4), s.size() == 8 ? hx(6) : 255);
    return true;
}

}  // namespace sk
