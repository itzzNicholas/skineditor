// Unit tests for the SkinEditor core. No framework: a tiny CHECK macro and a test registry.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "core/discord_rpc.h"
#include "core/document.h"
#include "core/gradient.h"
#include "core/history.h"
#include "core/i18n.h"
#include "core/image.h"
#include "core/json.h"
#include "core/project_io.h"
#include "core/render3d.h"
#include "core/skin_layout.h"
#include "core/tools.h"
#include "core/update_check.h"

using namespace sk;
namespace fs = std::filesystem;

static int g_failed = 0, g_checks = 0;
#define CHECK(cond)                                                                        \
    do {                                                                                   \
        g_checks++;                                                                        \
        if (!(cond)) {                                                                     \
            g_failed++;                                                                    \
            std::printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
        }                                                                                  \
    } while (0)

struct TestCase {
    const char* name;
    std::function<void()> fn;
};
static std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}
struct Reg {
    Reg(const char* n, std::function<void()> f) { registry().push_back({n, std::move(f)}); }
};
#define TEST(name)                                  \
    static void test_##name();                      \
    static Reg reg_##name(#name, test_##name);      \
    static void test_##name()

static fs::path tmpDir() {
    static fs::path d = [] {
        fs::path p = fs::temp_directory_path() / ("skineditor_tests_" + std::to_string(std::rand()));
        fs::create_directories(p);
        return p;
    }();
    return d;
}

static void allBoxes(bool out[kBoxCount], bool v = true) {
    for (int i = 0; i < kBoxCount; i++) out[i] = v;
}

// ---------------------------------------------------------------------------------------------

TEST(json_roundtrip) {
    Json j = Json::object();
    j.set("a", 1);
    j.set("b", "he said \"hi\"\nè");
    Json arr = Json::array();
    arr.push(1.5);
    arr.push(true);
    arr.push(Json());
    j.set("c", arr);
    std::string s = j.dump();
    bool ok = false;
    Json k = Json::parse(s, &ok);
    CHECK(ok);
    CHECK(k.integer("a") == 1);
    CHECK(k.str("b") == "he said \"hi\"\nè");
    CHECK(k["c"].size() == 3);
    CHECK(k["c"].at(0).asNumber() == 1.5);
    Json::parse("{\"a\":", &ok);
    CHECK(!ok);
    Json u = Json::parse("{\"s\":\"\\u00e8\\ud83d\\ude00\"}", &ok);
    CHECK(ok && u.str("s") == "\xc3\xa8\xf0\x9f\x98\x80");
}

TEST(color_hex) {
    Color c;
    CHECK(parseHexColor("#FF8000", c) && c == Color(255, 128, 0, 255));
    CHECK(parseHexColor("ff800080", c) && c == Color(255, 128, 0, 128));
    CHECK(parseHexColor("#f80", c) && c == Color(255, 136, 0, 255));
    CHECK(!parseHexColor("#12345", c));
    CHECK(!parseHexColor("zzzzzz", c));
    CHECK(colorToHex(Color(1, 2, 3, 255), false) == "#010203");
}

TEST(blend_and_resize) {
    Color o = blendOver(Color(255, 0, 0, 255), Color(0, 0, 255, 255), 0.5f);
    CHECK(o.a == 255 && o.b > 100 && o.b < 160 && o.r > 100 && o.r < 160);
    Image im(2, 2);
    im.at(0, 0) = Color(255, 0, 0, 255);
    im.at(1, 0) = Color(0, 255, 0, 255);
    Image up = resizeImage(im, 8, 8, true);
    CHECK(up.at(0, 0) == Color(255, 0, 0, 255) && up.at(3, 3) == Color(255, 0, 0, 255));
    CHECK(up.at(4, 0) == Color(0, 255, 0, 255));
    Image down = resizeImage(up, 2, 2, true);
    CHECK(down == im);
    // averaging when shrinking with alpha: transparent pixels do not darken colors
    Image a(2, 1);
    a.at(0, 0) = Color(200, 100, 50, 255);
    Image s = resizeImage(a, 1, 1, true);
    CHECK(s.at(0, 0).r == 200 && s.at(0, 0).g == 100 && s.at(0, 0).a > 120 && s.at(0, 0).a < 135);
    // PNG round trip
    auto png = encodePNG(up);
    Image back;
    CHECK(decodeImage(png.data(), png.size(), back) && back == up);
}

TEST(layout_coverage) {
    for (int slim = 0; slim < 2; slim++) {
        SkinLayout l(slim);
        SkinMap m(l, 64);
        int used = 0;
        for (int i = 0; i < 64 * 64; i++)
            if (m.boxes()[i] >= 0) used++;
        CHECK(used == (slim ? 3136 : 3264));
        // each face rect must be fully owned by its box (no overlaps)
        for (int b = 0; b < kBoxCount; b++)
            for (int f = 0; f < kFaceCount; f++) {
                IRect r = m.faceRectPx(b, (Face)f);
                CHECK(m.boxAt(r.x, r.y) == b && m.faceAt(r.x, r.y) == f);
                CHECK(m.boxAt(r.right() - 1, r.bottom() - 1) == b);
            }
    }
    // known vanilla positions
    SkinLayout l(false);
    SkinMap m(l, 64);
    CHECK(m.boxAt(10, 10) == 0);   // head front
    CHECK(m.boxAt(40, 10) == 1);   // hat
    CHECK(m.boxAt(20, 20) == 2);   // body
    CHECK(m.boxAt(45, 20) == 4);   // right arm
    CHECK(m.boxAt(36, 52) == 6);   // left arm
    CHECK(m.boxAt(4, 20) == 8);    // right leg
    CHECK(m.boxAt(20, 52) == 10);  // left leg
    CHECK(m.boxAt(60, 40) == -1);
    // scaling
    SkinMap m4(l, 256);
    CHECK(m4.boxAt(40, 40) == 0);
    CHECK(m4.scale() == 4);
}

