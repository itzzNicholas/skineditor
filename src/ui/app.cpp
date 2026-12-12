#include "app.h"

#include <ctime>

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

#ifndef SKINEDITOR_VERSION
#define SKINEDITOR_VERSION "0.0.0"
#endif

namespace fs = std::filesystem;

namespace sk {

// ---- GLFW callbacks -------------------------------------------------------------------------

void dropCallback(GLFWwindow* w, int count, const char** paths) {
    App* app = (App*)glfwGetWindowUserPointer(w);
    if (!app) return;
    App::Drop d;
    double mx = 0, my = 0;
    glfwGetCursorPos(w, &mx, &my);
    d.pos = ImVec2((float)mx, (float)my);
    for (int i = 0; i < count; i++) d.paths.push_back(paths[i]);
    app->drops_.push_back(std::move(d));
}

void closeCallback(GLFWwindow* w) {
    App* app = (App*)glfwGetWindowUserPointer(w);
    if (!app || app->forceQuit_) return;
    if (app->isModified()) {
        glfwSetWindowShouldClose(w, GLFW_FALSE);
        app->quitRequested_ = true;
    }
}

App::App() {}

App::~App() {
    if (upd_.worker.joinable()) upd_.worker.join();
}

std::string App::presetDir() const { return (fs::u8path(platform::dataDir()) / "presets").u8string(); }

// ---- Startup -------------------------------------------------------------------------------

void App::loadSettings() {
    std::ifstream f(fs::u8path(platform::dataDir()) / "settings.json", std::ios::binary);
    if (!f) return;
    std::string txt((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    bool ok = false;
    Json j = Json::parse(txt, &ok);
    if (!ok) return;
    cfg_.language = j.str("language", "en");
    cfg_.showWelcome = j.boolean("showWelcome", true);
    cfg_.tutorialDone = j.boolean("tutorialDone", false);
    cfg_.checkUpdates = j.boolean("checkUpdates", true);
    cfg_.autoDownload = j.boolean("autoDownload", true);
    cfg_.showGrid = j.boolean("showGrid", true);
    cfg_.showGuides = j.boolean("showGuides", true);
    cfg_.dualMode = j.boolean("dualMode", false);
    cfg_.roads = j.boolean("roads", false);
    cfg_.userGuides = j.boolean("userGuides", true);
    cfg_.discordPresence = j.boolean("discordPresence", true);
    cfg_.discordClientId = j.str("discordClientId", "");
    cfg_.mainView3D = j.boolean("mainView3D", true);
    cfg_.grid3D = j.boolean("grid3D", false);
    cfg_.borders3D = j.boolean("borders3D", false);
    cfg_.centers3D = j.boolean("centers3D", false);
    cfg_.points3D = j.boolean("points3D", false);
    cfg_.centers2D = j.boolean("centers2D", false);
    cfg_.points2D = j.boolean("points2D", false);
    cfg_.lastDir = j.str("lastDir");
    cfg_.lastExportDir = j.str("lastExportDir");
    cfg_.uiScale = (float)j.num("uiScale", 0.0);
    for (auto& r : j["recent"].items())
        if (r.isString()) cfg_.recent.push_back(r.asString());
    const Json& t = j["tools"];
    ts_.pencilSize = t.integer("pencilSize", ts_.pencilSize);
    ts_.brushSize = (float)t.num("brushSize", ts_.brushSize);
    ts_.brushHardness = (float)t.num("brushHardness", ts_.brushHardness);
    ts_.brushOpacity = (float)t.num("brushOpacity", ts_.brushOpacity);
    ts_.brushAA = t.boolean("brushAA", ts_.brushAA);
    ts_.snap = t.boolean("snap", ts_.snap);
    ts_.eraserSize = (float)t.num("eraserSize", ts_.eraserSize);
    ts_.eraserHardness = (float)t.num("eraserHardness", ts_.eraserHardness);
    ts_.lineSize = (float)t.num("lineSize", ts_.lineSize);
    ts_.bucketTolerance = t.integer("bucketTolerance", ts_.bucketTolerance);
    ts_.bucketContiguous = t.boolean("bucketContiguous", ts_.bucketContiguous);
    ts_.bucketSampleAll = t.boolean("bucketSampleAll", ts_.bucketSampleAll);
    ts_.bucketLimit = t.integer("bucketLimit", ts_.bucketLimit);
}

void App::saveSettings() {
    Json j = Json::object();
    j.set("language", cfg_.language);
    j.set("showWelcome", cfg_.showWelcome);
    j.set("tutorialDone", cfg_.tutorialDone);
    j.set("checkUpdates", cfg_.checkUpdates);
    j.set("autoDownload", cfg_.autoDownload);
    j.set("showGrid", cfg_.showGrid);
    j.set("showGuides", cfg_.showGuides);
    j.set("dualMode", cfg_.dualMode);
    j.set("roads", cfg_.roads);
    j.set("userGuides", cfg_.userGuides);
    j.set("discordPresence", cfg_.discordPresence);
    j.set("discordClientId", cfg_.discordClientId);
    j.set("mainView3D", cfg_.mainView3D);
    j.set("grid3D", cfg_.grid3D);
    j.set("borders3D", cfg_.borders3D);
    j.set("centers3D", cfg_.centers3D);
    j.set("points3D", cfg_.points3D);
    j.set("centers2D", cfg_.centers2D);
    j.set("points2D", cfg_.points2D);
    j.set("lastDir", cfg_.lastDir);
    j.set("lastExportDir", cfg_.lastExportDir);
    j.set("uiScale", (double)cfg_.uiScale);
    Json rec = Json::array();
    for (auto& r : cfg_.recent) rec.push(r);
    j.set("recent", rec);
    Json t = Json::object();
    t.set("pencilSize", ts_.pencilSize);
    t.set("brushSize", (double)ts_.brushSize);
    t.set("brushHardness", (double)ts_.brushHardness);
    t.set("brushOpacity", (double)ts_.brushOpacity);
    t.set("brushAA", ts_.brushAA);
    t.set("snap", ts_.snap);
    t.set("eraserSize", (double)ts_.eraserSize);
    t.set("eraserHardness", (double)ts_.eraserHardness);
    t.set("lineSize", (double)ts_.lineSize);
    t.set("bucketTolerance", ts_.bucketTolerance);
    t.set("bucketContiguous", ts_.bucketContiguous);
    t.set("bucketSampleAll", ts_.bucketSampleAll);
    t.set("bucketLimit", ts_.bucketLimit);
    j.set("tools", t);
    std::error_code ec;
    fs::path dir = fs::u8path(platform::dataDir());
    fs::create_directories(dir, ec);
    std::ofstream f(dir / "settings.json", std::ios::binary | std::ios::trunc);
    if (f) f << j.dump(true);
}

bool App::initWindow() {
    if (!glfwInit()) return false;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    float sx = 1, sy = 1;
    if (GLFWmonitor* mon = glfwGetPrimaryMonitor()) glfwGetMonitorContentScale(mon, &sx, &sy);
    ui_ = cfg_.uiScale > 0.5f ? cfg_.uiScale : std::max(1.0f, std::min(3.0f, sx));
    int w = (int)(1600 * std::min(ui_, 1.4f)), h = (int)(920 * std::min(ui_, 1.4f));
    if (const GLFWvidmode* vm = glfwGetVideoMode(glfwGetPrimaryMonitor())) {
        w = std::min(w, vm->width - 40);
        h = std::min(h, vm->height - 80);
    }
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_FALSE);
    window_ = glfwCreateWindow(w, h, "SkinEditor", nullptr, nullptr);
    if (!window_) return false;
    glfwSetWindowUserPointer(window_, this);
    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);
    glfwSetDropCallback(window_, dropCallback);
    glfwSetWindowCloseCallback(window_, closeCallback);
    glfwSetWindowSizeLimits(window_, 1000, 640, GLFW_DONT_CARE, GLFW_DONT_CARE);
    return true;
}

static const char* findFont() {
    static const char* candidates[] = {
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
    };
    for (const char* c : candidates) {
        std::error_code ec;
        if (fs::exists(fs::path(c), ec)) return c;
    }
    return nullptr;
}

void App::initImGui() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 130");
    float px = 15.0f * ui_;
    if (const char* f = findFont()) {
        io.Fonts->AddFontFromFileTTF(f, px, nullptr, io.Fonts->GetGlyphRangesDefault());
    } else {
        ImFontConfig fc;
        fc.SizePixels = px;
        io.Fonts->AddFontDefault(&fc);
    }
    applyStyle();
}

