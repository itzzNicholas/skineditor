// The skin document: a stack of Parts (paint.net style layers) over the Minecraft UV layout.
#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "image.h"
#include "skin_layout.h"

namespace sk {

enum class BlendMode : int { Normal = 0, Multiply, Screen, Overlay };
constexpr int kBlendModeCount = 4;
const char* blendModeName(BlendMode m);

struct PartInfo {
    int id = 0;
    std::string name;
    float opacity = 1.0f;
    bool smart = true;     // "Smart Parts": adapt to the part right below (only if doc.smartEnabled)
    BlendMode blend = BlendMode::Normal;
    bool visible = true;   // view state; not part of undo history
};

// Pixel change of one part (rect + before/after contents) used by the BetterUndo history.
struct Patch {
    int partId = 0;
    IRect r;
    Image before, after;
};

// Structure of the document (everything that is not pixels) captured for undo.
struct StructSnap {
    std::vector<PartInfo> parts;  // bottom -> top
    int activePart = 0;
    bool smartEnabled = false;
    float smartStrength = 0.5f;
    bool slim = false;
};

// Which skin layers / body parts are shown. Pure view state.
struct ViewState {
    bool layerVisible[2] = {true, true};
    bool bodyVisible[kBodyPartCount] = {true, true, true, true, true, true};
    SkinLayer activeLayer = SkinLayer::Base;
    bool boxVisible(const SkinLayout& l, int box) const {
        const BoxDef& b = l.box(box);
        return layerVisible[(int)b.layer] && bodyVisible[(int)b.part];
    }
};

// A helper line the user placed on a face (Guide tool). Not part of the pixels or of the undo history.
struct Guide {
    int box = 0;
    int face = 0;
    bool vertical = true;  // vertical line (x position) or horizontal line (y position)
    float pos = 0.5f;      // 0..1 across the face, so it survives a resolution change
};

class Document {
public:
    explicit Document(int res = 64, bool slim = false);

    std::string name = "Untitled";
    std::vector<PartInfo> parts;  // bottom -> top
    std::unordered_map<int, Image> pool;  // pixel storage; also keeps deleted parts for undo
    int activePart = 0;
    int nextPartId = 1;
    bool smartEnabled = false;
    float smartStrength = 0.5f;
    ViewState view;
    std::vector<Guide> guides;

    int res() const { return res_; }
    bool slim() const { return layout_.slim(); }
    void setSlim(bool slim);
    const SkinLayout& layout() const { return layout_; }
    const SkinMap& map() const { return map_; }

    // ---- parts ----
    int createPart(const std::string& name, const Image* init = nullptr, int atIndex = -1);
    PartInfo* findPart(int id);
    const PartInfo* findPart(int id) const;
    int indexOf(int id) const;
    Image* partImage(int id);
    const Image* partImage(int id) const;
    Image* activeImage() { return partImage(activePart); }
    std::string uniquePartName(const std::string& base) const;
    // Flatten part `upperId` into the part right below it and remove the upper part from the stack.
    bool mergeDown(int upperId);

    // ---- compositing ----
    const Image& composite() const { return composite_; }
    void markDirty(const IRect& r) { dirty_ = dirty_.unite(r.intersect(IRect(0, 0, res_, res_))); }
    void markAllDirty() { dirty_ = IRect(0, 0, res_, res_); }
    // Recomposites the dirty area and returns it (empty if nothing was dirty).
    IRect flush();
    // Union of everything flush() recomposited since the last call (lets the UI refresh textures
    // even when the history flushed the document for it).
    IRect takeFlushed() {
        IRect r = flushed_;
        flushed_ = IRect();
        return r;
    }
    void recompositeAll();
    // Flattened image restricted to the given parts (ignoring view filters).
    Image flatten() const { return composite_; }

    // ---- undo support ----
    StructSnap captureStruct() const;
    void applyStruct(const StructSnap& s);
    void applyPatch(const Patch& p, bool useAfter);

    // Which boxes may currently be edited (active layer + visible)
    void editableBoxes(bool out[kBoxCount]) const;
    // Which boxes are drawn in the views.
    void visibleBoxes(bool out[kBoxCount]) const;

    // Build a document from an imported skin PNG. Sets `note` if the image had to be adapted.
    static std::unique_ptr<Document> fromSkinImage(const Image& img, const std::string& name,
                                                   std::string* note = nullptr);

private:
    void compositeRect(const IRect& r);
    int res_;
    SkinLayout layout_;
    SkinMap map_;
    Image composite_;
    IRect dirty_, flushed_;
};

}  // namespace sk