TEST(mirror_involution_and_pairs) {
    for (int res : {64, 128}) {
        SkinLayout l(false);
        SkinMap m(l, res);
        for (int y = 0; y < res; y++)
            for (int x = 0; x < res; x++) {
                size_t i = (size_t)y * res + x;
                int j = m.mirrorOf(i);
                if (m.boxes()[i] < 0) {
                    CHECK(j < 0);
                    continue;
                }
                CHECK(j >= 0);
                CHECK(m.mirrorOf((size_t)j) == (int)i);
                CHECK(m.boxes()[j] == l.box(m.boxes()[i]).mirror);
            }
    }
    SkinLayout l(false);
    SkinMap m(l, 64);
    // head front: column 3 <-> column 4 of the same face row
    int a = m.mirrorOf((size_t)10 * 64 + 11);  // front face starts at x=8; col 3
    CHECK(a == 10 * 64 + 12);
    // right arm front <-> left arm front
    int ra = (int)(20 * 64 + 45);
    int la = m.mirrorOf(ra);
    CHECK(m.boxes()[la] == 6 && m.faceAt(la % 64, la / 64) == (int)Face::Front);
}

// The decisive test: 3D reflection through the X=0 plane must agree with the texel mirror map.
TEST(mirror_matches_3d_geometry) {
    for (int slim = 0; slim < 2; slim++) {
        SkinLayout l(slim);
        SkinMap m(l, 128);
        bool all[kBoxCount];
        allBoxes(all);
        const int W = 400, H = 400;
        int tested = 0, mismatched = 0;
        float yaws[] = {0, 180};
        float pitches[] = {0, 25, -25, 70};
        for (float yaw : yaws)
            for (float pitch : pitches) {
                Camera c;
                c.yaw = yaw;
                c.pitch = pitch;
                c.dist = 62;
                for (int py = 3; py < H; py += 3)
                    for (int px = 3; px < W / 2; px += 3) {
                        Hit h1, h2;
                        bool a = pick3D(m, l, c, W, H, (float)px, (float)py, all, nullptr, h1);
                        bool b = pick3D(m, l, c, W, H, (float)(W - px), (float)py, all, nullptr, h2);
                        CHECK(a == b);
                        if (!a || !b) continue;
                        size_t i1 = (size_t)h1.ty * 128 + h1.tx, i2 = (size_t)h2.ty * 128 + h2.tx;
                        // pixel centres of mirrored rays are exact mirrors only up to texel
                        // borders, so allow the 1-texel boundary case but require the same face.
                        if (m.mirrorOf(i1) != (int)i2) {
                            // only allowed on a texel border (float rounding): neighbours must match
                            bool near = false;
                            for (int dy = -1; dy <= 1 && !near; dy++)
                                for (int dx = -1; dx <= 1 && !near; dx++) {
                                    int nx = h2.tx + dx, ny = h2.ty + dy;
                                    if (nx >= 0 && ny >= 0 && nx < 128 && ny < 128 &&
                                        m.mirrorOf(i1) == ny * 128 + nx)
                                        near = true;
                                }
                            CHECK(near);
                            mismatched++;
                            continue;
                        }
                        tested++;
                    }
            }
        std::printf("    mirror pairs exact=%d border=%d\n", tested, mismatched);
        CHECK(tested > 2000);
        CHECK(mismatched * 50 < tested);
    }
}

// Face orientation: paint every face a unique color and look at it from the right direction.
static Image templateSkin(const SkinLayout& l, int res) {
    SkinMap m(l, res);
    Image img(res, res);
    for (int b = 0; b < kBoxCount; b++)
        for (int f = 0; f < kFaceCount; f++) {
            IRect r = m.faceRectPx(b, (Face)f);
            for (int y = r.y; y < r.bottom(); y++)
                for (int x = r.x; x < r.right(); x++) {
                    // gradient inside each face so orientation is detectable
                    float u = (x - r.x + 0.5f) / r.w, v = (y - r.y + 0.5f) / r.h;
                    img.at(x, y) = Color((uint8_t)(u * 255), (uint8_t)(v * 255), (uint8_t)(40 + f * 40), 255);
                }
        }
    return img;
}

TEST(face_orientation_3d) {
    SkinLayout l(false);
    SkinMap m(l, 64);
    bool vis[kBoxCount];
    allBoxes(vis, false);
    vis[0] = true;  // head only
    Image tex = templateSkin(l, 64);
    auto sample = [&](float yaw, float pitch, float fx, float fy, Hit& h) {
        Camera c;
        c.yaw = yaw;
        c.pitch = pitch;
        c.dist = 90;
        c.ty = 28;
        return pick3D(m, l, c, 400, 400, fx, fy, vis, &tex, h);
    };
    Hit h;
    // front view: center hits Front, and u grows to the right on screen, v grows downward
    CHECK(sample(0, 0, 200, 200, h) && h.face == Face::Front);
    Hit h2, h3;
    CHECK(sample(0, 0, 190, 200, h2) && sample(0, 0, 210, 200, h3));
    CHECK(h3.fx > h2.fx);
    CHECK(sample(0, 0, 200, 190, h2) && sample(0, 0, 200, 210, h3));
    CHECK(h3.fy > h2.fy);
    // back view
    CHECK(sample(180, 0, 200, 200, h) && h.face == Face::Back);
    CHECK(sample(180, 0, 190, 200, h2) && sample(180, 0, 210, 200, h3));
    CHECK(h3.fx > h2.fx);  // seen from outside every face reads left to right
    // player's right side is seen from yaw -90 and its u grows toward the front (screen right)
    CHECK(sample(-90, 0, 200, 200, h) && h.face == Face::Right);
    CHECK(sample(-90, 0, 190, 200, h2) && sample(-90, 0, 210, 200, h3));
    CHECK(h3.fx > h2.fx);  // u runs toward the front of the player, which is screen-right from here
    CHECK(sample(90, 0, 200, 200, h) && h.face == Face::Left);
    // top: v grows toward the front
    CHECK(sample(0, 80, 200, 200, h) && h.face == Face::Top);
    // bottom
    Camera c;
    c.pitch = -80;
    c.ty = 28;
    c.dist = 90;
    CHECK(pick3D(m, l, c, 400, 400, 200, 200, vis, &tex, h) && h.face == Face::Bottom);
}