void App::applyStyle() {
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st = ImGuiStyle();
    ImGui::StyleColorsDark();
    st.WindowRounding = 6;
    st.ChildRounding = 5;
    st.FrameRounding = 5;
    st.PopupRounding = 6;
    st.GrabRounding = 4;
    st.TabRounding = 5;
    st.ScrollbarRounding = 6;
    st.WindowBorderSize = 1;
    st.FrameBorderSize = 0;
    st.WindowPadding = ImVec2(10, 8);
    st.FramePadding = ImVec2(8, 5);
    st.ItemSpacing = ImVec2(8, 6);
    st.ScrollbarSize = 12;
    st.ScaleAllSizes(ui_);
    ImVec4* c = st.Colors;
    const ImVec4 accent(0.27f, 0.78f, 0.55f, 1.0f);
    const ImVec4 accentHi(0.36f, 0.88f, 0.64f, 1.0f);
    const ImVec4 accentLo(0.20f, 0.55f, 0.40f, 1.0f);
    c[ImGuiCol_WindowBg] = ImVec4(0.105f, 0.115f, 0.140f, 1.0f);
    c[ImGuiCol_ChildBg] = ImVec4(0.085f, 0.092f, 0.112f, 1.0f);
    c[ImGuiCol_PopupBg] = ImVec4(0.12f, 0.13f, 0.16f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.22f, 0.24f, 0.29f, 1.0f);
    c[ImGuiCol_FrameBg] = ImVec4(0.16f, 0.175f, 0.21f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.21f, 0.23f, 0.28f, 1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.25f, 0.28f, 0.34f, 1.0f);
    c[ImGuiCol_TitleBg] = ImVec4(0.09f, 0.10f, 0.12f, 1.0f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.12f, 0.14f, 0.17f, 1.0f);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.08f, 0.088f, 0.108f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.19f, 0.21f, 0.26f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.26f, 0.29f, 0.36f, 1.0f);
    c[ImGuiCol_ButtonActive] = accentLo;
    c[ImGuiCol_Header] = ImVec4(0.18f, 0.28f, 0.25f, 1.0f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.22f, 0.36f, 0.31f, 1.0f);
    c[ImGuiCol_HeaderActive] = accentLo;
    c[ImGuiCol_CheckMark] = accent;
    c[ImGuiCol_SliderGrab] = accent;
    c[ImGuiCol_SliderGrabActive] = accentHi;
    c[ImGuiCol_Tab] = ImVec4(0.14f, 0.16f, 0.20f, 1.0f);
    c[ImGuiCol_TabHovered] = accentLo;
    c[ImGuiCol_TabSelected] = ImVec4(0.20f, 0.42f, 0.33f, 1.0f);
    c[ImGuiCol_Separator] = ImVec4(0.22f, 0.24f, 0.29f, 1.0f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(0.27f, 0.78f, 0.55f, 0.35f);
    c[ImGuiCol_ResizeGrip] = ImVec4(0.27f, 0.78f, 0.55f, 0.25f);
    c[ImGuiCol_Text] = ImVec4(0.90f, 0.92f, 0.95f, 1.0f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.54f, 0.60f, 1.0f);
}

