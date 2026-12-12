#include "project_io.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

#include "json.h"

namespace sk {

namespace fs = std::filesystem;

namespace {

constexpr uint32_t kFormatVersion = 1;

struct BlobSet {
    std::vector<std::vector<uint8_t>> blobs;
    int add(const Image& img) {
        blobs.push_back(encodePNG(img));
        return (int)blobs.size() - 1;
    }
};

void put32(std::vector<uint8_t>& o, uint32_t v) {
    for (int i = 0; i < 4; i++) o.push_back((uint8_t)(v >> (8 * i)));
}
void put64(std::vector<uint8_t>& o, uint64_t v) {
    for (int i = 0; i < 8; i++) o.push_back((uint8_t)(v >> (8 * i)));
}

bool writeContainer(const std::string& path, const char magic[4], const Json& header,
                    const BlobSet& blobs, std::string* err) {
    std::vector<uint8_t> out;
    out.insert(out.end(), magic, magic + 4);
    put32(out, kFormatVersion);
    std::string js = header.dump(false);
    put64(out, js.size());
    out.insert(out.end(), js.begin(), js.end());
    put32(out, (uint32_t)blobs.blobs.size());
    for (auto& b : blobs.blobs) {
        put64(out, b.size());
        out.insert(out.end(), b.begin(), b.end());
    }
    const char endMark[4] = {'E', 'N', 'D', '!'};
    out.insert(out.end(), endMark, endMark + 4);

    fs::path p = fs::u8path(path);
    std::error_code ec;
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) {
            if (err) *err = "Cannot write to this location.";
            return false;
        }
        f.write((const char*)out.data(), (std::streamsize)out.size());
        if (!f) {
            if (err) *err = "Writing the file failed (disk full?).";
            return false;
        }
    }
    fs::rename(tmp, p, ec);
    if (ec) {
        fs::remove(p, ec);
        ec.clear();
        fs::rename(tmp, p, ec);
        if (ec) {
            if (err) *err = "Could not replace the existing file.";
            return false;
        }
    }
    return true;
}

struct Container {
    Json header;
    std::vector<std::pair<size_t, size_t>> blobs;  // offset, size inside data
    std::vector<uint8_t> data;
};

uint64_t get64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v |= (uint64_t)p[i] << (8 * i);
    return v;
}
uint32_t get32(const uint8_t* p) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v |= (uint32_t)p[i] << (8 * i);
    return v;
}

bool readContainer(const std::string& path, const char magic[4], Container& c, std::string* err) {
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f) {
        if (err) *err = "Cannot open the file.";
        return false;
    }
    c.data.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const auto& d = c.data;
    if (d.size() < 4 + 4 + 8 + 4 + 4 || std::memcmp(d.data(), magic, 4) != 0) {
        if (err) *err = "This is not a valid SkinEditor file.";
        return false;
    }
    uint32_t ver = get32(&d[4]);
    if (ver > kFormatVersion) {
        if (err) *err = "This file was made with a newer version of SkinEditor. Please update the app.";
        return false;
    }
    uint64_t jl = get64(&d[8]);
    size_t pos = 16;
    if (jl > d.size() - pos) {
        if (err) *err = "The file is truncated.";
        return false;
    }
    bool ok = false;
    c.header = Json::parse(std::string((const char*)&d[pos], (size_t)jl), &ok);
    if (!ok) {
        if (err) *err = "The file header is damaged.";
        return false;
    }
    pos += (size_t)jl;
    if (pos + 4 > d.size()) return false;
    uint32_t n = get32(&d[pos]);
    pos += 4;
    for (uint32_t i = 0; i < n; i++) {
        if (pos + 8 > d.size()) {
            if (err) *err = "The file is truncated.";
            return false;
        }
        uint64_t len = get64(&d[pos]);
        pos += 8;
        if (len > d.size() - pos) {
            if (err) *err = "The file is truncated.";
            return false;
        }
        c.blobs.emplace_back(pos, (size_t)len);
        pos += (size_t)len;
    }
    if (pos + 4 > d.size() || std::memcmp(&d[pos], "END!", 4) != 0) {
        if (err) *err = "The file is incomplete.";
        return false;
    }
    return true;
}

