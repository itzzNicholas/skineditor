// Painting engine: strokes (pencil / brush / eraser / line), flood fill, lasso fill, move.
#pragma once
#include <vector>

#include "document.h"

namespace sk {

enum class Tool : int { Pencil = 0, Brush, Bucket, Eraser, Line, Picker, Select, Move, Gradient, Guide };
constexpr int kToolCount = 10;

struct StrokeParams {
    Tool tool = Tool::Brush;
    Color color{0, 0, 0, 255};
    float size = 3.0f;       // diameter in texels (square side for the pencil)
    float hardness = 0.8f;   // 0..1, brush only
    float opacity = 1.0f;    // 0..1
    bool aa = true;          // anti-aliased brush edge
    bool snap = true;        // snap stamps to the texel grid
    bool dual = false;       // Dual Mode: mirror every touched texel across the model
    bool erase = false;      // erase instead of paint (eraser tool, or the erase modifier)
};

// One mouse stroke applied to a single part. Pixels are written live so the caller only has to
// flush the document and upload the dirty rectangle.
class Stroke {
public:
    Stroke(Document& doc, int partId, const StrokeParams& p, const bool allowedBoxes[kBoxCount]);

    void begin(float x, float y);
    // `precision` = Shift held: the line from the anchor to the pointer is kept straight (and
    // snapped to 0/45/90 degrees when close). `jump` starts a new segment without connecting.
    void move(float x, float y, bool precision, bool jump = false);
    void end();

    // Area modified since the last call (for texture refresh).
    IRect takeDirty();
    bool valid() const { return img_ != nullptr; }

private:
    struct Buf {
        std::vector<float> v;
        IRect touched;
    };
    bool allowed(size_t idx) const;
    void setCov(Buf& b, int x, int y, float c);
    void stampPoint(Buf& b, float x, float y);
    void segment(Buf& b, float x0, float y0, float x1, float y1);
    void rasterLive(float x0, float y0, float x1, float y1);
    void commitLive();
    void renderRect(const IRect& r);
    void snapLine(float ax, float ay, float& x, float& y, bool tolerant) const;

    Document& doc_;
    Image* img_ = nullptr;
    int w_ = 0;
    StrokeParams p_;
    bool allowed_[kBoxCount];
    Image base_;
    Buf cov_, live_;
    IRect dirty_;
    float lastX_ = 0, lastY_ = 0;      // last freehand point
    float anchorX_ = 0, anchorY_ = 0;  // start of the current straight segment
    float endX_ = 0, endY_ = 0;
    bool inPrecision_ = false;
    bool moved_ = false;
    float stampX_ = -1e9f, stampY_ = -1e9f;
};

struct FillParams {
    Color color{0, 0, 0, 255};
    int tolerance = 0;          // percent 0..100
    bool contiguous = true;
    enum Limit { Face = 0, BodyPart, Layer } limit = BodyPart;
    bool sampleComposite = false;  // look at what is visible instead of just this part
    bool dual = false;
};

// Flood fill; returns the changed rectangle (empty if nothing changed).
IRect floodFill(Document& doc, int partId, int x, int y, const FillParams& fp,
                const bool allowedBoxes[kBoxCount]);
// Fill a freehand polygon (texel coordinates, even-odd rule).
IRect fillPolygon(Document& doc, int partId, const std::vector<std::pair<float, float>>& pts,
                  Color color, bool dual, const bool allowedBoxes[kBoxCount]);
// Fill a rectangle area with a color (replace).
IRect fillRect(Document& doc, int partId, const IRect& r, Color c);
// Erase pixels inside rectangles.
IRect clearRects(Document& doc, int partId, const std::vector<IRect>& rects);

// Translate the pixels inside `sel` (or the whole image when `sel` is empty) by (dx,dy).
// `base` is the untouched image; the result is written into `target`. Returns changed area.
IRect applyMove(const Image& base, Image& target, const std::vector<IRect>& sel, int dx, int dy);

// Snap a line end point relative to an anchor to multiples of 45 degrees.
void snapAngle45(float ax, float ay, float& x, float& y);

}  // namespace sk