// ---- Main loop -----------------------------------------------------------------------------

int App::run(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--screenshot" && i + 1 < argc) screenshotPath_ = argv[++i];
        else if (a == "--frames" && i + 1 < argc) screenshotFrames_ = std::atoi(argv[++i]);
        else if (a == "--scale" && i + 1 < argc) cfg_.uiScale = (float)std::atof(argv[++i]);
        else if (a.size() > 0 && a[0] != '-') startupFiles_.push_back(a);
    }
    bool demo = false, optWelcome = false, optTour = false, optIt = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--demo") demo = true;
        else if (a == "--welcome") optWelcome = true;
        else if (a == "--tour") optTour = true;
        else if (a == "--italian") optIt = true;
    }
    float forcedScale = cfg_.uiScale;
    loadSettings();
    if (forcedScale > 0.0f) cfg_.uiScale = forcedScale;
    if (!screenshotPath_.empty()) {
        // deterministic captures: never touch the user's real settings
        cfg_.showWelcome = optWelcome;
        cfg_.tutorialDone = !optTour;
        cfg_.checkUpdates = false;
        if (optIt) cfg_.language = "it";
    }
    setLanguage(langFromCode(cfg_.language));
    if (!initWindow()) {
        std::fprintf(stderr, "Could not create the window (OpenGL 3.0 required).\n");
        return 1;
    }
    initImGui();
    newDocument(64, false, "My Skin");
    refreshPresets();
    for (auto& f : startupFiles_) {
        std::string ext = fs::u8path(f).extension().string();
        for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
        if (ext == kProjectExt) openProjectFile(f);
        else openSkinImageFile(f);
    }
    dualMode_ = cfg_.dualMode;
    if (demo) buildDemo();
    if (cfg_.showWelcome) showWelcome_ = true;
    else if (!cfg_.tutorialDone) startTutorial();
    if (cfg_.checkUpdates) checkForUpdates(false);
    if (screenshotPath_.empty()) discord_ = std::make_unique<DiscordPresence>();

    while (!glfwWindowShouldClose(window_)) {
        glfwPollEvents();
        frame();
        if (!screenshotPath_.empty() && ++frameCount_ >= std::max(screenshotFrames_, 3)) {
            int w, h;
            glfwGetFramebufferSize(window_, &w, &h);
            Image img(w, h);
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, img.px.data());
            Image flipped(w, h);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++) {
                    Color c = img.at(x, h - 1 - y);
                    c.a = 255;
                    flipped.at(x, y) = c;
                }
            savePNG(screenshotPath_, flipped);
            break;
        }
        if (quitRequested_ && !isModified()) {
            forceQuit_ = true;
            glfwSetWindowShouldClose(window_, GLFW_TRUE);
        }
    }
    shutdown();
    return 0;
}

void App::shutdown() {
    cfg_.dualMode = dualMode_;
    if (screenshotPath_.empty()) saveSettings();
    applyPendingUpdate(false);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window_);
    glfwTerminate();
}

void App::frame() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    anchors_.clear();

    handleDrops();
    applyShortcuts();
    syncDocument();
    updateGradient();
    updateDiscord();

    drawMenuBar();

    ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 wp = vp->WorkPos, ws = vp->WorkSize;
    const float statusH = S(30), optH = S(44);
    const float leftW = S(292), rightW = std::min(S(410), ws.x * 0.30f);
    const float bodyH = ws.y - statusH;

    // left column: tools + colors
    const float toolsH = S(254);
    {
        ImGui::SetNextWindowPos(wp);
        ImGui::SetNextWindowSize(ImVec2(leftW, toolsH));
        ImGuiWindowFlags fl = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                              ImGuiWindowFlags_NoBringToFrontOnFocus;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
        ImGui::Begin("##tools", nullptr, fl);
        drawToolPanel();
        ImGui::End();
        ImGui::PopStyleVar();
    }
    drawColorPanel(ImVec2(wp.x, wp.y + toolsH), ImVec2(leftW, bodyH - toolsH));

    // center: options bar + canvas
    {
        ImVec2 pos(wp.x + leftW, wp.y);
        ImGui::SetNextWindowPos(pos);
        ImGui::SetNextWindowSize(ImVec2(ws.x - leftW - rightW, optH));
        ImGuiWindowFlags fl = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                              ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
        ImGui::Begin("##options", nullptr, fl);
        drawOptionsBar();
        ImGui::End();
        ImGui::PopStyleVar();
        setAnchor("options", pos, ImVec2(pos.x + ws.x - leftW - rightW, pos.y + optH));
    }
    // The big view (3D model by default) in the middle, the other one as a small view on top of the right column.
    const ImVec2 mainPos(wp.x + leftW, wp.y + optH), mainSize(ws.x - leftW - rightW, bodyH - optH);
    mainViewPos_ = mainPos;
    mainViewSize_ = mainSize;
    const float miniH = std::min(rightW, bodyH * 0.44f);
    const ImVec2 miniPos(wp.x + ws.x - rightW, wp.y), miniSize(rightW, miniH);
    if (cfg_.mainView3D) {
        drawView3D(mainPos, mainSize);
        drawCanvas(miniPos, miniSize);
    } else {
        drawCanvas(mainPos, mainSize);
        drawView3D(miniPos, miniSize);
    }
    drawRightPanel(ImVec2(wp.x + ws.x - rightW, wp.y + miniH), ImVec2(rightW, bodyH - miniH));
    {
        ImGui::SetNextWindowPos(ImVec2(wp.x, wp.y + bodyH));
        ImGui::SetNextWindowSize(ImVec2(ws.x, statusH));
        ImGuiWindowFlags fl = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                              ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(10), S(4)));
        ImGui::Begin("##status", nullptr, fl);
        drawStatusBar();
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    drawHistoryWindow();
    drawGradientWindow();
    drawDialogs();
    drawUpdateBanner();
    drawToasts();
    drawTutorial();

    {
        std::string t = windowTitle();
        static std::string last;
        if (t != last) {
            glfwSetWindowTitle(window_, t.c_str());
            last = t;
        }
    }

    ImGui::Render();
    int dw, dh;
    glfwGetFramebufferSize(window_, &dw, &dh);
    glViewport(0, 0, dw, dh);
    glClearColor(0.06f, 0.065f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window_);
}