bool blobImage(const Container& c, int idx, Image& out) {
    if (idx < 0 || (size_t)idx >= c.blobs.size()) return false;
    return decodeImage(&c.data[c.blobs[idx].first], c.blobs[idx].second, out);
}

Json structToJson(const StructSnap& s) {
    Json j = Json::object();
    Json parts = Json::array();
    for (auto& p : s.parts) {
        Json o = Json::object();
        o.set("id", p.id);
        o.set("name", p.name);
        o.set("opacity", (double)p.opacity);
        o.set("smart", p.smart);
        o.set("blend", (int)p.blend);
        parts.push(o);
    }
    j.set("parts", parts);
    j.set("active", s.activePart);
    j.set("smartEnabled", s.smartEnabled);
    j.set("smartStrength", (double)s.smartStrength);
    j.set("slim", s.slim);
    return j;
}

StructSnap structFromJson(const Json& j) {
    StructSnap s;
    for (auto& o : j["parts"].items()) {
        PartInfo p;
        p.id = o.integer("id");
        p.name = o.str("name", "Part");
        p.opacity = (float)o.num("opacity", 1.0);
        p.smart = o.boolean("smart", true);
        int bm = o.integer("blend", 0);
        p.blend = (BlendMode)std::min(std::max(bm, 0), kBlendModeCount - 1);
        s.parts.push_back(p);
    }
    s.activePart = j.integer("active");
    s.smartEnabled = j.boolean("smartEnabled");
    s.smartStrength = (float)j.num("smartStrength", 0.5);
    s.slim = j.boolean("slim");
    return s;
}

}  // namespace

// ---- Project --------------------------------------------------------------------------------

bool saveProject(const std::string& path, const Document& doc, const History& hist,
                 const std::string& appVersion, std::string* err) {
    BlobSet blobs;
    Json h = Json::object();
    h.set("type", "skineditor-project");
    h.set("format", (int)kFormatVersion);
    h.set("app", appVersion);
    h.set("name", doc.name);
    h.set("res", doc.res());
    h.set("slim", doc.slim());
    h.set("smartEnabled", doc.smartEnabled);
    h.set("smartStrength", (double)doc.smartStrength);
    h.set("activePart", doc.activePart);
    h.set("nextPartId", doc.nextPartId);

    Json parts = Json::array();
    for (auto& p : doc.parts) {
        Json o = Json::object();
        o.set("id", p.id);
        o.set("name", p.name);
        o.set("opacity", (double)p.opacity);
        o.set("smart", p.smart);
        o.set("blend", (int)p.blend);
        o.set("visible", p.visible);
        parts.push(o);
    }
    h.set("parts", parts);

    Json pool = Json::array();
    for (auto& kv : doc.pool) {
        Json o = Json::object();
        o.set("id", kv.first);
        o.set("blob", blobs.add(kv.second));
        pool.push(o);
    }
    h.set("pool", pool);

    Json view = Json::object();
    Json lv = Json::array(), bv = Json::array();
    for (int i = 0; i < 2; i++) lv.push(doc.view.layerVisible[i]);
    for (int i = 0; i < kBodyPartCount; i++) bv.push(doc.view.bodyVisible[i]);
    view.set("layers", lv);
    view.set("body", bv);
    view.set("activeLayer", (int)doc.view.activeLayer);
    h.set("view", view);
    Json gl = Json::array();
    for (auto& g : doc.guides) {
        Json o = Json::object();
        o.set("box", g.box);
        o.set("face", g.face);
        o.set("v", g.vertical);
        o.set("pos", (double)g.pos);
        gl.push(o);
    }
    h.set("guides", gl);

    const History::State& st = hist.state();
    Json hj = Json::object();
    hj.set("head", st.head);
    hj.set("currentBranch", st.currentBranch);
    hj.set("nextNode", st.nextNode);
    hj.set("nextBranch", st.nextBranch);
    Json branches = Json::array();
    for (auto& kv : st.branches) {
        Json o = Json::object();
        o.set("id", kv.second.id);
        o.set("name", kv.second.name);
        o.set("fork", kv.second.forkNode);
        branches.push(o);
    }
    hj.set("branches", branches);
    Json nodes = Json::array();
    for (auto& kv : st.nodes) {
        const History::Node& n = kv.second;
        Json o = Json::object();
        o.set("id", n.id);
        o.set("parent", n.parent);
        o.set("branch", n.branch);
        o.set("label", n.label);
        o.set("time", (double)n.time);
        Json patches = Json::array();
        for (auto& p : n.patches) {
            Json pj = Json::object();
            pj.set("part", p.partId);
            pj.set("x", p.r.x);
            pj.set("y", p.r.y);
            pj.set("w", p.r.w);
            pj.set("h", p.r.h);
            pj.set("b0", blobs.add(p.before));
            pj.set("b1", blobs.add(p.after));
            patches.push(pj);
        }
        o.set("patches", patches);
        if (n.hasStruct) {
            o.set("sb", structToJson(n.sb));
            o.set("sa", structToJson(n.sa));
        }
        nodes.push(o);
    }
    hj.set("nodes", nodes);
    Json redo = Json::array();
    for (auto& kv : st.redoChild) {
        Json pr = Json::array();
        pr.push(kv.first);
        pr.push(kv.second);
        redo.push(pr);
    }
    hj.set("redo", redo);
    h.set("history", hj);
    return writeContainer(path, "SKED", h, blobs, err);
}