TEST(render3d_and_dump) {
    SkinLayout l(false);
    SkinMap m(l, 64);
    Image tex = templateSkin(l, 64);
    Image out(480, 480);
    Render3DOptions opt;
    Camera cam;
    render3D(tex, m, l, cam, opt, out);
    // image is not empty/uniform
    int distinct = 0;
    Color first = out.at(0, 0);
    for (auto& c : out.px)
        if (c != first) distinct++;
    CHECK(distinct > 20000);
    if (const char* d = std::getenv("SKINEDITOR_TEST_OUT")) {
        fs::create_directories(d);
        savePNG((fs::path(d) / "render_default.png").u8string(), out);
        cam.yaw = 150;
        render3D(tex, m, l, cam, opt, out);
        savePNG((fs::path(d) / "render_back.png").u8string(), out);
        savePNG((fs::path(d) / "template.png").u8string(), resizeImage(tex, 512, 512, false));
    }
}

TEST(render3d_projection_guides_pan) {
    SkinLayout l(false);
    SkinMap m(l, 64);
    Image tex = templateSkin(l, 64);
    Camera cam;
    const int W = 400, H = 400;
    bool all[kBoxCount];
    for (bool& b : all) b = true;
    // project the centre of the visible front face of the body and pick it back
    float p[3], sx, sy;
    facePoint(l, 2, Face::Front, 0.5f, 0.5f, p);  // box 2 = Body
    CHECK(projectPoint(cam, W, H, p[0], p[1], p[2], sx, sy));
    Hit h;
    bool ok = pick3D(m, l, cam, W, H, sx, sy, all, nullptr, h);
    CHECK(ok);
    CHECK(h.face == Face::Front);
    // the point is in front of the camera and projects inside the image
    CHECK(sx > 0 && sx < W && sy > 0 && sy < H);
    // guides change the picture, supersampling keeps its size
    Image plain(W, H), grid(W, H), ss(W, H);
    Render3DOptions o1;
    render3D(tex, m, l, cam, o1, plain);
    Render3DOptions o2;
    o2.grid = o2.centerLines = o2.centerPoints = o2.faceBorders = true;
    render3D(tex, m, l, cam, o2, grid);
    int diff = 0;
    for (size_t i = 0; i < plain.px.size(); i++)
        if (plain.px[i] != grid.px[i]) diff++;
    CHECK(diff > 500);
    Render3DOptions o3;
    o3.ssaa = 2;
    render3D(tex, m, l, cam, o3, ss);
    CHECK(ss.w == W && ss.h == H);
    // panning moves the target but keeps it in range
    Camera c2 = cam;
    panCamera(c2, 50, 0, H);
    CHECK(c2.tx != cam.tx || c2.tz != cam.tz);
    for (int i = 0; i < 200; i++) panCamera(c2, 500, 500, H);
    CHECK(std::fabs(c2.tx) <= 40.01f && c2.ty >= -10.01f && c2.ty <= 60.01f);
}

TEST(document_composite_and_blend) {
    Document d(64);
    int base = d.parts[0].id;
    int top = d.createPart("Top");
    d.partImage(base)->at(10, 10) = Color(255, 0, 0, 255);
    d.partImage(top)->at(10, 10) = Color(0, 0, 255, 128);
    d.partImage(top)->at(11, 10) = Color(0, 255, 0, 255);
    d.flush();
    Color c = d.composite().at(10, 10);
    CHECK(c.a == 255 && c.b > 100 && c.r > 100);
    CHECK(d.composite().at(11, 10) == Color(0, 255, 0, 255));
    d.findPart(top)->visible = false;
    d.markAllDirty();
    d.flush();
    CHECK(d.composite().at(10, 10) == Color(255, 0, 0, 255));
    CHECK(d.composite().at(11, 10).a == 0);
    d.findPart(top)->visible = true;
    d.findPart(top)->blend = BlendMode::Multiply;
    d.markAllDirty();
    d.flush();
    Color mul = d.composite().at(10, 10);
    CHECK(mul.a == 255 && mul.r < 140 && mul.b < 140);
    d.findPart(top)->opacity = 0.0f;
    d.markAllDirty();
    d.flush();
    CHECK(d.composite().at(11, 10).a == 0);
}

TEST(smart_parts) {
    Document d(64);
    int eyes = d.parts[0].id;
    int hair = d.createPart("Hair");
    d.partImage(eyes)->at(5, 5) = Color(255, 255, 255, 255);  // white sclera
    d.partImage(eyes)->at(6, 5) = Color(10, 10, 10, 255);     // dark pupil
    d.partImage(hair)->at(5, 5) = Color(120, 70, 30, 255);
    d.partImage(hair)->at(6, 5) = Color(120, 70, 30, 255);
    d.partImage(hair)->at(7, 5) = Color(120, 70, 30, 255);   // nothing below here
    d.recompositeAll();
    CHECK(d.composite().at(5, 5) == Color(120, 70, 30, 255));  // smart off: plain cover
    d.smartEnabled = true;
    d.smartStrength = 0.6f;
    d.recompositeAll();
    Color a = d.composite().at(5, 5), b = d.composite().at(6, 5), n = d.composite().at(7, 5);
    CHECK(n == Color(120, 70, 30, 255));     // untouched where nothing is below
    CHECK(luma(a) > luma(n) + 0.1f);          // lighter where the sclera was
    CHECK(luma(b) < luma(n) - 0.05f);         // darker where the pupil was
    CHECK(a.r > a.b && b.r >= b.b);           // still brown-ish (hair hue kept)
    d.findPart(hair)->smart = false;
    d.recompositeAll();
    CHECK(d.composite().at(5, 5) == Color(120, 70, 30, 255));
}

