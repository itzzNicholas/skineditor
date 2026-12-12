// SkinEditor application: window, state and all panels.
#pragma once
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "core/document.h"
#include "core/gradient.h"
#include "core/history.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/project_io.h"
#include "core/render3d.h"
#include "core/tools.h"
#include "core/update_check.h"
#include "gltex.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "platform/discord.h"
#include "platform/platform.h"

struct GLFWwindow;

namespace sk {

struct Settings {
    std::string language = "en";
    bool showWelcome = true;
    bool tutorialDone = false;
    bool checkUpdates = true;
    bool autoDownload = true;
    bool showGrid = true;
    bool showGuides = true;
    bool dualMode = false;
    bool roads = false;       // BetterUndo Roads (named branches); off by default
    bool mainView3D = true;   // the 3D model is the main editor, the 2D texture is secondary
    // guides in the 3D view
    bool grid3D = false, borders3D = false, centers3D = false, points3D = false;
    // extra guides in the 2D view (face borders + names = showGuides, pixel grid = showGrid)
    bool centers2D = false, points2D = false;
    bool userGuides = true;  // show the guides placed with the Guide tool
    bool discordPresence = true;  // show what I am editing on Discord (only if Discord is running)
    std::string discordClientId;  // optional override of the built-in Discord application id
    std::vector<std::string> recent;
    std::string lastDir;
    std::string lastExportDir;
    float uiScale = 0.0f;  // 0 = automatic
};

struct ToolSettings {
    int pencilSize = 1;
    float brushSize = 3.0f, brushHardness = 0.8f, brushOpacity = 1.0f;
    bool brushAA = true, snap = true;
    float eraserSize = 3.0f, eraserHardness = 1.0f;
    float lineSize = 1.0f;
    int bucketTolerance = 0;
    bool bucketContiguous = true, bucketSampleAll = false;
    int bucketLimit = (int)FillParams::BodyPart;
};

// A pasted / dropped image that is being positioned on the skin before it becomes a Part.
struct Floating {
    bool active = false;
    Image src;
    float x = 0, y = 0, w = 1, h = 1;  // destination rectangle in texels
    bool flipH = false, flipV = false, lockAspect = true, smooth = false;
    GLTex tex;
    bool texDirty = true;
    std::string label;
    int drag = 0;  // 0 none, 1 move, 2..5 corners
    ImVec2 dragStart, rectStart;
    float rectStartW = 0, rectStartH = 0;
};

// "Select the part you want" window shown when an image is pasted or dropped.
struct ImportDialog {
    bool open = false;
    Image img;
    GLTex tex;
    std::string name, path;
    float zoom = 1.0f;
    ImVec2 pan;
    bool fit = true;
    bool hasSel = false, dragging = false;
    ImVec2 a, b;  // selection corners in image pixels
};

// Reference picker: drop an image onto the color panel and pick a color from it.
struct ColorRefDialog {
    bool open = false;
    Image img;
    GLTex tex;
    float zoom = 1.0f;
    ImVec2 pan;
    bool fit = true;
};

struct NewDialog {
    bool open = false;
    int preset = 0;  // 0 Classic 64, 1 Bedrock 128, 2 Super HD 256, 3 Ultra HD 512, 4 Custom
    int customRes = 768;
    int model = 0;   // 0 classic (wide arms), 1 slim
    char name[96] = "My Skin";
};

struct ExportDialog {
    bool open = false;
    int tab = 0;
    int tabReq = -1;  // one-shot: tab to select when the dialog opens
    int singleSize = 64;
    std::vector<int> sizes = {64, 128, 256, 512};
    int customSize = 1024;
    bool smooth = true;
    char baseName[96] = "skin";
    std::string folder;
    std::vector<std::string> results;
    std::string message;
};

struct PresetDialog {
    bool open = false;
    char name[96] = "";
    int source = 0;  // 0 visible skin, 1 active part
    std::vector<IRect> rects;
    std::string what;
};

struct PresetEntry {
    std::string name, path;
};

struct ConfirmDialog {
    bool open = false;
    std::string title, message, yes, no;
    bool hasNo = true;
    std::function<void()> onYes, onNo;
};

struct ForkDialog {
    bool open = false;
    char name[96] = "";
    std::function<void()> retry;
};

// In-app file browser used where the OS has no native dialogs (e.g. Linux builds / tests).
struct FileBrowser {
    enum Mode { Open, Save, Folder };
    bool open = false;
    Mode mode = Open;
    std::string title, dir;
    char name[260] = "";
    std::vector<platform::FileFilter> filters;
    std::function<void(const std::string&)> onPick;
};

struct TutorialStep {
    const char* anchor;
    const char* title;
    const char* text;
};

struct UpdateState {
    std::atomic<int> phase{0};  // 0 idle, 1 checking, 2 available, 3 downloading, 4 ready, 5 error, 6 up to date
    std::mutex m;
    ReleaseInfo info;
    std::string error, downloaded;
    std::atomic<float> progress{0.0f};
    bool manual = false;
    bool dismissed = false;
    std::thread worker;
};

class App {
public:
    App();
    ~App();
    int run(int argc, char** argv);

private:
    // ---- startup / shutdown (app.cpp)
    bool initWindow();
    void initImGui();
    void applyStyle();
    void loadSettings();
    void saveSettings();
    void shutdown();
    void frame();
    float S(float v) const { return v * ui_; }