bool loadProject(const std::string& path, std::unique_ptr<Document>& out, History& hist,
                 std::string* err) {
    Container c;
    if (!readContainer(path, "SKED", c, err)) return false;
    const Json& h = c.header;
    if (h.str("type") != "skineditor-project") {
        if (err) *err = "This is not a SkinEditor project.";
        return false;
    }
    int res = h.integer("res");
    if (!isValidSkinRes(res)) {
        if (err) *err = "The project has an unsupported resolution.";
        return false;
    }
    auto doc = std::make_unique<Document>(res, h.boolean("slim"));
    doc->parts.clear();
    doc->pool.clear();
    doc->name = h.str("name", "Untitled");
    doc->smartEnabled = h.boolean("smartEnabled");
    doc->smartStrength = (float)h.num("smartStrength", 0.5);
    for (auto& o : h["pool"].items()) {
        Image img;
        if (!blobImage(c, o.integer("blob", -1), img) || img.w != res || img.h != res) {
            if (err) *err = "A part image in the file is damaged.";
            return false;
        }
        doc->pool[o.integer("id")] = std::move(img);
    }
    int maxId = 0;
    for (auto& o : h["parts"].items()) {
        PartInfo p;
        p.id = o.integer("id");
        p.name = o.str("name", "Part");
        p.opacity = (float)o.num("opacity", 1.0);
        p.smart = o.boolean("smart", true);
        int bm = o.integer("blend", 0);
        p.blend = (BlendMode)std::min(std::max(bm, 0), kBlendModeCount - 1);
        p.visible = o.boolean("visible", true);
        if (!doc->pool.count(p.id)) {
            if (err) *err = "A part is missing its image.";
            return false;
        }
        doc->parts.push_back(p);
    }
    for (auto& kv : doc->pool) maxId = std::max(maxId, kv.first);
    doc->nextPartId = std::max(h.integer("nextPartId", 1), maxId + 1);
    if (doc->parts.empty()) {
        if (err) *err = "The project has no parts.";
        return false;
    }
    doc->activePart = h.integer("activePart");
    if (doc->indexOf(doc->activePart) < 0) doc->activePart = doc->parts.back().id;
    const Json& v = h["view"];
    for (int i = 0; i < 2; i++) doc->view.layerVisible[i] = v["layers"].at(i).asBool(true);
    for (int i = 0; i < kBodyPartCount; i++) doc->view.bodyVisible[i] = v["body"].at(i).asBool(true);
    doc->view.activeLayer = v.integer("activeLayer") == 1 ? SkinLayer::Outer : SkinLayer::Base;
    for (auto& o : h["guides"].items()) {
        Guide g;
        g.box = o.integer("box");
        g.face = o.integer("face");
        g.vertical = o.boolean("v", true);
        g.pos = (float)o.num("pos", 0.5);
        if (g.box >= 0 && g.box < kBoxCount && g.face >= 0 && g.face < kFaceCount && g.pos >= 0 && g.pos <= 1) doc->guides.push_back(g);
    }

    History::State st;
    const Json& hj = h["history"];
    st.nodes.clear();
    st.branches.clear();
    for (auto& o : hj["branches"].items()) {
        History::Branch b;
        b.id = o.integer("id");
        b.name = o.str("name", "Road");
        b.forkNode = o.integer("fork", -1);
        st.branches[b.id] = b;
    }
    for (auto& o : hj["nodes"].items()) {
        History::Node n;
        n.id = o.integer("id");
        n.parent = o.integer("parent", -1);
        n.branch = o.integer("branch");
        n.label = o.str("label");
        n.time = (int64_t)o.num("time");
        for (auto& pj : o["patches"].items()) {
            Patch p;
            p.partId = pj.integer("part");
            p.r = IRect(pj.integer("x"), pj.integer("y"), pj.integer("w"), pj.integer("h"));
            if (!blobImage(c, pj.integer("b0", -1), p.before) || !blobImage(c, pj.integer("b1", -1), p.after) ||
                p.before.w != p.r.w || p.before.h != p.r.h || p.after.w != p.r.w || p.after.h != p.r.h) {
                if (err) *err = "The history in the file is damaged.";
                return false;
            }
            n.patches.push_back(std::move(p));
        }
        if (o.has("sb") && o.has("sa")) {
            n.hasStruct = true;
            n.sb = structFromJson(o["sb"]);
            n.sa = structFromJson(o["sa"]);
        }
        st.nodes[n.id] = std::move(n);
    }
    if (st.nodes.empty() || !st.nodes.count(0) || !st.branches.count(0)) {
        // a project without history is fine: start a fresh one
        hist.reset();
    } else {
        for (auto& kv : st.nodes) {
            int par = kv.second.parent;
            if (par >= 0) {
                auto it = st.nodes.find(par);
                if (it == st.nodes.end()) {
                    if (err) *err = "The history tree in the file is inconsistent.";
                    return false;
                }
                it->second.children.push_back(kv.first);
            }
        }
        st.head = hj.integer("head");
        if (!st.nodes.count(st.head)) st.head = 0;
        st.currentBranch = st.nodes[st.head].branch;
        st.nextNode = hj.integer("nextNode", 1);
        st.nextBranch = hj.integer("nextBranch", 1);
        for (auto& kv : st.nodes) st.nextNode = std::max(st.nextNode, kv.first + 1);
        for (auto& kv : st.branches) st.nextBranch = std::max(st.nextBranch, kv.first + 1);
        for (auto& pr : hj["redo"].items()) st.redoChild[(int)pr.at(0).asNumber()] = (int)pr.at(1).asNumber();
        hist.setState(std::move(st));
    }
    doc->recompositeAll();
    out = std::move(doc);
    return true;
}

