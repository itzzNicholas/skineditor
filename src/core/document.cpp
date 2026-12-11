#include "document.h"

#include <algorithm>
#include <cmath>

namespace sk {

const char* blendModeName(BlendMode m) {
    switch (m) {
        case BlendMode::Normal: return "Normal";
        case BlendMode::Multiply: return "Multiply";
        case BlendMode::Screen: return "Screen";
        case BlendMode::Overlay: return "Overlay";
    }
    return "Normal";
}

Document::Document(int res, bool slim)
    : res_(res), layout_(slim), map_(layout_, res), composite_(res, res) {
    int id = createPart("Skin");
    activePart = id;
}

void Document::setSlim(bool slim) {
    if (slim == layout_.slim()) return;
    layout_ = SkinLayout(slim);
    map_ = SkinMap(layout_, res_);
}

int Document::createPart(const std::string& name, const Image* init, int atIndex) {
    PartInfo p;
    p.id = nextPartId++;
    p.name = name;
    Image img(res_, res_);
    if (init) img.copyFrom(*init, 0, 0);
    pool[p.id] = std::move(img);
    if (atIndex < 0 || atIndex > (int)parts.size())
        parts.push_back(p);
    else
        parts.insert(parts.begin() + atIndex, p);
    markAllDirty();
    return p.id;
}

PartInfo* Document::findPart(int id) {
    for (auto& p : parts)
        if (p.id == id) return &p;
    return nullptr;
}
const PartInfo* Document::findPart(int id) const {
    for (auto& p : parts)
        if (p.id == id) return &p;
    return nullptr;
}
int Document::indexOf(int id) const {
    for (size_t i = 0; i < parts.size(); i++)
        if (parts[i].id == id) return (int)i;
    return -1;
}
Image* Document::partImage(int id) {
    auto it = pool.find(id);
    return it == pool.end() ? nullptr : &it->second;
}
const Image* Document::partImage(int id) const {
    auto it = pool.find(id);
    return it == pool.end() ? nullptr : &it->second;
}

std::string Document::uniquePartName(const std::string& base) const {
    auto exists = [&](const std::string& n) {
        for (auto& p : parts)
            if (p.name == n) return true;
        return false;
    };
    if (!exists(base)) return base;
    for (int i = 2;; i++) {
        std::string n = base + " " + std::to_string(i);
        if (!exists(n)) return n;
    }
}

// ---- Compositing --------------------------------------------------------------------------

namespace {
inline float blendChannel(BlendMode m, float cb, float cs) {
    switch (m) {
        case BlendMode::Multiply: return cb * cs;
        case BlendMode::Screen: return cb + cs - cb * cs;
        case BlendMode::Overlay: return cb <= 0.5f ? 2 * cb * cs : 1 - 2 * (1 - cb) * (1 - cs);
        default: return cs;
    }
}

inline uint8_t to8(float v) { return (uint8_t)std::lround(std::min(255.0f, std::max(0.0f, v * 255.0f))); }

Color blendLayer(Color dst, Color src, BlendMode mode, float opacity) {
    if (mode == BlendMode::Normal || dst.a == 0) return blendOver(dst, src, opacity);
    float sa = src.a / 255.0f * opacity;
    if (sa <= 0) return dst;
    float da = dst.a / 255.0f;
    float oa = sa + da * (1 - sa);
    float db[3] = {dst.r / 255.0f, dst.g / 255.0f, dst.b / 255.0f};
    float sb[3] = {src.r / 255.0f, src.g / 255.0f, src.b / 255.0f};
    float out[3];
    for (int i = 0; i < 3; i++) {
        float b = blendChannel(mode, db[i], sb[i]);
        out[i] = ((1 - da) * sa * sb[i] + (1 - sa) * da * db[i] + sa * da * b) / oa;
    }
    return Color(to8(out[0]), to8(out[1]), to8(out[2]), to8(oa));
}

// "Smart Parts": the part keeps its own hue/saturation but takes the lightness pattern of
// what lies right underneath, as if it were hiding it (hair covering eyes).
Color smartTint(Color c, Color below, float strength) {
    float h, s, l, bh, bs, bl;
    rgbToHsl(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, h, s, l);
    rgbToHsl(below.r / 255.0f, below.g / 255.0f, below.b / 255.0f, bh, bs, bl);
    float k = std::min(1.0f, std::max(0.0f, strength)) * (below.a / 255.0f);
    float nl = l + (bl - l) * k;
    float r, g, b;
    hslToRgb(h, s, nl, r, g, b);
    return Color(to8(r), to8(g), to8(b), c.a);
}
}  // namespace

bool Document::mergeDown(int upperId) {
    int i = indexOf(upperId);
    if (i <= 0) return false;
    PartInfo up = parts[i];
    Image* lower = partImage(parts[i - 1].id);
    const Image* upper = partImage(upperId);
    if (!lower || !upper) return false;
    for (int y = 0; y < res_; y++)
        for (int x = 0; x < res_; x++) {
            Color c = upper->at(x, y);
            if (c.a == 0) continue;
            if (smartEnabled && up.smart) {
                Color b = lower->at(x, y);
                if (b.a != 0) c = smartTint(c, b, smartStrength);
            }
            lower->at(x, y) = blendLayer(lower->at(x, y), c, up.blend, up.opacity);
        }
    parts.erase(parts.begin() + i);
    if (activePart == upperId) activePart = parts[i - 1].id;
    markAllDirty();
    return true;
}

void Document::compositeRect(const IRect& rr) {
    IRect r = rr.intersect(IRect(0, 0, res_, res_));
    if (r.empty()) return;
    struct Layer {
        const PartInfo* info;
        const Image* img;
    };
    std::vector<Layer> layers;
    for (auto& p : parts) {
        if (!p.visible || p.opacity <= 0.0f) continue;
        const Image* img = partImage(p.id);
        if (img) layers.push_back({&p, img});
    }
    const bool smart = smartEnabled;
    for (int y = r.y; y < r.bottom(); y++) {
        for (int x = r.x; x < r.right(); x++) {
            Color acc;
            const Image* prev = nullptr;
            for (auto& L : layers) {
                Color c = L.img->at(x, y);
                if (c.a != 0) {
                    if (smart && L.info->smart && prev) {
                        Color b = prev->at(x, y);
                        if (b.a != 0) c = smartTint(c, b, smartStrength);
                    }
                    acc = blendLayer(acc, c, L.info->blend, L.info->opacity);
                }
                prev = L.img;
            }
            composite_.at(x, y) = acc;
        }
    }
}

IRect Document::flush() {
    IRect d = dirty_;
    if (d.empty()) return d;
    compositeRect(d);
    dirty_ = IRect();
    flushed_ = flushed_.unite(d);
    return d;
}

void Document::recompositeAll() {
    markAllDirty();
    flush();
}

// ---- Undo support ---------------------------------------------------------------------------

StructSnap Document::captureStruct() const {
    StructSnap s;
    s.parts = parts;
    s.activePart = activePart;
    s.smartEnabled = smartEnabled;
    s.smartStrength = smartStrength;
    s.slim = layout_.slim();
    return s;
}

void Document::applyStruct(const StructSnap& s) {
    std::vector<PartInfo> np = s.parts;
    for (auto& p : np)
        if (const PartInfo* old = findPart(p.id)) p.visible = old->visible;
    parts = std::move(np);
    activePart = s.activePart;
    if (indexOf(activePart) < 0) activePart = parts.empty() ? 0 : parts.back().id;
    smartEnabled = s.smartEnabled;
    smartStrength = s.smartStrength;
    setSlim(s.slim);
    markAllDirty();
}

void Document::applyPatch(const Patch& p, bool useAfter) {
    Image* img = partImage(p.partId);
    if (!img) return;
    img->copyFrom(useAfter ? p.after : p.before, p.r.x, p.r.y);
    markDirty(p.r);
}

void Document::editableBoxes(bool out[kBoxCount]) const {
    for (int i = 0; i < kBoxCount; i++)
        out[i] = layout_.box(i).layer == view.activeLayer && view.boxVisible(layout_, i);
}

void Document::visibleBoxes(bool out[kBoxCount]) const {
    for (int i = 0; i < kBoxCount; i++) out[i] = view.boxVisible(layout_, i);
}

std::unique_ptr<Document> Document::fromSkinImage(const Image& img, const std::string& name,
                                                  std::string* note) {
    Image src = img;
    std::string msg;
    bool legacy = false;
    if (src.w == src.h * 2) {
        legacy = true;
    } else if (src.w != src.h) {
        // Not a skin shape: stretch to a square so the user can still see and fix it.
        int s = std::max(src.w, src.h);
        src = resizeImage(src, s, s, false);
        msg = "The image was not square; it was stretched to fit the skin layout.";
    }
    int w = legacy ? src.w : src.w;
    if (!isValidSkinRes(w)) {
        int target = nearestValidSkinRes(w);
        if (legacy)
            src = resizeImage(src, target, target / 2, w > target);
        else
            src = resizeImage(src, target, target, w > target);
        w = target;
        msg = "The image size was not a valid skin size; it was resized to " + std::to_string(target) + "x" +
              std::to_string(target) + ".";
    }
    auto doc = std::make_unique<Document>(w, false);
    doc->name = name;
    Image full;
    if (legacy) {
        full = convertLegacySkin(src, doc->map());
        if (msg.empty()) msg = "Old 64x32 skin converted to the modern 64x64 layout.";
    } else {
        full = src;
    }
    Image* base = doc->partImage(doc->activePart);
    base->copyFrom(full, 0, 0);
    doc->recompositeAll();
    if (note) *note = msg;
    return doc;
}

}  // namespace sk