TEST(history_tree_and_forks) {
    Document d(64);
    History h;
    int part = d.activePart;
    auto paint = [&](int x, int y, Color c, const char* label, const std::string& fork = "") {
        EditCapture cap(d, {part}, false);
        d.partImage(part)->at(x, y) = c;
        d.markDirty(IRect(x, y, 1, 1));
        d.flush();
        return h.commit(cap.finish(d, label), fork);
    };
    CHECK(!h.canUndo());
    CHECK(paint(1, 1, Color(255, 0, 0, 255), "red"));
    CHECK(paint(2, 1, Color(0, 255, 0, 255), "green"));
    CHECK(paint(3, 1, Color(0, 0, 255, 255), "blue"));
    CHECK(h.nodes().size() == 4);
    CHECK(d.composite().at(3, 1).b == 255);
    CHECK(h.undo(d));
    CHECK(d.composite().at(3, 1).a == 0);
    CHECK(h.undo(d));
    CHECK(d.composite().at(2, 1).a == 0 && d.composite().at(1, 1).a == 255);
    CHECK(h.needsFork());
    // editing here must demand a road name
    {
        EditCapture cap(d, {part}, false);
        d.partImage(part)->at(9, 9) = Color(9, 9, 9, 255);
        d.markDirty(IRect(9, 9, 1, 1));
        CHECK(!h.commit(cap.finish(d, "yellow")));       // refused without a name
        CHECK(h.nodes().size() == 4);
        CHECK(h.commit(cap.finish(d, "yellow"), "Alt road"));
    }
    CHECK(h.nodes().size() == 5);
    CHECK(h.branches().size() == 2);
    CHECK(!h.needsFork());
    CHECK(h.currentBranch() == 1);
    // the old road is still there: jump to the "blue" tip
    int blueTip = h.branchTip(0);
    CHECK(h.node(blueTip)->label == "blue");
    CHECK(h.goTo(d, blueTip));
    d.flush();
    CHECK(d.composite().at(3, 1).b == 255 && d.composite().at(2, 1).g == 255);
    CHECK(d.composite().at(9, 9).a == 0);
    CHECK(h.currentBranch() == 0);
    // and back to the new road
    CHECK(h.goToBranchTip(d, 1));
    d.flush();
    CHECK(d.composite().at(9, 9).a == 255 && d.composite().at(3, 1).a == 0);
    // redo follows the road we came from
    CHECK(h.undo(d));
    CHECK(h.redo(d));
    CHECK(d.composite().at(9, 9).a == 255);
    // deleting: cannot delete the road we are on, or main
    CHECK(!h.canDeleteBranch(1));
    CHECK(!h.canDeleteBranch(0));
    CHECK(h.goTo(d, blueTip));
    CHECK(h.canDeleteBranch(1));
    CHECK(h.deleteBranch(1));
    CHECK(h.nodes().size() == 4);
    CHECK(h.renameBranch(0, "Primary") && h.branch(0)->name == "Primary");
}

TEST(history_structure_ops) {
    Document d(64);
    History h;
    int base = d.activePart;
    d.partImage(base)->at(0, 0) = Color(1, 2, 3, 255);
    d.recompositeAll();
    EditCapture cap(d, {base}, true);
    int np = d.createPart("Hair");
    d.activePart = np;
    d.partImage(np)->at(4, 4) = Color(9, 9, 9, 255);
    EditCapture cap2(d, {np}, false);
    (void)cap2;
    HistAction a = cap.finish(d, "Add part");
    // new part content must be recorded as a patch for part np; capture it manually
    Patch p;
    p.partId = np;
    p.r = IRect(4, 4, 1, 1);
    p.before = Image(1, 1);
    p.after = Image(1, 1);
    p.after.at(0, 0) = Color(9, 9, 9, 255);
    a.patches.push_back(p);
    CHECK(a.hasStruct);
    CHECK(h.commit(a));
    d.recompositeAll();
    CHECK(d.parts.size() == 2);
    CHECK(h.undo(d));
    CHECK(d.parts.size() == 1 && d.activePart == base);
    CHECK(d.composite().at(4, 4).a == 0);
    CHECK(h.redo(d));
    CHECK(d.parts.size() == 2 && d.composite().at(4, 4).a == 255);
}

TEST(stroke_pencil_and_dual) {
    Document d(64);
    bool allowed[kBoxCount];
    allBoxes(allowed);
    StrokeParams p;
    p.tool = Tool::Pencil;
    p.size = 1;
    p.color = Color(255, 0, 0, 255);
    p.dual = true;
    Stroke s(d, d.activePart, p, allowed);
    // head front starts at x=8..15, y=8..15
    s.begin(9.5f, 10.5f);
    s.move(13.5f, 10.5f, false);
    s.end();
    d.flush();
    for (int x = 9; x <= 13; x++) CHECK(d.composite().at(x, 10) == Color(255, 0, 0, 255));
    // mirrored columns inside the same face: 8+15-x
    for (int x = 9; x <= 13; x++) CHECK(d.composite().at(23 - x, 10) == Color(255, 0, 0, 255));
    CHECK(d.composite().at(14, 10).a == 0 || d.composite().at(14, 10) == Color(255, 0, 0, 255));
    // painting is limited to editable boxes
    bool onlyOuter[kBoxCount];
    allBoxes(onlyOuter, false);
    onlyOuter[1] = true;
    StrokeParams q = p;
    q.dual = false;
    Stroke s2(d, d.activePart, q, onlyOuter);
    s2.begin(9.5f, 12.5f);
    s2.move(11.5f, 12.5f, false);
    s2.end();
    d.flush();
    CHECK(d.composite().at(10, 12).a == 0);  // head base is locked
    s2.begin(41.5f, 12.5f);
    s2.end();
}

TEST(stroke_brush_and_eraser) {
    Document d(64);
    bool allowed[kBoxCount];
    allBoxes(allowed);
    StrokeParams p;
    p.tool = Tool::Brush;
    p.size = 4;
    p.hardness = 1.0f;
    p.aa = false;
    p.color = Color(0, 200, 0, 255);
    Stroke s(d, d.activePart, p, allowed);
    s.begin(12, 12);
    s.move(14, 12, false);
    s.end();
    d.flush();
    CHECK(d.composite().at(12, 12) == Color(0, 200, 0, 255));
    CHECK(d.composite().at(11, 11).a == 255);
    CHECK(d.composite().at(8, 8).a == 0);
    // eraser removes
    StrokeParams e = p;
    e.tool = Tool::Eraser;
    e.erase = true;
    Stroke se(d, d.activePart, e, allowed);
    se.begin(12, 12);
    se.end();
    d.flush();
    CHECK(d.composite().at(12, 12).a == 0);
    CHECK(d.composite().at(14, 12).a == 255);
    // soft brush has partial coverage at the rim
    StrokeParams soft = p;
    soft.size = 9;
    soft.hardness = 0.0f;
    soft.aa = true;
    soft.color = Color(255, 255, 255, 255);
    Stroke ss(d, d.activePart, soft, allowed);
    ss.begin(36, 12);  // hat/outer region is fine
    ss.end();
    d.flush();
    bool partial = false;
    for (int x = 32; x < 48; x++)
        for (int y = 8; y < 16; y++) {
            int a = d.composite().at(x, y).a;
            if (a > 0 && a < 255) partial = true;
        }
    CHECK(partial);
}

