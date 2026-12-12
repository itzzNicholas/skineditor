<p align="center">
  <img src="assets/banner.png" alt="SkinEditor" width="100%">
</p>

<p align="center">
  <b>The free, HD, <u>WYSIWYG 3D</u> skin editor that never forgets what you did.</b><br>
  Made for people who build Minecraft-style characters for stories, servers and roleplay.
</p>

<p align="center">
  <a href="https://github.com/itzzNicholas/skineditor/releases/latest"><img alt="Download" src="https://img.shields.io/badge/download-SkinEditor--Setup.exe-3ddc97?style=for-the-badge&logo=windows"></a>
  <img alt="License" src="https://img.shields.io/badge/license-AGPL--3.0-blue?style=for-the-badge">
  <img alt="C++17" src="https://img.shields.io/badge/C%2B%2B-17-00599C?style=for-the-badge&logo=cplusplus">
  <img alt="Free" src="https://img.shields.io/badge/price-free%20forever-ff69b4?style=for-the-badge">
</p>

<p align="center">
  <img src="docs/screenshots/main.png" alt="SkinEditor main window" width="92%">
</p>

---

## Why does this exist?

I was producing a **roleplay series** and needed lots of **well made, detailed skins**. Every skin editor I tried was clunky:
tiny canvases, no real layers, an undo that throws your work away, no way to try an idea without destroying the previous one.

So I built the editor I wanted - with the help of an AI - and it turned out to be so useful for the series that it felt wrong to keep it to myself.
**SkinEditor is free, has no ads, no accounts and no nagging.** Download it, make cool characters, have fun.

> Not affiliated with, endorsed by or connected to Mojang Studios or Microsoft. "Minecraft" is a trademark of Mojang Studios.

## Download