    // ---- document lifecycle (app.cpp)
    void newDocument(int res, bool slim, const std::string& name);
    void setDocument(std::unique_ptr<Document> d, const std::string& path);
    void openProjectFile(const std::string& path);
    void openSkinImageFile(const std::string& path);
    bool saveProjectTo(const std::string& path);
    void actionSave(bool saveAs);
    void actionOpen();
    void actionNew();
    void actionExport(bool multi);
    void confirmDiscard(std::function<void()> proceed);
    void addRecent(const std::string& path);
    std::string windowTitle() const;
    bool isModified() const { return hist_.head() != savedHead_ || forceModified_; }

    // ---- file dialogs (app.cpp)
    void askOpenFile(const std::string& title, const std::vector<platform::FileFilter>& f,
                     std::function<void(const std::string&)> cb);
    void askSaveFile(const std::string& title, const std::vector<platform::FileFilter>& f, const std::string& def,
                     std::function<void(const std::string&)> cb);
    void askFolder(const std::string& title, std::function<void(const std::string&)> cb);
    void drawFileBrowser();

    // ---- edit plumbing (app.cpp)
    bool ensureFork(std::function<void()> retry);
    bool commitEdit(HistAction a);
    void syncDocument();                 // composite dirty areas + refresh textures
    void viewChanged();                  // layer / part visibility or active layer changed
    void rebuildDisplayAll();
    void updateDisplay(const IRect& r);
    void rebuildMask();
    void doUndo();
    void doRedo();
    void goToNode(int node);
    void exitSolo();
    void notify(const std::string& msg, float seconds = 3.0f);
    void showInfo(const std::string& title, const std::string& msg);
    Color pickAt(int x, int y) const;
    void setPrimary(Color c, bool remember = false);
    void rememberColor(Color c);
    void editable(bool out[kBoxCount]) const;
    StrokeParams makeStrokeParams(Tool t, bool eraseMod) const;
    void applyShortcuts();
    void handleDrops();

    // ---- part / struct operations (app_ops.cpp)
    void opNewPart();
    void opDuplicatePart();
    void opDeletePart();
    void opMovePart(int dir);
    void opMergeDown();
    void opClearSelection();
    void opSelectionToPart(bool cut);
    void opCopy(bool cut);
    void opPaste();
    void opSelectAll();
    void buildDemo();
    void opLoadPreset(const PresetEntry& p);
    void opCreatePreset();
    void refreshPresets();
    std::string presetDir() const;
    void beginFloating(Image img, const std::string& label);
    void applyFloating();
    void cancelFloating();
    void withStruct(const std::string& label, const std::function<void()>& fn);
    void commitStructChange(const StructSnap& before, const std::string& label);
    void bucketAt(int x, int y);
    void toggleSolo(int kind, int idx);
    void importImage(Image img, const std::string& name, const std::string& path);
    void dropToImport(const std::string& path);
    void pasteFromClipboard();

    // ---- panels (app_panels.cpp)
    void drawMenuBar();
    void drawToolPanel();
    void drawOptionsBar();
    void drawStatusBar();
    void drawColorPanel(const ImVec2& pos, const ImVec2& size);
    void drawRightPanel(const ImVec2& pos, const ImVec2& size);
    void drawSkinLayers();
    void drawPartsPanel();
    void drawUpdateBanner();
    void drawToasts();
    int visRow(const char* label, const char* id, bool visible, bool active, bool soloed, float width);
    void drawToolIcon(ImDrawList* dl, Tool t, ImVec2 c, float s, ImU32 col);

    // ---- canvas (app_canvas.cpp)
    void drawCanvas(const ImVec2& pos, const ImVec2& size);
    void canvasInput(const ImVec2& origin, bool hovered);
    void fitView(const ImVec2& size);
    ImVec2 toTexel(const ImVec2& screen) const;
    void drawFloatingOverlay(ImDrawList* dl, const ImVec2& origin);
    void drawContextMenu();
    void beginStroke(float x, float y, Tool t, bool from3D);
    void updateStroke(float x, float y, bool jump);
    void endStroke();