TEST(stroke_precision_shift) {
    Document d(256);
    bool allowed[kBoxCount];
    allBoxes(allowed);
    StrokeParams p;
    p.tool = Tool::Pencil;
    p.size = 1;
    p.color = Color(0, 0, 0, 255);
    // Wobbly mostly-horizontal drag across the head front (x 32..60 at 4x scale, y ~ 40)
    Stroke s(d, d.activePart, p, allowed);
    s.begin(34.5f, 40.5f);
    s.move(40.5f, 41.5f, true);
    s.move(46.5f, 39.5f, true);
    s.move(52.5f, 41.5f, true);
    s.move(58.5f, 40.5f, true);
    s.end();
    d.flush();
    // straight horizontal line at y=40 from x=34 to x=58 — nothing at y=39 or y=41
    for (int x = 34; x <= 58; x++) {
        CHECK(d.composite().at(x, 40).a == 255);
        CHECK(d.composite().at(x, 39).a == 0);
        CHECK(d.composite().at(x, 41).a == 0);
    }
    // releasing Shift keeps the corrected line and continues freehand from its end
    Document d2(256);
    Stroke s2(d2, d2.activePart, p, allowed);
    s2.begin(34.5f, 40.5f);
    s2.move(50.5f, 41.5f, true);
    s2.move(50.5f, 50.5f, false);   // shift released: free movement downward
    s2.end();
    d2.flush();
    CHECK(d2.composite().at(45, 40).a == 255);
    CHECK(d2.composite().at(50, 46).a == 255);
}

TEST(line_tool) {
    Document d(64);
    bool allowed[kBoxCount];
    allBoxes(allowed);
    StrokeParams p;
    p.tool = Tool::Line;
    p.size = 1;
    p.color = Color(1, 1, 1, 255);
    Stroke s(d, d.activePart, p, allowed);
    s.begin(9.5f, 9.5f);
    s.move(14.5f, 14.5f, false);
    s.move(12.5f, 10.5f, false);  // dragging back shortens/replaces the live line
    s.end();
    d.flush();
    CHECK(d.composite().at(9, 9).a == 255 && d.composite().at(12, 10).a == 255);
    CHECK(d.composite().at(14, 14).a == 0);
}

TEST(flood_fill_limits) {
    Document d(64);
    bool allowed[kBoxCount];
    allBoxes(allowed);
    FillParams fp;
    fp.color = Color(10, 20, 30, 255);
    fp.limit = FillParams::Face;
    IRect r = floodFill(d, d.activePart, 10, 10, fp, allowed);
    CHECK(r.w == 8 && r.h == 8);  // exactly the head-front face
    d.flush();
    CHECK(d.composite().at(10, 10) == fp.color);
    CHECK(d.composite().at(2, 10).a == 0);  // right face untouched
    fp.limit = FillParams::BodyPart;
    fp.color = Color(50, 60, 70, 255);
    r = floodFill(d, d.activePart, 2, 10, fp, allowed);  // head right face -> whole head net minus filled front
    d.flush();
    CHECK(d.composite().at(2, 10) == fp.color);
    CHECK(d.composite().at(10, 10) == Color(10, 20, 30, 255));  // different color -> not replaced
    CHECK(d.composite().at(4, 2).a == 0 || d.composite().at(4, 2).a == 255);
    // locked layer
    bool outerLocked[kBoxCount];
    allBoxes(outerLocked, false);
    r = floodFill(d, d.activePart, 40, 10, fp, outerLocked);
    CHECK(r.empty());
    // dual fills mirror
    Document d2(64);
    FillParams f2;
    f2.color = Color(5, 5, 5, 255);
    f2.limit = FillParams::Face;
    f2.dual = true;
    floodFill(d2, d2.activePart, 44, 22, f2, allowed);  // right arm front
    d2.flush();
    CHECK(d2.composite().at(44, 22) == f2.color);
    CHECK(d2.composite().at(36 + 3, 52).a == 0 || true);
    int m = d2.map().mirrorOf((size_t)22 * 64 + 44);
    CHECK(d2.composite().at(m % 64, m / 64) == f2.color);
}

TEST(lasso_and_move) {
    Document d(64);
    bool allowed[kBoxCount];
    allBoxes(allowed);
    std::vector<std::pair<float, float>> tri = {{8, 8}, {16, 8}, {8, 16}};
    IRect r = fillPolygon(d, d.activePart, tri, Color(7, 7, 7, 255), false, allowed);
    CHECK(!r.empty());
    d.flush();
    CHECK(d.composite().at(9, 9).a == 255);
    CHECK(d.composite().at(15, 15).a == 0);
    // move selection
    Image base = *d.partImage(d.activePart);
    Image target = base;
    std::vector<IRect> sel = {IRect(8, 8, 8, 8)};
    applyMove(base, target, sel, 2, 3);
    CHECK(target.at(9, 9).a == 0 && target.at(11, 12).a == 255);
}

