// Gradient fill that works on zones (selections), faces or the whole 3D model.
#pragma once
#include <vector>

#include "document.h"

namespace sk {

enum class GradType : int { Linear = 0, Reflected, Radial, Angular, Diamond };
constexpr int kGradTypeCount = 5;
// How the gradient is stretched over the selected texels.
enum class GradSpan : int {
    Selection = 0,  // one gradient across everything that is selected
    Zone,           // every selected rectangle gets its own gradient
    Face,           // every face (of the model) touched by the selection gets its own gradient
    Model           // continuous across the 3D model: follows the real height / width of the body
};
constexpr int kGradSpanCount = 4;
enum class GradBlend : int { Replace = 0, Normal, Multiply, Screen, Overlay };
constexpr int kGradBlendCount = 5;
enum class GradInterp : int { RGB = 0, HSL };

struct GradStop {
    float pos = 0;  // 0..1
    Color color;
};

struct GradientParams {
    GradType type = GradType::Linear;
    GradSpan span = GradSpan::Selection;
    GradBlend blend = GradBlend::Replace;
    GradInterp interp = GradInterp::RGB;
    std::vector<GradStop> stops{{0.0f, Color(0, 0, 0, 255)}, {1.0f, Color(255, 255, 255, 255)}};
    float angle = 90.0f;   // degrees, 0 = left -> right, 90 = top -> bottom
    float scale = 1.0f;    // stretches the gradient (1 = edge to edge)
    float offset = 0.0f;   // slides the gradient (-1..1 of its length)
    float cx = 0.5f, cy = 0.5f;  // centre for radial / angular / diamond (0..1 of the zone)
    bool useAxis = false;  // the line was dragged by hand: start (ax0,ay0) -> end (ax1,ay1), texel units
    float ax0 = 0, ay0 = 0, ax1 = 0, ay1 = 0;
    bool reverse = false;
    int steps = 0;         // 0 = smooth, otherwise this many flat bands
    float dither = 0.0f;   // 0..1, only with bands
    float opacity = 1.0f;  // 0..1
    bool keepAlpha = false;  // only recolor texels that already have paint (never fills empty ones)
};

// Keeps the stops sorted and at least two.
void normalizeStops(GradientParams& g);
// Color of the gradient at position t (0..1), before reverse / bands.
Color sampleGradient(const GradientParams& g, float t);

// Paints the gradient into `partId` over the texels of `zones` that belong to a box in `allowed`.
// Returns the changed rectangle (empty if nothing was painted).
IRect applyGradient(Document& doc, int partId, const std::vector<IRect>& zones, const GradientParams& g,
                    const bool allowed[kBoxCount]);

}  // namespace sk