// ---- Window title / recents ------------------------------------------------------------------

std::string App::windowTitle() const {
    std::string n = doc_ ? doc_->name : "SkinEditor";
    return std::string(isModified() ? "*" : "") + n + " - SkinEditor " + SKINEDITOR_VERSION;
}

void App::addRecent(const std::string& path) {
    cfg_.recent.erase(std::remove(cfg_.recent.begin(), cfg_.recent.end(), path), cfg_.recent.end());
    cfg_.recent.insert(cfg_.recent.begin(), path);
    if (cfg_.recent.size() > 8) cfg_.recent.resize(8);
}

// ---- Document lifecycle ------------------------------------------------------------------------

void App::newDocument(int res, bool slim, const std::string& name) {
    auto d = std::make_unique<Document>(res, slim);
    d->name = name;
    setDocument(std::move(d), "");
}

void App::setDocument(std::unique_ptr<Document> d, const std::string& path) {
    cancelFloating();
    stroke_.reset();
    strokeCap_.reset();
    moveActive_ = false;
    cancelGradient(false);
    sel3dActive_ = false;
    docStartUnix_ = (int64_t)std::time(nullptr);
    doc_ = std::move(d);
    hist_.reset();
    filePath_ = path;
    savedHead_ = 0;
    forceModified_ = false;
    pendingFork_.clear();
    sel_.clear();
    solo_ = Solo();
    renamePart_ = 0;
    const int r = doc_->res();
    texDisplay_.create(r, r);
    texMask_.create(r, r);
    displayImg_ = Image(r, r);
    viewInit_ = false;
    dirty3d_ = true;
    doc_->recompositeAll();
    doc_->takeFlushed();
    rebuildDisplayAll();
    rebuildMask();
    ts_.brushSize = std::min(ts_.brushSize, (float)r);
}

void App::openProjectFile(const std::string& path) {
    std::unique_ptr<Document> d;
    History h;
    std::string err;
    if (!loadProject(path, d, h, &err)) {
        showInfo(tr("Could not open file"), err.empty() ? std::string(tr("Unknown error.")) : err);
        return;
    }
    setDocument(std::move(d), path);
    hist_ = std::move(h);
    savedHead_ = hist_.head();
    if (doc_->name.empty()) doc_->name = fs::u8path(path).stem().u8string();
    addRecent(path);
    cfg_.lastDir = fs::u8path(path).parent_path().u8string();
    notify(std::string(tr("Opened ")) + fs::u8path(path).filename().u8string());
}

void App::openSkinImageFile(const std::string& path) {
    Image img;
    if (!loadImageFile(path, img)) {
        showInfo(tr("Could not open image"), tr("This file is not a readable image."));
        return;
    }
    std::string note;
    auto d = Document::fromSkinImage(img, fs::u8path(path).stem().u8string(), &note);
    setDocument(std::move(d), "");
    forceModified_ = true;
    if (!note.empty()) showInfo(tr("Skin imported"), tr(note.c_str()));
}

bool App::saveProjectTo(const std::string& path) {
    exitSolo();
    std::string err;
    std::string p = path;
    if (fs::u8path(p).extension() != kProjectExt) p += kProjectExt;
    if (!saveProject(p, *doc_, hist_, SKINEDITOR_VERSION, &err)) {
        showInfo(tr("Could not save"), err);
        return false;
    }
    filePath_ = p;
    savedHead_ = hist_.head();
    forceModified_ = false;
    doc_->name = fs::u8path(p).stem().u8string();
    addRecent(p);
    cfg_.lastDir = fs::u8path(p).parent_path().u8string();
    notify(tr("Project saved"));
    return true;
}

void App::actionSave(bool saveAs) {
    if (!saveAs && !filePath_.empty()) {
        saveProjectTo(filePath_);
        return;
    }
    std::string def = sanitizeFileName(doc_->name) + kProjectExt;
    askSaveFile(tr("Save project"), {{"SkinEditor project", "*.skineditor"}}, def, [this](const std::string& p) { saveProjectTo(p); });
}

void App::actionOpen() {
    confirmDiscard([this] {
        askOpenFile(tr("Open"),
                    {{"SkinEditor project / skin image", "*.skineditor;*.png"}, {"SkinEditor project", "*.skineditor"}, {"PNG image", "*.png"}},
                    [this](const std::string& p) {
                        std::string ext = fs::u8path(p).extension().string();
                        for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
                        if (ext == kProjectExt) openProjectFile(p);
                        else openSkinImageFile(p);
                    });
    });
}