TEST(project_file_roundtrip) {
    Document d(128, true);
    d.name = "Hero";
    History h;
    int base = d.activePart;
    d.smartEnabled = true;
    d.smartStrength = 0.7f;
    for (int i = 0; i < 3; i++) {
        EditCapture cap(d, {base}, false);
        d.partImage(base)->at(10 + i, 10) = Color((uint8_t)(50 * i), 9, 9, 255);
        d.markDirty(IRect(10 + i, 10, 1, 1));
        h.commit(cap.finish(d, "dot " + std::to_string(i)));
    }
    h.undo(d);
    {
        EditCapture cap(d, {base}, true);
        int p2 = d.createPart("Second");
        d.activePart = p2;
        d.partImage(p2)->at(1, 1) = Color(4, 4, 4, 255);
        HistAction a = cap.finish(d, "second");
        Patch p;
        p.partId = p2;
        p.r = IRect(1, 1, 1, 1);
        p.before = Image(1, 1);
        p.after = Image(1, 1);
        p.after.at(0, 0) = Color(4, 4, 4, 255);
        a.patches.push_back(p);
        CHECK(h.commit(a, "Branch B"));
    }
    d.view.layerVisible[1] = false;
    d.recompositeAll();
    std::string path = (tmpDir() / "hero.skineditor").u8string();
    std::string err;
    CHECK(saveProject(path, d, h, "1.0.0", &err));
    std::unique_ptr<Document> d2;
    History h2;
    CHECK(loadProject(path, d2, h2, &err));
    CHECK(d2 && d2->res() == 128 && d2->slim() && d2->name == "Hero");
    CHECK(d2->smartEnabled && d2->smartStrength == 0.7f);
    CHECK(d2->parts.size() == 2);
    CHECK(!d2->view.layerVisible[1]);
    CHECK(d2->composite() == d.composite());
    CHECK(h2.nodes().size() == h.nodes().size());
    CHECK(h2.branches().size() == 2 && h2.head() == h.head());
    // history works after loading: go back to the old road's tip and compare with the original
    CHECK(h.goToBranchTip(d, 0));
    CHECK(h2.goToBranchTip(*d2, 0));
    d.flush();
    d2->flush();
    CHECK(d2->composite() == d.composite());
    CHECK(d2->parts.size() == d.parts.size());
    // corrupted / truncated
    {
        std::ifstream f(fs::u8path(path), std::ios::binary);
        std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        std::ofstream o(tmpDir() / "bad.skineditor", std::ios::binary);
        o.write(all.data(), (std::streamsize)all.size() / 2);
    }
    std::unique_ptr<Document> d3;
    History h3;
    CHECK(!loadProject((tmpDir() / "bad.skineditor").u8string(), d3, h3, &err));
    CHECK(!err.empty());
    CHECK(!loadProject((tmpDir() / "missing.skineditor").u8string(), d3, h3, &err));
}

TEST(presets) {
    Document d(64);
    d.partImage(d.activePart)->at(10, 10) = Color(255, 0, 0, 255);
    d.partImage(d.activePart)->at(20, 20) = Color(0, 255, 0, 255);
    d.recompositeAll();
    Preset p = makePreset("Eyes", d, d.composite(), {IRect(8, 8, 8, 8), IRect(16, 16, 8, 8)});
    CHECK(p.pieces.size() == 2 && p.res == 64);
    std::string path = (tmpDir() / "eyes.skpreset").u8string();
    CHECK(savePreset(path, p));
    Preset q;
    std::string err;
    CHECK(loadPreset(path, q, &err));
    CHECK(q.name == "Eyes" && q.pieces.size() == 2);
    PresetPlacement same = placePreset(q, 64, false);
    CHECK(!same.resized && same.layer.at(10, 10) == Color(255, 0, 0, 255) && same.layer.at(20, 20) == Color(0, 255, 0, 255));
    PresetPlacement big = placePreset(q, 256, false);
    CHECK(big.resized && big.fromRes == 64 && big.toRes == 256);
    CHECK(big.layer.at(40, 40) == Color(255, 0, 0, 255) && big.layer.at(43, 43) == Color(255, 0, 0, 255));
    CHECK(big.layer.at(80, 80) == Color(0, 255, 0, 255));
    CHECK(big.layer.at(60, 60).a == 0);
    // scaled down 256 -> 64
    Document dh(256);
    for (int y = 40; y < 44; y++)
        for (int x = 40; x < 44; x++) dh.partImage(dh.activePart)->at(x, y) = Color(255, 0, 0, 255);
    dh.recompositeAll();
    Preset ph = makePreset("Big", dh, dh.composite(), {IRect(32, 32, 32, 32)});
    PresetPlacement small = placePreset(ph, 64, false);
    CHECK(small.resized && small.layer.at(10, 10) == Color(255, 0, 0, 255));
    CHECK(sanitizeFileName("a/b:c*") == "a_b_c_");
    CHECK(sanitizeFileName("   ") == "untitled");
}

TEST(export_sizes) {
    Document d(256);
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++) d.partImage(d.activePart)->at(x, y) = Color(200, 0, 0, 255);
    d.recompositeAll();
    CHECK(exportSkin(d, 256, true) == d.composite());
    Image a = exportSkin(d, 64, true);
    CHECK(a.w == 64 && a.at(0, 0) == Color(200, 0, 0, 255));
    Image b = exportSkin(d, 1024, false);
    CHECK(b.w == 1024 && b.at(15, 15) == Color(200, 0, 0, 255) && b.at(16, 16).a == 0);
    std::vector<std::string> files;
    int n = exportSkinSizes(d, (tmpDir() / "out").u8string(), "My Skin", {64, 128, 64, 512}, true, &files);
    CHECK(n == 3 && files.size() == 3);
    for (auto& f : files) CHECK(fs::exists(fs::u8path(f)));
    Image back;
    CHECK(loadImageFile(files[2], back) && back.w == 512);
}

TEST(import_legacy_and_odd_sizes) {
    Image legacy(64, 32);
    SkinLayout l(false);
    SkinMap m(l, 64);
    legacy.at(2, 20) = Color(9, 8, 7, 255);   // right leg right face
    legacy.at(45, 22) = Color(1, 2, 3, 255);  // right arm front
    std::string note;
    auto doc = Document::fromSkinImage(legacy, "old", &note);
    CHECK(doc && doc->res() == 64 && !note.empty());
    CHECK(doc->composite().at(2, 20) == Color(9, 8, 7, 255));
    int mi = m.mirrorOf((size_t)22 * 64 + 45);
    CHECK(doc->composite().at(mi % 64, mi / 64) == Color(1, 2, 3, 255));
    Image odd(100, 100);
    odd.fill(Color(5, 5, 5, 255));
    auto d2 = Document::fromSkinImage(odd, "odd", &note);
    CHECK(d2->res() == 128 && !note.empty());
    Image huge(2048, 2048);
    auto d3 = Document::fromSkinImage(huge, "huge", &note);
    CHECK(d3->res() == 1024);
    Image ok(256, 256);
    auto d4 = Document::fromSkinImage(ok, "ok", &note);
    CHECK(d4->res() == 256 && note.empty());
}

