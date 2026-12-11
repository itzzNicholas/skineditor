// .skineditor project files (everything in one portable file) and .skpreset files.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "document.h"
#include "history.h"

namespace sk {

constexpr const char* kProjectExt = ".skineditor";
constexpr const char* kPresetExt = ".skpreset";

// Save the whole project: parts (incl. deleted ones kept for undo), settings, and the full
// BetterUndo tree. Written atomically (temp file + rename).
bool saveProject(const std::string& path, const Document& doc, const History& hist,
                 const std::string& appVersion, std::string* err = nullptr);
bool loadProject(const std::string& path, std::unique_ptr<Document>& doc, History& hist,
                 std::string* err = nullptr);

// ---- Custom presets -------------------------------------------------------------------------

struct PresetPiece {
    IRect r;     // position in the preset's own resolution
    Image img;
};

struct Preset {
    std::string name;
    int res = 64;
    bool slim = false;
    std::vector<PresetPiece> pieces;
};

bool savePreset(const std::string& path, const Preset& p, std::string* err = nullptr);
bool loadPreset(const std::string& path, Preset& p, std::string* err = nullptr);

// Copy the given rectangles out of `source` (same size as the document) into a preset.
Preset makePreset(const std::string& name, const Document& doc, const Image& source,
                  const std::vector<IRect>& rects);

struct PresetPlacement {
    Image layer;          // doc-sized image with the preset pixels at their original places
    bool resized = false; // true if the preset resolution differs from the document
    int fromRes = 0, toRes = 0;
    bool slimMismatch = false;
};
PresetPlacement placePreset(const Preset& p, int docRes, bool docSlim);

std::string sanitizeFileName(const std::string& name);

// ---- Export ---------------------------------------------------------------------------------

// The finished skin at `size` x `size` (nearest when growing; area average or nearest when
// shrinking).
Image exportSkin(const Document& doc, int size, bool smooth);
// Writes name_<size>.png for each size into `dir`; returns number of files written.
int exportSkinSizes(const Document& doc, const std::string& dir, const std::string& baseName,
                    const std::vector<int>& sizes, bool smooth, std::vector<std::string>* written);

}  // namespace sk