void App::actionNew() {
    confirmDiscard([this] {
        newDlg_.open = true;
    });
}

void App::actionExport(bool multi) {
    exitSolo();
    exportDlg_.open = true;
    exportDlg_.tab = multi ? 1 : 0;
    exportDlg_.tabReq = exportDlg_.tab;
    exportDlg_.singleSize = doc_->res();
    exportDlg_.results.clear();
    exportDlg_.message.clear();
    std::string base = sanitizeFileName(doc_->name);
    std::snprintf(exportDlg_.baseName, sizeof exportDlg_.baseName, "%s", base.c_str());
    if (exportDlg_.folder.empty()) exportDlg_.folder = cfg_.lastExportDir.empty() ? platform::documentsDir() : cfg_.lastExportDir;
}

void App::confirmDiscard(std::function<void()> proceed) {
    if (!isModified()) {
        proceed();
        return;
    }
    confirm_.open = true;
    confirm_.title = tr("Unsaved changes");
    confirm_.message = tr("Do you want to save your changes before continuing?");
    confirm_.yes = tr("Save");
    confirm_.no = tr("Don't save");
    confirm_.hasNo = true;
    confirm_.onYes = [this, proceed] {
        if (!filePath_.empty()) {
            if (saveProjectTo(filePath_)) proceed();
        } else {
            std::string def = sanitizeFileName(doc_->name) + kProjectExt;
            askSaveFile(tr("Save project"), {{"SkinEditor project", "*.skineditor"}}, def, [this, proceed](const std::string& p) {
                if (saveProjectTo(p)) proceed();
            });
        }
    };
    confirm_.onNo = proceed;
}

// ---- File dialogs ----------------------------------------------------------------------------

static void* nativeHandle(GLFWwindow* w) {
#ifdef _WIN32
    return (void*)glfwGetWin32Window(w);
#else
    (void)w;
    return nullptr;
#endif
}

void App::askOpenFile(const std::string& title, const std::vector<platform::FileFilter>& f,
                      std::function<void(const std::string&)> cb) {
    if (platform::nativeDialogs()) {
        std::string p;
        if (platform::openFileDialog(nativeHandle(window_), title, f, p)) cb(p);
        return;
    }
    browser_ = FileBrowser();
    browser_.open = true;
    browser_.mode = FileBrowser::Open;
    browser_.title = title;
    browser_.filters = f;
    browser_.dir = cfg_.lastDir.empty() ? platform::documentsDir() : cfg_.lastDir;
    browser_.onPick = std::move(cb);
}

void App::askSaveFile(const std::string& title, const std::vector<platform::FileFilter>& f, const std::string& def,
                      std::function<void(const std::string&)> cb) {
    if (platform::nativeDialogs()) {
        std::string p;
        if (platform::saveFileDialog(nativeHandle(window_), title, f, def, p)) cb(p);
        return;
    }
    browser_ = FileBrowser();
    browser_.open = true;
    browser_.mode = FileBrowser::Save;
    browser_.title = title;
    browser_.filters = f;
    browser_.dir = cfg_.lastDir.empty() ? platform::documentsDir() : cfg_.lastDir;
    std::snprintf(browser_.name, sizeof browser_.name, "%s", def.c_str());
    browser_.onPick = std::move(cb);
}

void App::askFolder(const std::string& title, std::function<void(const std::string&)> cb) {
    if (platform::nativeDialogs()) {
        std::string p;
        if (platform::pickFolderDialog(nativeHandle(window_), title, p)) cb(p);
        return;
    }
    browser_ = FileBrowser();
    browser_.open = true;
    browser_.mode = FileBrowser::Folder;
    browser_.title = title;
    browser_.dir = cfg_.lastExportDir.empty() ? platform::documentsDir() : cfg_.lastExportDir;
    browser_.onPick = std::move(cb);
}