// ---- Presets --------------------------------------------------------------------------------

bool savePreset(const std::string& path, const Preset& p, std::string* err) {
    BlobSet blobs;
    Json h = Json::object();
    h.set("type", "skineditor-preset");
    h.set("format", (int)kFormatVersion);
    h.set("name", p.name);
    h.set("res", p.res);
    h.set("slim", p.slim);
    Json pcs = Json::array();
    for (auto& pc : p.pieces) {
        Json o = Json::object();
        o.set("x", pc.r.x);
        o.set("y", pc.r.y);
        o.set("w", pc.r.w);
        o.set("h", pc.r.h);
        o.set("blob", blobs.add(pc.img));
        pcs.push(o);
    }
    h.set("pieces", pcs);
    return writeContainer(path, "SKPR", h, blobs, err);
}

bool loadPreset(const std::string& path, Preset& p, std::string* err) {
    Container c;
    if (!readContainer(path, "SKPR", c, err)) return false;
    const Json& h = c.header;
    if (h.str("type") != "skineditor-preset") {
        if (err) *err = "This is not a SkinEditor preset.";
        return false;
    }
    p = Preset();
    p.name = h.str("name", "Preset");
    p.res = h.integer("res", 64);
    p.slim = h.boolean("slim");
    if (!isValidSkinRes(p.res)) {
        if (err) *err = "The preset has an unsupported resolution.";
        return false;
    }
    for (auto& o : h["pieces"].items()) {
        PresetPiece pc;
        pc.r = IRect(o.integer("x"), o.integer("y"), o.integer("w"), o.integer("h"));
        if (!blobImage(c, o.integer("blob", -1), pc.img) || pc.img.w != pc.r.w || pc.img.h != pc.r.h) {
            if (err) *err = "The preset image data is damaged.";
            return false;
        }
        p.pieces.push_back(std::move(pc));
    }
    return true;
}