    // ---- 3D view (app_view3d.cpp)
    void drawView3D(const ImVec2& pos, const ImVec2& size);
    void render3DNow(int w, int h, bool highQuality);
    void drawBrushFootprint3D(ImDrawList* dl, const ImVec2& pos, int pw, int ph, int tx, int ty, float fx, float fy, ImU32 col);
    void swapMainView();
    void drawFaceLine3D(ImDrawList* dl, const ImVec2& pos, int pw, int ph, int box, int face, bool vertical, float frac, ImU32 col, float width);
    void drawSelectionPreview3D();

    // ---- gradient + guide tools, selection in 3D (app_tools2.cpp)
    void updateGradient();
    void cancelGradient(bool restore = true);
    void commitGradient();
    void drawGradientWindow();
    void drawGradientBar(float width);
    void drawGradientAxis2D(ImDrawList* dl, const ImVec2& origin);
    void setGradientAxis(float x0, float y0, float x1, float y1, bool finish);
    void addGuide(int box, int face, bool vertical, float frac);
    void addGuidesAt(int box, int face, float lu, float lv);
    void removeGuideNear(int box, int face, float lu, float lv, float tolerance);
    float snapGuide(float u) const;
    void guideTemplate(int which);
    int hitGuide2D(const ImVec2& origin, const ImVec2& mouse) const;
    void drawGuides2D(ImDrawList* dl, const ImVec2& origin, bool hovered);
    void guideInput2D(const ImVec2& origin, bool hovered, const ImVec2& texel);
    std::string guideReadout(int box, int face, float lu, float lv) const;
    std::vector<RenderGuide> renderGuides() const;
    void buildSelectionMask();
    bool drawSwapButton(const ImVec2& pos, const ImVec2& size, bool bottom = false);

    // ---- dialogs (app_dialogs.cpp)
    void drawDialogs();
    void drawNewDialog();
    void drawExportDialog();
    void drawPresetDialogs();
    void drawImportDialog();
    void drawColorRefDialog();
    void drawWelcome();
    void drawPreferences();
    void drawAbout();
    void drawConfirm();
    void drawForkDialog();
    void drawInfo();
    void drawFloatingBar();
    void openColorRef(Image img);

    // ---- BetterUndo window (app_history.cpp)
    void drawHistoryWindow();

    // ---- tutorial (app_tutorial.cpp)
    void startTutorial();
    void drawTutorial();
    void setAnchor(const char* name, ImVec2 a, ImVec2 b);

    // ---- updates (app_update.cpp)
    void checkForUpdates(bool manual);
    void startDownload();
    void applyPendingUpdate(bool relaunch);

    // ---- Discord Rich Presence (app_discord.cpp)
    void updateDiscord();
    std::string discordId() const;

    // ---- state
    GLFWwindow* window_ = nullptr;
    float ui_ = 1.0f;
    Settings cfg_;
    ToolSettings ts_;
    bool quitRequested_ = false;
    bool forceQuit_ = false;
    std::string screenshotPath_;
    int screenshotFrames_ = 0;
    int frameCount_ = 0;
    std::vector<std::string> startupFiles_;

    std::unique_ptr<Document> doc_;
    History hist_;
    std::string filePath_;
    int savedHead_ = 0;
    bool forceModified_ = false;
    bool dualMode_ = false;
    std::string pendingFork_;

    // tools / colors
    Tool tool_ = Tool::Brush;
    Color primary_{0, 0, 0, 255}, secondary_{255, 255, 255, 255};
    std::vector<Color> recent_;
    float hsv_[3] = {0, 0, 0};
    char hexBuf_[16] = "#000000";
    bool hexSynced_ = false;
    ImRect colorPanelRect_;

    // canvas view
    GLTex texDisplay_, texMask_, texChecker_;
    Image displayImg_;
    bool viewInit_ = false;
    float zoom_ = 8.0f;
    ImVec2 pan_ = ImVec2(0, 0);
    ImVec2 canvasPos_, canvasSize_;
    bool canvasHovered_ = false;
    bool panning_ = false;
    ImVec2 hoverTexel_ = ImVec2(-1, -1);
    std::vector<IRect> sel_;
    bool selDragging_ = false;
    ImVec2 selStart_;
    bool selAdd_ = false;
    bool lassoActive_ = false;
    std::vector<std::pair<float, float>> lasso_;
    bool moveActive_ = false;
    Image moveBase_;
    ImVec2 moveStart_;
    int moveDx_ = 0, moveDy_ = 0;
    std::vector<IRect> moveSel_;
    std::unique_ptr<EditCapture> moveCap_;
    IRect moveLastDirty_;
    ImVec2 ctxTexel_;
    bool openContext_ = false;
    ImVec2 rmbDown_;
    bool rmbTracking_ = false;
    std::vector<PresetEntry> presets_;
    Image clipboard_;

