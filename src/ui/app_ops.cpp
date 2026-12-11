// Edit operations on the document: parts, selections, clipboard, presets, floating images.
#include <algorithm>
#include <cmath>
#include <filesystem>

#include "app.h"

namespace fs = std::filesystem;

namespace sk {

namespace {
Patch fullPatchFor(int partId, const Image& img) {
    Patch p;
    p.partId = partId;
    IRect b = img.opaqueBounds();
    if (b.empty()) return p;
    p.r = b;
    p.before = Image(b.w, b.h);
    p.after = img.crop(b);
    return p;
}
}  // namespace

void App::withStruct(const std::string& label, const std::function<void()>& fn) {
    if (!ensureFork([this, label, fn] { withStruct(label, fn); })) return;
    EditCapture cap(*doc_, {}, true);
    fn();
    commitEdit(cap.finish(*doc_, label));
    viewChanged();
}

void App::opNewPart() {
    if (!ensureFork([this] { opNewPart(); })) return;
    EditCapture cap(*doc_, {}, true);
    int idx = doc_->indexOf(doc_->activePart) + 1;
    int id = doc_->createPart(doc_->uniquePartName(tr("Part")), nullptr, idx);
    doc_->activePart = id;
    commitEdit(cap.finish(*doc_, tr("New part")));
}

void App::opDuplicatePart() {
    if (!ensureFork([this] { opDuplicatePart(); })) return;
    const Image* src = doc_->partImage(doc_->activePart);
    const PartInfo* sp = doc_->findPart(doc_->activePart);
    if (!src || !sp) return;
    EditCapture cap(*doc_, {}, true);
    Image copy = *src;
    PartInfo props = *sp;
    int id = doc_->createPart(doc_->uniquePartName(props.name + " " + tr("copy")), &copy, doc_->indexOf(props.id) + 1);
    if (PartInfo* np = doc_->findPart(id)) {
        np->opacity = props.opacity;
        np->blend = props.blend;
        np->smart = props.smart;
    }
    doc_->activePart = id;
    HistAction a = cap.finish(*doc_, tr("Duplicate part"));
    Patch p = fullPatchFor(id, copy);
    if (!p.r.empty()) a.patches.push_back(std::move(p));
    commitEdit(std::move(a));
}

void App::opDeletePart() {
    if (doc_->parts.size() <= 1) {
        notify(tr("A skin needs at least one part."));
        return;
    }
    if (!ensureFork([this] { opDeletePart(); })) return;
    EditCapture cap(*doc_, {}, true);
    int idx = doc_->indexOf(doc_->activePart);
    if (idx < 0) return;
    doc_->parts.erase(doc_->parts.begin() + idx);
    idx = std::min(idx, (int)doc_->parts.size() - 1);
    doc_->activePart = doc_->parts[idx].id;
    doc_->markAllDirty();
    commitEdit(cap.finish(*doc_, tr("Delete part")));
}

void App::opMovePart(int dir) {
    int i = doc_->indexOf(doc_->activePart);
    int j = i + dir;
    if (i < 0 || j < 0 || j >= (int)doc_->parts.size()) return;
    if (!ensureFork([this, dir] { opMovePart(dir); })) return;
    EditCapture cap(*doc_, {}, true);
    std::swap(doc_->parts[i], doc_->parts[j]);
    doc_->markAllDirty();
    commitEdit(cap.finish(*doc_, tr("Reorder parts")));
}

void App::opMergeDown() {
    int i = doc_->indexOf(doc_->activePart);
    if (i <= 0) {
        notify(tr("There is no part below to merge into."));
        return;
    }
    if (!ensureFork([this] { opMergeDown(); })) return;
    int lowerId = doc_->parts[i - 1].id;
    EditCapture cap(*doc_, {lowerId}, true);
    doc_->mergeDown(doc_->activePart);
    commitEdit(cap.finish(*doc_, tr("Merge down")));
}

void App::opSelectAll() { sel_ = {IRect(0, 0, doc_->res(), doc_->res())}; }

void App::opClearSelection() {
    if (sel_.empty()) return;
    if (!ensureFork([this] { opClearSelection(); })) return;
    EditCapture cap(*doc_, {doc_->activePart}, false);
    clearRects(*doc_, doc_->activePart, sel_);
    commitEdit(cap.finish(*doc_, tr("Clear selection")));
}

void App::opSelectionToPart(bool cut) {
    if (sel_.empty()) {
        notify(tr("Select an area first (Select tool)."));
        return;
    }
    if (!ensureFork([this, cut] { opSelectionToPart(cut); })) return;
    Image* src = doc_->activeImage();
    if (!src) return;
    EditCapture cap(*doc_, {doc_->activePart}, true);
    Image piece(doc_->res(), doc_->res());
    for (auto& r0 : sel_) {
        IRect r = r0.intersect(src->bounds());
        for (int y = r.y; y < r.bottom(); y++)
            for (int x = r.x; x < r.right(); x++) piece.at(x, y) = src->at(x, y);
    }
    if (cut) clearRects(*doc_, doc_->activePart, sel_);
    int id = doc_->createPart(doc_->uniquePartName(tr("Part from selection")), &piece, doc_->indexOf(doc_->activePart) + 1);
    doc_->activePart = id;
    HistAction a = cap.finish(*doc_, tr("Selection to new part"));
    Patch p = fullPatchFor(id, piece);
    if (!p.r.empty()) a.patches.push_back(std::move(p));
    commitEdit(std::move(a));
}

void App::opCopy(bool cut) {
    const Image* src = doc_->partImage(doc_->activePart);
    if (!src) return;
    std::vector<IRect> rects = sel_;
    if (rects.empty()) {
        IRect b = src->opaqueBounds();
        if (b.empty()) {
            notify(tr("Nothing to copy."));
            return;
        }
        rects.push_back(b);
    }
    IRect u;
    for (auto& r : rects) u = u.unite(r.intersect(src->bounds()));
    if (u.empty()) return;
    Image out(u.w, u.h);
    for (auto& r0 : rects) {
        IRect r = r0.intersect(src->bounds());
        for (int y = r.y; y < r.bottom(); y++)
            for (int x = r.x; x < r.right(); x++) out.at(x - u.x, y - u.y) = src->at(x, y);
    }
    clipboard_ = out;
    platform::setClipboardImage(out);
    notify(cut ? tr("Cut") : tr("Copied"), 1.2f);
    if (cut) {
        if (sel_.empty()) sel_ = {u};
        opClearSelection();
    }
}

// ---- Floating images ---------------------------------------------------------------------------

void App::beginFloating(Image img, const std::string& label) {
    if (!img.valid()) return;
    float_ = Floating();
    float_.active = true;
    float_.src = std::move(img);
    float_.label = label;
    const int res = doc_->res();
    float s = std::min(1.0f, std::min((float)res / float_.src.w, (float)res / float_.src.h));
    float_.w = std::max(1.0f, std::floor(float_.src.w * s));
    float_.h = std::max(1.0f, std::floor(float_.src.h * s));
    // center on what the user is looking at
    ImVec2 c = toTexel(ImVec2(canvasPos_.x + canvasSize_.x * 0.5f, canvasPos_.y + canvasSize_.y * 0.5f));
    float_.x = std::floor(std::min(std::max(c.x - float_.w * 0.5f, 0.0f), (float)res - float_.w));
    float_.y = std::floor(std::min(std::max(c.y - float_.h * 0.5f, 0.0f), (float)res - float_.h));
    float_.texDirty = true;
    tool_ = Tool::Move;
    if (s < 1.0f) notify(tr("The image was larger than the skin and has been scaled to fit."), 4.0f);
}

void App::cancelFloating() {
    if (!float_.active) return;
    float_.tex.destroy();
    float_ = Floating();
}

void App::applyFloating() {
    if (!float_.active) return;
    if (!ensureFork([this] { applyFloating(); })) return;
    Image src = float_.src;
    if (float_.flipH || float_.flipV) {
        Image f(src.w, src.h);
        for (int y = 0; y < src.h; y++)
            for (int x = 0; x < src.w; x++) f.at(x, y) = src.at(float_.flipH ? src.w - 1 - x : x, float_.flipV ? src.h - 1 - y : y);
        src = std::move(f);
    }
    int tw = std::max(1, (int)std::lround(float_.w)), th = std::max(1, (int)std::lround(float_.h));
    Image scaled = resizeImage(src, tw, th, float_.smooth);
    EditCapture cap(*doc_, {}, true);
    Image layer(doc_->res(), doc_->res());
    layer.copyFrom(scaled, (int)std::lround(float_.x), (int)std::lround(float_.y));
    int id = doc_->createPart(doc_->uniquePartName(tr("Pasted image")), &layer, (int)doc_->parts.size());
    doc_->activePart = id;
    HistAction a = cap.finish(*doc_, tr("Place image"));
    Patch p = fullPatchFor(id, layer);
    if (!p.r.empty()) a.patches.push_back(std::move(p));
    commitEdit(std::move(a));
    cancelFloating();
    notify(tr("Image placed as a new part."));
}

void App::importImage(Image img, const std::string& name, const std::string& path) {
    if (!img.valid()) return;
    importDlg_ = ImportDialog();
    importDlg_.open = true;
    importDlg_.img = std::move(img);
    importDlg_.tex.create(importDlg_.img.w, importDlg_.img.h, true, false);
    importDlg_.tex.upload(importDlg_.img);
    importDlg_.name = name;
    importDlg_.path = path;
}

// ---- Presets -----------------------------------------------------------------------------------

void App::refreshPresets() {
    presets_.clear();
    std::error_code ec;
    fs::path dir = fs::u8path(presetDir());
    if (!fs::is_directory(dir, ec)) return;
    for (auto& e : fs::directory_iterator(dir, ec)) {
        if (e.path().extension() != kPresetExt) continue;
        Preset p;
        if (loadPreset(e.path().u8string(), p)) presets_.push_back({p.name, e.path().u8string()});
    }
    std::sort(presets_.begin(), presets_.end(), [](const PresetEntry& a, const PresetEntry& b) { return a.name < b.name; });
}

void App::opCreatePreset() {
    presetDlg_ = PresetDialog();
    presetDlg_.rects = sel_;
    presetDlg_.what = tr("selection");
    if (presetDlg_.rects.empty()) {
        int b = doc_->map().boxAt((int)ctxTexel_.x, (int)ctxTexel_.y);
        if (b >= 0) {
            presetDlg_.rects.push_back(doc_->map().boxRectPx(b));
            presetDlg_.what = tr(doc_->layout().box(b).name);
        }
    }
    if (presetDlg_.rects.empty()) {
        notify(tr("Select an area (Select tool) or right-click on a body part first."), 4.0f);
        return;
    }
    std::snprintf(presetDlg_.name, sizeof presetDlg_.name, "%s %d", tr("Preset"), (int)presets_.size() + 1);
    presetDlg_.open = true;
}

void App::opLoadPreset(const PresetEntry& entry) {
    if (!ensureFork([this, entry] { opLoadPreset(entry); })) return;
    Preset p;
    std::string err;
    if (!loadPreset(entry.path, p, &err)) {
        showInfo(tr("Could not load preset"), err);
        return;
    }
    PresetPlacement pl = placePreset(p, doc_->res(), doc_->slim());
    EditCapture cap(*doc_, {}, true);
    int id = doc_->createPart(doc_->uniquePartName(std::string(tr("Preset")) + ": " + p.name), &pl.layer, (int)doc_->parts.size());
    doc_->activePart = id;
    HistAction a = cap.finish(*doc_, std::string(tr("Load preset")) + ": " + p.name);
    Patch pt = fullPatchFor(id, pl.layer);
    if (!pt.r.empty()) a.patches.push_back(std::move(pt));
    commitEdit(std::move(a));
    std::string msg;
    if (pl.resized)
        msg += std::string(tr("This preset was made for a ")) + std::to_string(pl.fromRes) + "x" + std::to_string(pl.fromRes) +
               tr(" skin. It was resized automatically to fit this ") + std::to_string(pl.toRes) + "x" + std::to_string(pl.toRes) +
               tr(" skin.") + "\n";
    if (pl.slimMismatch) msg += tr("The preset was made for the other arm model (Classic/Slim); arms may need a touch-up.");
    if (!msg.empty()) showInfo(tr("Preset resized"), msg);
    else notify(std::string(tr("Preset loaded: ")) + p.name);
}

// ---- Demo skin (used for screenshots: --demo) ---------------------------------------------------

void App::buildDemo() {
    newDocument(64, false, "Demo Hero");
    Document& d = *doc_;
    const SkinMap& m = d.map();
    unsigned seed = 12345;
    auto rnd = [&]() {
        seed = seed * 1103515245u + 12345u;
        return (int)((seed >> 16) & 0x7fff);
    };
    auto jitter = [&](Color c, int amt) {
        int v = rnd() % (2 * amt + 1) - amt;
        auto cl = [](int x) { return (uint8_t)std::min(255, std::max(0, x)); };
        return Color(cl(c.r + v), cl(c.g + v), cl(c.b + v), c.a);
    };
    int base = d.activePart;
    d.findPart(base)->name = "Body";
    int hairId = d.createPart("Hair");
    int eyesId = d.createPart("Eyes");
    int clothesOut = d.createPart("Jacket");
    Image& skin = *d.partImage(base);
    Image& hair = *d.partImage(hairId);
    Image& eyes = *d.partImage(eyesId);
    Image& jacket = *d.partImage(clothesOut);
    auto face = [&](Image& img, int box, Face f, int rx, int ry, int rw, int rh, Color c, int jit = 0) {
        IRect r = m.faceRectPx(box, f);
        for (int y = ry; y < ry + rh && y < r.h; y++)
            for (int x = rx; x < rx + rw && x < r.w; x++)
                if (x >= 0 && y >= 0) img.at(r.x + x, r.y + y) = jit ? jitter(c, jit) : c;
    };
    auto allFaces = [&](Image& img, int box, Color c, int jit = 0) {
        for (int f = 0; f < 6; f++) {
            IRect r = m.faceRectPx(box, (Face)f);
            face(img, box, (Face)f, 0, 0, r.w, r.h, c, jit);
        }
    };
    const Color skinTone(232, 184, 150), shirt(52, 140, 170), pants(70, 76, 150), shoes(52, 52, 62);
    const Color hairC(96, 58, 38), hairHi(124, 78, 50), jacketC(214, 80, 70);
    // head
    allFaces(skin, 0, skinTone, 5);
    // body, arms, legs
    allFaces(skin, 2, shirt, 7);
    for (int b : {4, 6}) {
        allFaces(skin, b, shirt, 7);
        for (int f : {0, 1, 2, 3}) {
            IRect r = m.faceRectPx(b, (Face)f);
            face(skin, b, (Face)f, 0, r.h - 3, r.w, 3, skinTone, 5);
        }
        face(skin, b, Face::Bottom, 0, 0, 4, 4, skinTone, 5);
    }
    for (int b : {8, 10}) {
        allFaces(skin, b, pants, 7);
        for (int f : {0, 1, 2, 3}) {
            IRect r = m.faceRectPx(b, (Face)f);
            face(skin, b, (Face)f, 0, r.h - 3, r.w, 3, shoes, 4);
        }
        face(skin, b, Face::Bottom, 0, 0, 4, 4, shoes, 4);
    }
    // belt
    for (int f : {0, 1, 2, 3}) {
        IRect r = m.faceRectPx(2, (Face)f);
        face(skin, 2, (Face)f, 0, r.h - 2, r.w, 1, Color(60, 40, 30));
    }
    // hair part: top, back and fringe
    face(hair, 0, Face::Top, 0, 0, 8, 8, hairC, 8);
    face(hair, 0, Face::Back, 0, 0, 8, 8, hairC, 8);
    for (Face f : {Face::Right, Face::Left}) face(hair, 0, f, 0, 0, 8, 3, hairC, 8);
    face(hair, 0, Face::Right, 5, 3, 3, 4, hairC, 8);
    face(hair, 0, Face::Left, 0, 3, 3, 4, hairC, 8);
    face(hair, 0, Face::Back, 0, 6, 8, 2, hairC, 8);
    face(hair, 0, Face::Front, 0, 0, 8, 2, hairC, 8);
    face(hair, 0, Face::Front, 0, 2, 2, 2, hairC, 8);
    face(hair, 0, Face::Front, 6, 2, 2, 2, hairC, 8);
    face(hair, 0, Face::Front, 3, 2, 3, 1, hairC, 8);
    for (int i = 0; i < 18; i++) {
        IRect r = m.faceRectPx(0, Face::Top);
        hair.at(r.x + rnd() % 8, r.y + rnd() % 8) = hairHi;
    }
    // outer hair volume
    face(hair, 1, Face::Top, 0, 0, 8, 8, hairHi, 6);
    face(hair, 1, Face::Back, 0, 0, 8, 6, hairHi, 6);
    for (Face f : {Face::Right, Face::Left}) face(hair, 1, f, 0, 0, 8, 2, hairHi, 6);
    face(hair, 1, Face::Front, 0, 0, 8, 1, hairHi, 6);
    // eyes part
    face(eyes, 0, Face::Front, 1, 4, 2, 2, Color(255, 255, 255));
    face(eyes, 0, Face::Front, 5, 4, 2, 2, Color(255, 255, 255));
    face(eyes, 0, Face::Front, 2, 4, 1, 2, Color(54, 120, 220));
    face(eyes, 0, Face::Front, 5, 4, 1, 2, Color(54, 120, 220));
    face(eyes, 0, Face::Front, 1, 3, 2, 1, Color(70, 44, 30));
    face(eyes, 0, Face::Front, 5, 3, 2, 1, Color(70, 44, 30));
    face(eyes, 0, Face::Front, 3, 6, 2, 1, Color(214, 150, 120));
    face(eyes, 0, Face::Front, 3, 7, 2, 1, Color(176, 86, 86));
    // jacket (outer layer)
    for (Face f : {Face::Front, Face::Back, Face::Right, Face::Left, Face::Top}) {
        IRect r = m.faceRectPx(3, f);
        if (f == Face::Front) {
            face(jacket, 3, f, 0, 0, 3, r.h - 2, jacketC, 6);
            face(jacket, 3, f, r.w - 3, 0, 3, r.h - 2, jacketC, 6);
        } else {
            face(jacket, 3, f, 0, 0, r.w, std::max(1, r.h - 2), jacketC, 6);
        }
    }
    for (int b : {5, 7}) {
        for (Face f : {Face::Front, Face::Back, Face::Right, Face::Left}) {
            IRect r = m.faceRectPx(b, f);
            face(jacket, b, f, 0, 0, r.w, 8, jacketC, 6);
        }
    }
    d.activePart = base;
    d.recompositeAll();
    d.takeFlushed();
    viewInit_ = false;
    rebuildDisplayAll();
    rebuildMask();
    dirty3d_ = true;
    hist_.reset();
    savedHead_ = 0;
    forceModified_ = false;
    cam_.yaw = -34;
    cam_.pitch = 12;
}

}  // namespace sk