Preset makePreset(const std::string& name, const Document& doc, const Image& source,
                  const std::vector<IRect>& rects) {
    Preset p;
    p.name = name;
    p.res = doc.res();
    p.slim = doc.slim();
    for (auto& r0 : rects) {
        IRect r = r0.intersect(source.bounds());
        if (r.empty()) continue;
        PresetPiece pc;
        pc.r = r;
        pc.img = source.crop(r);
        p.pieces.push_back(std::move(pc));
    }
    return p;
}

PresetPlacement placePreset(const Preset& p, int docRes, bool docSlim) {
    PresetPlacement out;
    out.layer = Image(docRes, docRes);
    out.fromRes = p.res;
    out.toRes = docRes;
    out.resized = p.res != docRes;
    out.slimMismatch = p.slim != docSlim;
    for (auto& pc : p.pieces) {
        if (!out.resized) {
            out.layer.copyFrom(pc.img, pc.r.x, pc.r.y);
            continue;
        }
        double f = (double)docRes / p.res;
        int x0 = (int)std::lround(pc.r.x * f), y0 = (int)std::lround(pc.r.y * f);
        int x1 = (int)std::lround((pc.r.x + pc.r.w) * f), y1 = (int)std::lround((pc.r.y + pc.r.h) * f);
        int w = std::max(1, x1 - x0), h = std::max(1, y1 - y0);
        Image scaled = resizeImage(pc.img, w, h, true);
        out.layer.copyFrom(scaled, x0, y0);
    }
    return out;
}

std::string sanitizeFileName(const std::string& name) {
    std::string s;
    for (unsigned char c : name) {
        if (c < 32 || std::strchr("<>:\"/\\|?*", c)) s += '_';
        else s += (char)c;
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    size_t st = s.find_first_not_of(' ');
    s = st == std::string::npos ? "" : s.substr(st);
    if (s.empty()) s = "untitled";
    return s.substr(0, 80);
}

// ---- Export ---------------------------------------------------------------------------------

Image exportSkin(const Document& doc, int size, bool smooth) {
    return resizeImage(doc.composite(), size, size, smooth);
}

int exportSkinSizes(const Document& doc, const std::string& dir, const std::string& baseName,
                    const std::vector<int>& sizes, bool smooth, std::vector<std::string>* written) {
    int n = 0;
    std::set<int> done;
    std::string base = sanitizeFileName(baseName);
    for (int s : sizes) {
        if (s < 1 || !done.insert(s).second) continue;
        Image img = exportSkin(doc, s, smooth);
        fs::path p = fs::u8path(dir) / fs::u8path(base + "_" + std::to_string(s) + ".png");
        if (savePNG(p.u8string(), img)) {
            n++;
            if (written) written->push_back(p.u8string());
        }
    }
    return n;
}

}  // namespace sk