Grab it from the [latest release](https://github.com/itzzNicholas/skineditor/releases/latest):

* **`SkinEditor-Setup.exe`** - the **installer** (recommended). No administrator rights needed: it installs for your user, adds a Start menu entry
  (and an optional desktop shortcut), opens `.skineditor` files with a double-click, and has an uninstaller. Your skins are never touched.
* **`SkinEditor.exe`** - the **portable app**: a single file, nothing to install, run it from anywhere (even a USB stick).

The app tells you when a new version is out and can update itself.

Windows is the main target today. macOS and Linux come next, then Android (the code is already split so the editing engine has no UI or OS dependency).

## Highlights

The in-app welcome window sorts everything into three groups.

### Essentials
| | |
|---|---|
| **HD skins up to 1024 x 1024** | Presets **Classic 64**, **Bedrock 128**, **Super HD 256**, **Ultra HD 512** - or any size up to 1024. Export to PNG. |
| **Real tools** | **Pencil** (single pixel), **Brush** (soft, Paint.NET style), **Bucket**, **Eraser**, **Line**, color **Picker**, **Select** and **Move**. |
| **Bucket with a twist** | Hold **Shift** and drag with the left mouse button to *draw the area you want to fill*, release to fill it. |
| **WYSIWYG 3D editor** | The **big 3D model is the editor**: paint straight on the real skin and see exactly what you get, from any angle. A ring on the model shows where the brush will land (and the mirrored spot in Dual mode). Right-drag rotates, middle-drag moves, wheel zooms. The flat 2D skin stays one click (or `Tab`) away for precise work. |
| **Gradient tool (zones)** | Select a zone - in 2D *or directly on the 3D model* - and turn it into a gradient, previewed live on the model. Fully adjustable: any number of colors (with transparency), linear / reflected / radial / angular / diamond, angle, size, shift, flat **bands** with dithering, blend modes, opacity, RGB or HSL blending, and a line you can draw by hand. It can run per zone, per face, or **continuously across the whole 3D body**. |
| **Guide tool** | Draw guide lines on any face, mirrored around its center, with live readouts (*x: 1.5 from the left, 6.5 from the right*) and ready-made templates for **eyes**, so they end up perfectly level and symmetric instead of crooked. Guides show on the model and the skin and are saved in the project. |
| **Select in 3D** | The Select tool works on the 3D model too: drag a rectangle on a face or click a face to select all of it, then copy, create presets or apply a gradient. |
| **Grid and guides** | Toggle a **pixel grid**, **face borders**, a vertical + horizontal **center line** and a **center point** on every face - on the 3D model *and* on the 2D skin. They are drawn on the model, so they hide correctly behind it. |
| **All skin layers** | Edit base *and* outer layer (hat, jacket, sleeves, pants). Hide any layer with the eye; **hold** a row (with a progress animation) to *focus only on that layer* - SkinEditor hides the others for you. Hold again, or pick another, to leave. |
| **Colors that behave** | Hue/saturation wheel, transparency, paste any **HEX**, color picker right on the skin, and **drop an image on the color panel** to pick a color from the reference (the window closes after the pick). |
| **One `.skineditor` file** | Like a Photoshop file: parts, full history and the maximum resolution travel together, so you can open the project on any PC. |
| **Export anything** | One PNG, or **many resolutions at once** - there is no limit to how many sizes you choose. |

### Useful
| | |
|---|---|
| **BetterUndo** (*Tools > BetterUndo*) | Every action lives in a small window. Click a step to travel back; later steps stay visible but **blurred** and can be redone. Nothing is ever deleted. **Roads** (alternative versions) are optional and **off by default**: turn them on and every edit from the past starts a **named Road** you can come back to; leave them off and BetterUndo is a simple straight line (alternatives are still kept safely, just hidden). The whole tree is saved in the project. |
| **Parts** | Layers like in Paint.NET: hair, eyes, clothes... reorder them, opacity, blend modes, merge down, build a part from a selection. |
| **Smart Parts** | Put *Eyes* under *Hair*: where the hair covers them it keeps its color but subtly shows the eyes underneath, as if the hair were hiding the real eyes. |
| **Custom Presets** | Select one or more parts of a skin, right-click > **Create Preset**. Later right-click > **Load Preset** puts them back in **exactly the same place** as a *new part* (it never replaces anything). Different skin size? It is resized automatically, with a warning. |
| **Dual mode** | Everything you draw is mirrored to the other side of the model (left/right arms and legs, correct face orientation). |
| **Precision** | Hold **Shift** with Pencil or Brush and your wobbly stroke becomes a perfectly straight line from where you started. |
| **Paste or drop an image** | Paste or drag any picture in: a window lets you select the region you want, then you place it on the skin and move/scale it like an image before it becomes a part. |

### Comforts
* Easy keyboard shortcuts for everything, mouse zoom/pan, 3D camera presets.
* **Skippable first-run tutorial**, always available again at *Tools > App Tutorial* (F1).
* **English** (default) and **Italiano**.
* Automatic updates from GitHub.
* **Discord Rich Presence**: shows the file you are editing, the time spent and the link to this repository on your Discord profile (turn it off in *Preferences*). It needs a Discord application ID: put the ID in the `DISCORD_CLIENT_ID` file before building, or paste it in Preferences.
* Completely free. No ads. No intrusive anything.

<p align="center">
  <img src="docs/screenshots/guides.png" alt="3D editor with grid, center lines and center points" width="92%">
</p>
<p align="center">
  <img src="docs/screenshots/betterundo.png" alt="BetterUndo with two Roads" width="48%">
  <img src="docs/screenshots/welcome.png" alt="Welcome window" width="48%">
</p>
<p align="center">
  <img src="docs/screenshots/tour.png" alt="First-run tour" width="48%">
  <img src="docs/screenshots/italiano.png" alt="Italian interface" width="48%">
</p>

## Keyboard & mouse

| Action | Keys |
|---|---|
| Tools | `P` Pencil - `B` Brush - `G` Bucket - `E` Eraser - `L` Line - `I` Picker - `S` Select - `V` Move - `H` Gradient - `U` Guide |
| Dual mode / swap colors | `D` / `X` |
| Brush size | `[` and `]` |
| Undo / Redo | `Ctrl+Z` / `Ctrl+Y` (or `Ctrl+Shift+Z`) |
| New / Open / Save / Save as | `Ctrl+N` / `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` |
| Export PNG / many sizes | `Ctrl+E` / `Ctrl+Shift+E` |
| Import image / paste | `Ctrl+I` / `Ctrl+V` |
| Copy, cut, select all | `Ctrl+C`, `Ctrl+X`, `Ctrl+A` |
| Selection to new part | `Ctrl+J` |
| Straight line (Pencil/Brush/Line) | hold `Shift` |
| Erase while drawing | hold `Ctrl` |
| Pick a color with any tool | `Alt` + click |
| Zoom | mouse wheel |
| Pan the view | middle mouse, or `Space` + drag |
| Rotate the 3D model | right mouse drag in the 3D view (or `Alt` + left drag) |
| Swap the big view (3D / 2D) | `Tab` |
| Pixel grid / center lines + points | `Ctrl+G` / `Ctrl+Shift+G` |
| Apply the gradient preview | `Enter` |
| Remove a guide | right-click it (2D) / `Ctrl`+click (3D) |
| Fit to window | `0` |
| 3D camera presets | `1`-`6` |
| Tutorial | `F1` |

## Build it yourself

You need CMake 3.16+ and a C++17 compiler. Everything else (Dear ImGui, GLFW, stb) is included in `third_party/`.

**Linux / macOS** (native build, also useful for development):

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/core_tests        # unit tests of the editing engine
./build/skineditor
```

**Windows `.exe` cross-compiled from Linux** (this is what the CI does):

```bash
sudo apt install mingw-w64 ninja-build cmake
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake
cmake --build build-win       # -> build-win/SkinEditor.exe (one static file)
```

On Windows you can also build natively with MinGW-w64 or MSVC through CMake.

Handy options while developing: `skineditor --demo` (loads a demo skin), `--screenshot out.png --frames 10` (renders headless and exits), `--italian`, `--welcome`, `--tour`.

### How the code is organized

```
src/core      GUI-free engine: image ops, skin layout & UV maps, parts, history tree, tools,
              software 3D renderer, file formats, update check, i18n  (fully unit tested)
src/platform  OS integration: native dialogs, clipboard, HTTP, self-update (Windows + POSIX)
src/ui        Dear ImGui application: 3D editor, 2D canvas, panels, dialogs, BetterUndo, tutorial
tests         core_tests: ~190,000 checks (geometry, mirroring, history, file round-trips...)
installer     NSIS script for SkinEditor-Setup.exe (makensis -DVERSION=... installer/skineditor.nsi)
tools         asset generator and the translation checker
```

To add or fix a translation, edit `src/core/i18n_it.cpp` (the English text is the key) and run `python3 tools/check_i18n.py`.

## Releases & automatic updates

Every push is built and tested by GitHub Actions (`.github/workflows/ci.yml`). When everything is green:

1. changes pushed to a branch are **merged into `main` automatically** (put `[skip merge]` in the commit message to opt out);
2. if `VERSION` contains a version without a release yet, a **GitHub release `vX.Y.Z`** is published with `SkinEditor-Setup.exe` (NSIS installer, built from `installer/skineditor.nsi`) and the portable `SkinEditor.exe`.

SkinEditor checks `releases/latest` of this repository at startup, and offers to download and install the new `SkinEditor.exe` (it replaces the installed or portable copy in place) (Preferences lets you turn that off).

## Roadmap

- [x] Windows
- [ ] macOS, then Linux packages
- [ ] Android (touch UI on the same engine)
- [ ] More blend modes, animation-friendly capes/elytra layout, skin library

Ideas and bug reports are very welcome in the [issue tracker](https://github.com/itzzNicholas/skineditor/issues).

## License

[GNU AGPL v3](LICENSE). Bundled libraries keep their own licenses: Dear ImGui (MIT), GLFW (zlib/libpng), stb (public domain / MIT).