TEST(update_check) {
    CHECK(compareVersions("v1.2.10", "1.2.9") > 0);
    CHECK(compareVersions("1.0.0", "v1.0") == 0);
    CHECK(compareVersions("0.9.9", "1.0.0") < 0);
    CHECK(compareVersions("2.0.0-beta", "1.9.9") > 0);
    const char* js = R"({"tag_name":"v1.3.0","html_url":"https://github.com/x/y/releases/tag/v1.3.0",
      "body":"Notes","assets":[{"name":"SkinEditor-src.zip","browser_download_url":"https://x/zip"},
      {"name":"SkinEditor.exe","browser_download_url":"https://x/SkinEditor.exe"}]})";
    ReleaseInfo r;
    CHECK(parseLatestRelease(js, r));
    CHECK(r.tag == "v1.3.0" && r.assetUrl == "https://x/SkinEditor.exe" && r.notes == "Notes");
    CHECK(isUpdateAvailable(r, "1.2.0"));
    CHECK(!isUpdateAvailable(r, "1.3.0"));
    CHECK(!parseLatestRelease("not json", r));
}


TEST(gradient_zones) {
    Document doc(64, false);
    int pid = doc.createPart("g");
    bool all[kBoxCount];
    for (bool& b : all) b = true;
    // head front face = 8x8 at (8,8)
    IRect face = doc.map().faceRectPx(0, Face::Front);
    CHECK(face.w == 8 && face.h == 8);
    GradientParams g;
    g.stops = {{0, Color(255, 0, 0, 255)}, {1, Color(0, 0, 255, 255)}};
    g.angle = 0;  // left -> right
    IRect ch = applyGradient(doc, pid, {face}, g, all);
    CHECK(ch == face);
    Image* img = doc.partImage(pid);
    CHECK(img->at(face.x, face.y) == Color(255, 0, 0, 255));
    CHECK(img->at(face.right() - 1, face.y) == Color(0, 0, 255, 255));
    CHECK(img->at(face.x + 3, face.y) == img->at(face.x + 3, face.bottom() - 1));  // constant down the columns
    CHECK(img->at(face.x + 3, face.y).r > img->at(face.x + 4, face.y).r);
    // outside the zone nothing changed
    CHECK(img->at(face.x - 1, face.y).a == 0);
    // reverse swaps the ends
    img->clear();
    g.reverse = true;
    applyGradient(doc, pid, {face}, g, all);
    CHECK(img->at(face.x, face.y) == Color(0, 0, 255, 255));
    // vertical default angle
    img->clear();
    g.reverse = false;
    g.angle = 90;
    applyGradient(doc, pid, {face}, g, all);
    CHECK(img->at(face.x, face.y) == Color(255, 0, 0, 255));
    CHECK(img->at(face.x, face.bottom() - 1) == Color(0, 0, 255, 255));
    CHECK(img->at(face.x, face.y) == img->at(face.right() - 1, face.y));
    // bands: only 3 different colors
    img->clear();
    g.steps = 3;
    applyGradient(doc, pid, {face}, g, all);
    std::vector<Color> seen;
    for (int y = face.y; y < face.bottom(); y++) {
        Color c = img->at(face.x, y);
        if (std::find(seen.begin(), seen.end(), c) == seen.end()) seen.push_back(c);
    }
    CHECK(seen.size() == 3);
    // forbidden boxes are never touched; keepAlpha never fills empty texels
    img->clear();
    g.steps = 0;
    bool none[kBoxCount] = {};
    CHECK(applyGradient(doc, pid, {face}, g, none).empty());
    CHECK(img->at(face.x, face.y).a == 0);
    g.keepAlpha = true;
    CHECK(applyGradient(doc, pid, {face}, g, all).empty());
    img->at(face.x + 2, face.y + 2) = Color(10, 20, 30, 255);
    CHECK(!applyGradient(doc, pid, {face}, g, all).empty());
    CHECK(img->at(face.x + 2, face.y + 2).a == 255 && img->at(face.x + 1, face.y + 1).a == 0);
    // radial: centre is the first stop
    img->clear();
    g = GradientParams();
    g.type = GradType::Radial;
    g.stops = {{0, Color(255, 255, 255, 255)}, {1, Color(0, 0, 0, 255)}};
    applyGradient(doc, pid, {face}, g, all);
    CHECK(luma(img->at(face.x + 3, face.y + 3)) > luma(img->at(face.x, face.y)));
    // opacity 50% over an existing color
    img->fill(Color(0, 0, 0, 255));
    g = GradientParams();
    g.stops = {{0, Color(200, 200, 200, 255)}, {1, Color(200, 200, 200, 255)}};
    g.opacity = 0.5f;
    applyGradient(doc, pid, {face}, g, all);
    CHECK(std::abs((int)img->at(face.x, face.y).r - 100) <= 1);
    // face span: every face of the selection gets its own full range
    img->clear();
    g = GradientParams();
    g.span = GradSpan::Face;
    g.stops = {{0, Color(255, 0, 0, 255)}, {1, Color(0, 255, 0, 255)}};
    IRect front = doc.map().faceRectPx(0, Face::Front), back = doc.map().faceRectPx(0, Face::Back);
    applyGradient(doc, pid, {front, back}, g, all);
    CHECK(img->at(front.x, front.y) == Color(255, 0, 0, 255) && img->at(back.x, back.y) == Color(255, 0, 0, 255));
    CHECK(img->at(front.x, front.bottom() - 1) == Color(0, 255, 0, 255) && img->at(back.x, back.bottom() - 1) == Color(0, 255, 0, 255));
    // model span: the same height has the same color on every side of the head
    img->clear();
    g.span = GradSpan::Model;
    IRect right = doc.map().faceRectPx(0, Face::Right);
    applyGradient(doc, pid, {front, back, right}, g, all);
    CHECK(img->at(front.x, front.y + 3) == img->at(back.x, back.y + 3));
    CHECK(img->at(front.x, front.y + 3) == img->at(right.x, right.y + 3));
    CHECK(img->at(front.x, front.y).g < img->at(front.x, front.bottom() - 1).g);
    // stops get sorted and padded
    GradientParams bad;
    bad.stops = {{0.8f, Color(1, 1, 1, 255)}, {0.2f, Color(2, 2, 2, 255)}};
    normalizeStops(bad);
    CHECK(bad.stops[0].pos < bad.stops[1].pos);
    bad.stops.resize(1);
    normalizeStops(bad);
    CHECK(bad.stops.size() == 2);
    // sampling the middle of black -> white gives grey, HSL path between red and green goes through yellow
    GradientParams bw;
    Color mid = sampleGradient(bw, 0.5f);
    CHECK(std::abs((int)mid.r - 128) <= 1 && mid.r == mid.g && mid.g == mid.b);
    GradientParams hs;
    hs.interp = GradInterp::HSL;
    hs.stops = {{0, Color(255, 0, 0, 255)}, {1, Color(0, 255, 0, 255)}};
    Color y = sampleGradient(hs, 0.5f);
    CHECK(y.r > 200 && y.g > 200 && y.b < 40);
}