    // strokes
    std::unique_ptr<Stroke> stroke_;
    std::unique_ptr<EditCapture> strokeCap_;
    Tool strokeTool_ = Tool::Brush;
    bool strokePending_ = false;
    bool strokeFrom3D_ = false;
    int stroke3DBox_ = -1, stroke3DFace_ = -1;
    Color strokeColor_;

    // gradient tool
    GradientParams grad_;
    bool gradInit_ = false, gradDirty_ = false, gradSession_ = false, gradCommitting_ = false, gradAxisDrag_ = false;
    Image gradBase_;
    std::unique_ptr<EditCapture> gradCap_;
    int gradPart_ = 0;
    std::vector<IRect> gradSel_;
    IRect gradLast_;
    int gradStop_ = 0, gradDragStop_ = -1;
    int gradAxisBox_ = -1, gradAxisFace_ = -1;
    ImVec2 mainViewPos_, mainViewSize_;

    // guide tool
    int guideDir_ = 0;       // 0 vertical, 1 horizontal, 2 both
    bool guideSym_ = true;   // vertical guides also appear mirrored around the face center
    int guideSnap_ = 2;      // 0 pixel edges, 1 pixel centers, 2 both
    int guideDrag_ = -1, guideDragPartner_ = -1;

    // selection made in the 3D view
    bool sel3dActive_ = false, sel3dMoved_ = false, sel3dAdd_ = false, selBgClick_ = false;
    int sel3dBox_ = -1, sel3dFace_ = -1;
    ImVec2 sel3dStart_, sel3dPress_;
    IRect sel3dPreview_;
    std::vector<IRect> lastSel3d_;
    std::vector<uint8_t> selMask_;
    bool selMaskOn_ = false;

    // 3D
    Camera cam_;
    Image img3d_;
    GLTex tex3d_;
    bool dirty3d_ = true;
    int last3dW_ = 0, last3dH_ = 0;
    bool orbit_ = false;
    bool pan3D_ = false;
    bool last3dHQ_ = false;
    ImVec2 lastCanvasSize_;
    bool paint3D_ = false;
    ImVec2 pos3d_, size3d_;
    Hit hover3d_;
    bool hover3dValid_ = false;

    // visibility / solo
    struct Solo {
        int layer = -1;
        bool layerSaved[2] = {true, true};
        int body = -1;
        bool bodySaved[kBodyPartCount] = {true, true, true, true, true, true};
        int part = 0;
        std::unordered_map<int, bool> partSaved;
    } solo_;
    int holdId_ = 0;
    double holdStart_ = 0;
    bool holdFired_ = false;
    int renamePart_ = 0;
    char renameBuf_[96] = "";
    bool renameFocus_ = false;
    StructSnap propBefore_;
    bool propEditing_ = false;

    // dialogs
    NewDialog newDlg_;
    ExportDialog exportDlg_;
    PresetDialog presetDlg_;
    ImportDialog importDlg_;
    ColorRefDialog colorRef_;
    ConfirmDialog confirm_;
    ForkDialog fork_;
    FileBrowser browser_;
    Floating float_;
    bool showWelcome_ = false, showPrefs_ = false, showAbout_ = false, showHistory_ = false, showPresetMgr_ = false;
    bool welcomeShownThisRun_ = false;
    GLTex logo_;
    bool logoTried_ = false;
    bool infoOpen_ = false;
    std::string infoTitle_, infoMsg_;
    int renameRoad_ = -1;
    bool renameRoadFocus_ = false;
    int lastHistHead_ = -1;
    char roadBuf_[96] = "";

    // toasts
    struct Toast {
        std::string text;
        double until;
    };
    std::vector<Toast> toasts_;

    // tutorial
    bool tutorialActive_ = false;
    int tutorialStep_ = 0;
    std::map<std::string, ImRect> anchors_;

    // pending drops (GLFW callback -> main loop)
    struct Drop {
        std::vector<std::string> paths;
        ImVec2 pos;
    };
    std::vector<Drop> drops_;
    friend void dropCallback(GLFWwindow*, int, const char**);
    friend void closeCallback(GLFWwindow*);

    std::unique_ptr<DiscordPresence> discord_;
    double discordNext_ = 0;
    int64_t docStartUnix_ = 0;
    UpdateState upd_;
    bool pendingStartDownload_ = false, pendingApply_ = false;
    double lastSaveToast_ = 0;
};

// ---- small helpers shared by the UI files ---------------------------------------------------
inline ImU32 col32(Color c) { return IM_COL32(c.r, c.g, c.b, c.a); }
inline ImVec4 colVec(Color c) { return ImVec4(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f); }

}  // namespace sk