void App::drawFileBrowser() {
    if (!browser_.open) return;
    ImGui::OpenPopup("###filebrowser");
    ImGui::SetNextWindowSize(ImVec2(S(640), S(460)), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    bool open = true;
    std::string title = browser_.title + "###filebrowser";
    if (!ImGui::BeginPopupModal(title.c_str(), &open)) {
        if (!open) browser_.open = false;
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive()) {
        browser_.open = false;
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    fs::path dir = fs::u8path(browser_.dir);
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) dir = fs::u8path(platform::documentsDir());
    char dbuf[1024];
    std::snprintf(dbuf, sizeof dbuf, "%s", dir.u8string().c_str());
    ImGui::SetNextItemWidth(-S(70));
    if (ImGui::InputText("##dir", dbuf, sizeof dbuf, ImGuiInputTextFlags_EnterReturnsTrue)) {
        if (fs::is_directory(fs::u8path(dbuf), ec)) browser_.dir = dbuf;
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("Up"))) {
        browser_.dir = dir.parent_path().u8string();
        if (browser_.dir.empty()) browser_.dir = "/";
    }
    ImGui::BeginChild("##files", ImVec2(0, -S(70)), true);
    std::vector<fs::directory_entry> entries;
    for (auto& e : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) entries.push_back(e);
    std::sort(entries.begin(), entries.end(), [](const fs::directory_entry& a, const fs::directory_entry& b) {
        std::error_code e1;
        bool da = a.is_directory(e1), db = b.is_directory(e1);
        if (da != db) return da;
        return a.path().filename() < b.path().filename();
    });
    auto matches = [&](const fs::path& p) {
        if (browser_.filters.empty()) return true;
        std::string ext = p.extension().string();
        for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
        for (auto& f : browser_.filters)
            if (f.pattern.find("*" + ext) != std::string::npos) return true;
        return false;
    };
    for (auto& e : entries) {
        std::string name = e.path().filename().u8string();
        if (!name.empty() && name[0] == '.') continue;
        std::error_code e1;
        bool isDir = e.is_directory(e1);
        if (!isDir && (browser_.mode == FileBrowser::Folder || !matches(e.path()))) continue;
        std::string label = (isDir ? "[dir] " : "      ") + name;
        if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick)) {
            if (isDir) {
                if (ImGui::IsMouseDoubleClicked(0)) browser_.dir = e.path().u8string();
            } else {
                std::snprintf(browser_.name, sizeof browser_.name, "%s", name.c_str());
                if (ImGui::IsMouseDoubleClicked(0) && browser_.mode == FileBrowser::Open) {
                    auto cb = browser_.onPick;
                    std::string p = e.path().u8string();
                    cfg_.lastDir = dir.u8string();
                    browser_.open = false;
                    ImGui::CloseCurrentPopup();
                    ImGui::EndChild();
                    ImGui::EndPopup();
                    if (cb) cb(p);
                    return;
                }
            }
        }
    }
    ImGui::EndChild();
    if (browser_.mode != FileBrowser::Folder) {
        ImGui::SetNextItemWidth(-S(180));
        ImGui::InputText("##fname", browser_.name, sizeof browser_.name);
        ImGui::SameLine();
    }
    const char* okLabel = browser_.mode == FileBrowser::Save ? tr("Save") : (browser_.mode == FileBrowser::Open ? tr("Open") : tr("Choose this folder"));
    if (ImGui::Button(okLabel)) {
        std::string res;
        if (browser_.mode == FileBrowser::Folder) res = dir.u8string();
        else if (browser_.name[0]) res = (dir / fs::u8path(browser_.name)).u8string();
        if (!res.empty()) {
            auto cb = browser_.onPick;
            cfg_.lastDir = dir.u8string();
            browser_.open = false;
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            if (cb) cb(res);
            return;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("Cancel"))) {
        browser_.open = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// ---- Edit plumbing ------------------------------------------------------------------------------

bool App::ensureFork(std::function<void()> retry) {
    if (gradSession_ && !gradCommitting_) cancelGradient();  // any other edit discards the gradient preview
    if (!hist_.needsFork()) {
        pendingFork_.clear();
        return true;
    }
    if (!pendingFork_.empty()) return true;
    if (!cfg_.roads) {
        // Roads are switched off: keep the old future safe on a silently created Road.
        pendingFork_ = "Auto " + std::to_string(hist_.branches().size());
        return true;
    }
    fork_.open = true;
    fork_.name[0] = 0;
    fork_.retry = std::move(retry);
    return false;
}

bool App::commitEdit(HistAction a) {
    if (a.empty()) return true;
    bool ok = hist_.commit(a, pendingFork_);
    if (!ok) ok = hist_.commit(a, "Road " + std::to_string(hist_.branches().size() + 1));
    pendingFork_.clear();
    return ok;
}

void App::updateDisplay(const IRect& rr) {
    IRect r = rr.intersect(IRect(0, 0, doc_->res(), doc_->res()));
    if (r.empty()) return;
    const SkinMap& m = doc_->map();
    const Image& comp = doc_->composite();
    bool vis[kBoxCount];
    doc_->visibleBoxes(vis);
    const int res = doc_->res();
    for (int y = r.y; y < r.bottom(); y++)
        for (int x = r.x; x < r.right(); x++) {
            int b = m.boxes()[(size_t)y * res + x];
            displayImg_.at(x, y) = (b < 0 || vis[b]) ? comp.at(x, y) : Color();
        }
    texDisplay_.uploadRect(displayImg_, r);
}

void App::rebuildDisplayAll() { updateDisplay(IRect(0, 0, doc_->res(), doc_->res())); }

void App::rebuildMask() {
    const int res = doc_->res();
    const SkinMap& m = doc_->map();
    bool vis[kBoxCount], ed[kBoxCount];
    doc_->visibleBoxes(vis);
    doc_->editableBoxes(ed);
    Image mask(res, res);
    for (int y = 0; y < res; y++)
        for (int x = 0; x < res; x++) {
            int b = m.boxes()[(size_t)y * res + x];
            Color c;
            if (b < 0) c = Color(0, 0, 0, 120);
            else if (!vis[b]) c = Color(0, 0, 0, 175);
            else if (!ed[b]) c = Color(0, 0, 0, 80);
            mask.at(x, y) = c;
        }
    texMask_.upload(mask);
}

void App::syncDocument() {
    doc_->flush();
    IRect r = doc_->takeFlushed();
    if (!r.empty()) {
        updateDisplay(r);
        dirty3d_ = true;
    }
}

void App::viewChanged() {
    rebuildDisplayAll();
    rebuildMask();
    dirty3d_ = true;
}

void App::doUndo() {
    if (stroke_ || moveActive_) return;
    cancelGradient();
    if (hist_.undo(*doc_)) {
        pendingFork_.clear();
        syncDocument();
        viewChanged();
    }
}

void App::doRedo() {
    if (stroke_ || moveActive_) return;
    cancelGradient();
    if (hist_.redo(*doc_)) {
        pendingFork_.clear();
        syncDocument();
        viewChanged();
    }
}

void App::goToNode(int node) {
    if (stroke_ || moveActive_) return;
    cancelGradient();
    if (hist_.goTo(*doc_, node)) {
        pendingFork_.clear();
        syncDocument();
        viewChanged();
    }
}

void App::exitSolo() {
    if (solo_.layer >= 0) {
        for (int i = 0; i < 2; i++) doc_->view.layerVisible[i] = solo_.layerSaved[i];
        solo_.layer = -1;
    }
    if (solo_.body >= 0) {
        for (int i = 0; i < kBodyPartCount; i++) doc_->view.bodyVisible[i] = solo_.bodySaved[i];
        solo_.body = -1;
    }
    if (solo_.part) {
        for (auto& p : doc_->parts) {
            auto it = solo_.partSaved.find(p.id);
            if (it != solo_.partSaved.end()) p.visible = it->second;
        }
        solo_.part = 0;
        solo_.partSaved.clear();
        doc_->markAllDirty();
    }
    viewChanged();
}

void App::notify(const std::string& msg, float seconds) {
    toasts_.push_back({msg, ImGui::GetTime() + seconds});
}

void App::showInfo(const std::string& title, const std::string& msg) {
    infoOpen_ = true;
    infoTitle_ = title;
    infoMsg_ = msg;
}

Color App::pickAt(int x, int y) const {
    if (!doc_->composite().inside(x, y)) return Color(0, 0, 0, 0);
    return doc_->composite().at(x, y);
}

void App::setPrimary(Color c, bool remember) {
    primary_ = c;
    if (remember) rememberColor(c);
}

void App::rememberColor(Color c) {
    if (c.a == 0) return;
    auto it = std::find(recent_.begin(), recent_.end(), c);
    if (it != recent_.end()) recent_.erase(it);
    recent_.insert(recent_.begin(), c);
    if (recent_.size() > 24) recent_.resize(24);
}

void App::editable(bool out[kBoxCount]) const { doc_->editableBoxes(out); }

StrokeParams App::makeStrokeParams(Tool t, bool eraseMod) const {
    StrokeParams p;
    p.tool = t;
    p.color = primary_;
    p.dual = dualMode_;
    p.snap = ts_.snap;
    p.opacity = 1.0f;
    switch (t) {
        case Tool::Pencil:
            p.size = (float)ts_.pencilSize;
            p.hardness = 1.0f;
            p.aa = false;
            p.erase = eraseMod;
            if (eraseMod) {
                p.size = std::max(1.0f, (float)ts_.pencilSize);
                p.aa = false;
            }
            break;
        case Tool::Brush:
            p.size = ts_.brushSize;
            p.hardness = ts_.brushHardness;
            p.opacity = ts_.brushOpacity;
            p.aa = ts_.brushAA;
            p.erase = eraseMod;
            break;
        case Tool::Eraser:
            p.size = ts_.eraserSize;
            p.hardness = ts_.eraserHardness;
            p.aa = ts_.brushAA;
            p.erase = true;
            break;
        case Tool::Line:
            p.size = ts_.lineSize;
            p.hardness = 1.0f;
            p.aa = ts_.lineSize > 1.0f && ts_.brushAA;
            p.erase = eraseMod;
            break;
        default: break;
    }
    return p;
}

// ---- Shortcuts / drops -----------------------------------------------------------------------------

void App::applyShortcuts() {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) return;
    const bool ctrl = io.KeyCtrl, shift = io.KeyShift, alt = io.KeyAlt;
    auto pressed = [&](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
    if (ctrl && !alt) {
        if (pressed(ImGuiKey_N)) actionNew();
        else if (pressed(ImGuiKey_O)) actionOpen();
        else if (pressed(ImGuiKey_S)) actionSave(shift);
        else if (pressed(ImGuiKey_E)) actionExport(shift);
        else if (pressed(ImGuiKey_I)) askOpenFile(tr("Import image"), {{"Images", "*.png;*.jpg;*.jpeg;*.bmp;*.tga;*.gif"}}, [this](const std::string& p) { dropToImport(p); });
        else if (pressed(ImGuiKey_Z)) { if (shift) doRedo(); else doUndo(); }
        else if (pressed(ImGuiKey_Y)) doRedo();
        else if (pressed(ImGuiKey_C)) opCopy(false);
        else if (pressed(ImGuiKey_X)) opCopy(true);
        else if (pressed(ImGuiKey_V)) pasteFromClipboard();
        else if (pressed(ImGuiKey_A)) opSelectAll();
        else if (pressed(ImGuiKey_J)) opSelectionToPart(true);
        else if (pressed(ImGuiKey_H)) showHistory_ = !showHistory_;
        else if (pressed(ImGuiKey_G)) {
            if (shift) { cfg_.centers3D = !cfg_.centers3D; cfg_.points3D = cfg_.centers3D; cfg_.centers2D = cfg_.centers3D; cfg_.points2D = cfg_.centers3D; }
            else { cfg_.grid3D = !cfg_.grid3D; cfg_.showGrid = cfg_.grid3D; }
            dirty3d_ = true;
            saveSettings();
        }
        else if (pressed(ImGuiKey_D)) sel_.clear();
        return;
    }
    if (pressed(ImGuiKey_F1)) startTutorial();
    if (pressed(ImGuiKey_Tab) && !float_.active) swapMainView();
    if (gradSession_ && tool_ == Tool::Gradient && (pressed(ImGuiKey_Enter) || pressed(ImGuiKey_KeypadEnter))) {
        commitGradient();
        return;
    }
    if (float_.active) {
        if (pressed(ImGuiKey_Enter) || pressed(ImGuiKey_KeypadEnter)) applyFloating();
        else if (pressed(ImGuiKey_Escape)) cancelFloating();
        return;
    }
    if (pressed(ImGuiKey_Escape)) {
        if (!sel_.empty()) sel_.clear();
    }
    if (pressed(ImGuiKey_Delete) || pressed(ImGuiKey_Backspace)) opClearSelection();
    if (alt) return;
    auto setTool = [&](Tool t) { tool_ = t; };
    if (pressed(ImGuiKey_P)) setTool(Tool::Pencil);
    else if (pressed(ImGuiKey_B)) setTool(Tool::Brush);
    else if (pressed(ImGuiKey_G)) setTool(Tool::Bucket);
    else if (pressed(ImGuiKey_E)) setTool(Tool::Eraser);
    else if (pressed(ImGuiKey_L)) setTool(Tool::Line);
    else if (pressed(ImGuiKey_I)) setTool(Tool::Picker);
    else if (pressed(ImGuiKey_S)) setTool(Tool::Select);
    else if (pressed(ImGuiKey_V)) setTool(Tool::Move);
    else if (pressed(ImGuiKey_H)) setTool(Tool::Gradient);
    else if (pressed(ImGuiKey_U)) setTool(Tool::Guide);
    else if (pressed(ImGuiKey_D)) { dualMode_ = !dualMode_; notify(dualMode_ ? tr("Dual Mode on") : tr("Dual Mode off"), 1.5f); }
    else if (pressed(ImGuiKey_X)) std::swap(primary_, secondary_);
    else if (pressed(ImGuiKey_0) || pressed(ImGuiKey_Keypad0)) viewInit_ = false;
    else {
        static const ImGuiKey digits[6] = {ImGuiKey_1, ImGuiKey_2, ImGuiKey_3, ImGuiKey_4, ImGuiKey_5, ImGuiKey_6};
        for (int i = 0; i < 6; i++)
            if (pressed(digits[i])) {
                cameraPreset(cam_, i);
                dirty3d_ = true;
            }
    }
    if (pressed(ImGuiKey_LeftBracket) || pressed(ImGuiKey_RightBracket)) {
        float d = pressed(ImGuiKey_RightBracket) ? 1.0f : -1.0f;
        if (tool_ == Tool::Pencil) ts_.pencilSize = std::max(1, std::min(32, ts_.pencilSize + (int)d));
        else if (tool_ == Tool::Eraser) ts_.eraserSize = std::max(1.0f, std::min(128.0f, ts_.eraserSize + d));
        else if (tool_ == Tool::Line) ts_.lineSize = std::max(1.0f, std::min(64.0f, ts_.lineSize + d));
        else ts_.brushSize = std::max(1.0f, std::min(128.0f, ts_.brushSize + d));
    }
    // arrow keys: nudge selection / move tool
    int dx = (pressed(ImGuiKey_RightArrow) ? 1 : 0) - (pressed(ImGuiKey_LeftArrow) ? 1 : 0);
    int dy = (pressed(ImGuiKey_DownArrow) ? 1 : 0) - (pressed(ImGuiKey_UpArrow) ? 1 : 0);
    if ((dx || dy) && (tool_ == Tool::Move || !sel_.empty()) && !stroke_ && !moveActive_) {
        if (ensureFork([this, dx, dy] { (void)dx; (void)dy; })) {
            if (Image* img = doc_->activeImage()) {
                EditCapture cap(*doc_, {doc_->activePart}, false);
                Image base = *img;
                int step = shift ? 8 : 1;
                IRect ch = applyMove(base, *img, sel_, dx * step, dy * step);
                doc_->markDirty(ch);
                for (auto& r : sel_) {
                    r.x += dx * step;
                    r.y += dy * step;
                }
                commitEdit(cap.finish(*doc_, tr("Move")));
            }
        }
    }
}

void App::handleDrops() {
    if (drops_.empty()) return;
    auto drops = std::move(drops_);
    drops_.clear();
    for (auto& d : drops) {
        for (auto& p : d.paths) {
            std::string ext = fs::u8path(p).extension().string();
            for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
            if (ext == kProjectExt) {
                confirmDiscard([this, p] { openProjectFile(p); });
            } else if (ext == kPresetExt) {
                Preset pr;
                std::string err;
                if (loadPreset(p, pr, &err)) {
                    std::error_code ec;
                    fs::create_directories(presetDir(), ec);
                    fs::copy_file(fs::u8path(p), fs::u8path(presetDir()) / fs::u8path(p).filename(), fs::copy_options::overwrite_existing, ec);
                    refreshPresets();
                    notify(std::string(tr("Preset imported: ")) + pr.name);
                } else {
                    showInfo(tr("Could not import preset"), err);
                }
            } else if (colorPanelRect_.Contains(d.pos)) {
                Image img;
                if (loadImageFile(p, img)) openColorRef(std::move(img));
            } else {
                dropToImport(p);
            }
            break;  // one file at a time
        }
    }
}

void App::dropToImport(const std::string& path) {
    Image img;
    if (!loadImageFile(path, img)) {
        showInfo(tr("Could not open image"), tr("This file is not a readable image."));
        return;
    }
    importImage(std::move(img), fs::u8path(path).filename().u8string(), path);
}

void App::pasteFromClipboard() {
    if (float_.active) return;
    // pasting while hovering the color panel opens the color reference picker instead
    ImVec2 mp = ImGui::GetIO().MousePos;
    Image img;
    if (platform::clipboardImage(img)) {
        if (colorPanelRect_.Contains(mp)) openColorRef(std::move(img));
        else importImage(std::move(img), tr("Clipboard image"), "");
        return;
    }
    if (clipboard_.valid()) {
        beginFloating(clipboard_, tr("Pasted selection"));
        return;
    }
    notify(tr("There is no image in the clipboard."));
}

}  // namespace sk