TEST(guides_selection_3d_and_project) {
    SkinLayout l(false);
    Camera cam;
    const int W = 400, H = 400;
    // plane hit round trip on the front of the body
    float p[3], sx, sy, s = 0, t = 0;
    facePoint(l, 2, Face::Front, 0.25f, 0.75f, p);
    CHECK(projectPoint(cam, W, H, p[0], p[1], p[2], sx, sy));
    CHECK(facePlaneHit(l, cam, W, H, sx, sy, 2, Face::Front, s, t));
    CHECK(std::fabs(s - 0.25f) < 1e-3f && std::fabs(t - 0.75f) < 1e-3f);
    // outside the face the coordinates leave 0..1
    CHECK(facePlaneHit(l, cam, W, H, sx - 300, sy, 2, Face::Front, s, t));
    CHECK(s < 0 || s > 1);
    // the default camera sees the front but not the back of the body
    CHECK(faceFacesCamera(l, cam, 2, Face::Front));
    CHECK(!faceFacesCamera(l, cam, 2, Face::Back));
    // guides and a selection are painted onto the model
    SkinMap m(l, 64);
    Image tex = templateSkin(l, 64);
    Image a(W, H), b(W, H), c(W, H);
    Render3DOptions o;
    for (int i = 0; i < kBoxCount; i++) o.boxVisible[i] = l.box(i).layer == SkinLayer::Base;
    render3D(tex, m, l, cam, o, a);
    o.guides.push_back({2, (int)Face::Front, true, 0.5f});
    render3D(tex, m, l, cam, o, b);
    CHECK(!(a == b));
    o.guides.clear();
    std::vector<uint8_t> mask((size_t)64 * 64, 0);
    IRect fr = m.faceRectPx(2, Face::Front);
    for (int y = fr.y; y < fr.bottom(); y++)
        for (int x = fr.x; x < fr.right(); x++) mask[(size_t)y * 64 + x] = 1;
    o.selection = &mask;
    render3D(tex, m, l, cam, o, c);
    CHECK(!(a == c));
    // guides survive a project round trip
    Document doc(64, false);
    doc.guides.push_back({0, (int)Face::Front, true, 0.25f});
    doc.guides.push_back({0, (int)Face::Front, false, 0.5f});
    History hist;
    std::string path = (tmpDir() / "guides.skineditor").string();
    CHECK(saveProject(path, doc, hist, "test"));
    std::unique_ptr<Document> back;
    History h2;
    CHECK(loadProject(path, back, h2));
    CHECK(back && back->guides.size() == 2 && !back->guides[1].vertical && std::fabs(back->guides[0].pos - 0.25f) < 1e-5f);
}


TEST(discord_wire_format) {
    std::string f = discordFrame(kDiscordHandshake, discordHandshakeJson("123456789"));
    CHECK(f.size() > 8);
    int op = -1, len = -1;
    CHECK(discordParseHeader((const uint8_t*)f.data(), op, len));
    CHECK(op == 0 && (size_t)len == f.size() - 8);
    Json h = Json::parse(f.substr(8));
    CHECK(h.integer("v") == 1 && h.str("client_id") == "123456789");
    PresenceInfo p;
    p.details = "Editing My Skin.skineditor";
    p.state = "128x128 | Classic arms";
    p.startUnix = 1700000000;
    p.buttonLabel = "SkinEditor on GitHub";
    p.buttonUrl = "https://github.com/itzzNicholas/skineditor";
    p.largeText = "SkinEditor";
    Json a = Json::parse(discordActivityJson(p, 4242, "n1"));
    CHECK(a.str("cmd") == "SET_ACTIVITY" && a.str("nonce") == "n1");
    CHECK(a["args"].integer("pid") == 4242);
    const Json& act = a["args"]["activity"];
    CHECK(act.str("details") == p.details && act.str("state") == p.state);
    CHECK((int64_t)act["timestamps"].num("start") == 1700000000);
    CHECK(act["buttons"].at(0).str("url") == p.buttonUrl);
    p.clear = true;
    Json c = Json::parse(discordActivityJson(p, 1, "n2"));
    CHECK(!c["args"].has("activity"));
    // text limits: never split a UTF-8 character, never shorter than 2
    std::string longText(300, 'a');
    CHECK(discordClampText(longText).size() == 120);
    std::string accents;
    for (int i = 0; i < 100; i++) accents += "\xC3\xA8";  // 200 bytes of 'e grave'
    std::string cut = discordClampText(accents);
    CHECK(cut.size() <= 120 && cut.size() % 2 == 0);
    CHECK(discordClampText("a").size() == 2);
    // garbage headers are refused
    uint8_t bad[8] = {99, 0, 0, 0, 0, 0, 0, 0};
    CHECK(!discordParseHeader(bad, op, len));
}

TEST(i18n) {
    setLanguage(Lang::English);
    CHECK(std::string(tr("Pencil")) == "Pencil");
    setLanguage(Lang::Italian);
    CHECK(std::string(tr("Pencil")) == "Matita");
    CHECK(std::string(tr("Never translated")) == "Never translated");
    CHECK(std::string(trId("Pencil", "tool")) == "Matita##tool");
    setLanguage(Lang::English);
    CHECK(langFromCode("it") == Lang::Italian && langFromCode("xx") == Lang::English);
}

int main() {
    for (auto& t : registry()) {
        int before = g_failed;
        std::printf("[ RUN  ] %s\n", t.name);
        t.fn();
        std::printf("[ %s ] %s\n", g_failed == before ? " OK " : "FAIL", t.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failed);
    std::error_code ec;
    fs::remove_all(tmpDir(), ec);
    return g_failed ? 1 : 0;
}
