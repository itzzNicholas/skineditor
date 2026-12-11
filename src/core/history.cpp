#include "history.h"

#include <algorithm>
#include <ctime>

namespace sk {

bool sameStruct(const StructSnap& a, const StructSnap& b) {
    if (a.activePart != b.activePart || a.smartEnabled != b.smartEnabled ||
        a.smartStrength != b.smartStrength || a.slim != b.slim || a.parts.size() != b.parts.size())
        return false;
    for (size_t i = 0; i < a.parts.size(); i++) {
        const PartInfo &p = a.parts[i], &q = b.parts[i];
        if (p.id != q.id || p.name != q.name || p.opacity != q.opacity || p.smart != q.smart ||
            p.blend != q.blend)
            return false;
    }
    return true;
}

void History::reset() {
    s_ = State();
    Node root;
    root.id = 0;
    root.parent = -1;
    root.branch = 0;
    root.label = "Start";
    root.time = (int64_t)std::time(nullptr);
    s_.nodes[0] = root;
    Branch main;
    main.id = 0;
    main.name = "Main";
    main.forkNode = -1;
    s_.branches[0] = main;
}

const History::Node* History::node(int id) const {
    auto it = s_.nodes.find(id);
    return it == s_.nodes.end() ? nullptr : &it->second;
}
const History::Branch* History::branch(int id) const {
    auto it = s_.branches.find(id);
    return it == s_.branches.end() ? nullptr : &it->second;
}

bool History::needsFork() const {
    const Node* n = node(s_.head);
    return n && !n->children.empty();
}

bool History::commit(HistAction& a, const std::string& forkName) {
    if (a.empty()) return true;
    Node* h = &s_.nodes[s_.head];
    int branchId = h->branch;
    if (!h->children.empty()) {
        if (forkName.empty()) return false;
        Branch b;
        b.id = s_.nextBranch++;
        b.name = forkName;
        b.forkNode = s_.head;
        s_.branches[b.id] = b;
        branchId = b.id;
    }
    Node n;
    n.id = s_.nextNode++;
    n.parent = s_.head;
    n.branch = branchId;
    n.label = a.label;
    n.time = (int64_t)std::time(nullptr);
    n.patches = std::move(a.patches);
    n.hasStruct = a.hasStruct;
    n.sb = std::move(a.sb);
    n.sa = std::move(a.sa);
    s_.nodes[n.id] = std::move(n);
    Node& parent = s_.nodes[s_.head];
    parent.children.push_back(s_.nextNode - 1);
    s_.redoChild[s_.head] = s_.nextNode - 1;
    s_.head = s_.nextNode - 1;
    s_.currentBranch = branchId;
    return true;
}

bool History::canRedo() const {
    const Node* n = node(s_.head);
    return n && !n->children.empty();
}

void History::applyNode(Document& d, const Node& n, bool forward) {
    if (forward) {
        if (n.hasStruct) d.applyStruct(n.sa);
        for (const Patch& p : n.patches) d.applyPatch(p, true);
    } else {
        for (auto it = n.patches.rbegin(); it != n.patches.rend(); ++it) d.applyPatch(*it, false);
        if (n.hasStruct) d.applyStruct(n.sb);
    }
}

bool History::undo(Document& d) {
    if (!canUndo()) return false;
    const Node& n = s_.nodes[s_.head];
    applyNode(d, n, false);
    s_.redoChild[n.parent] = n.id;
    s_.head = n.parent;
    s_.currentBranch = s_.nodes[s_.head].branch;
    d.flush();
    return true;
}

bool History::redo(Document& d) {
    const Node* h = node(s_.head);
    if (!h || h->children.empty()) return false;
    int child = h->children.back();
    auto it = s_.redoChild.find(s_.head);
    if (it != s_.redoChild.end() && node(it->second)) child = it->second;
    const Node& n = s_.nodes[child];
    applyNode(d, n, true);
    s_.head = child;
    s_.currentBranch = n.branch;
    d.flush();
    return true;
}

std::vector<int> History::pathToRoot(int nodeId) const {
    std::vector<int> p;
    for (int id = nodeId; id >= 0;) {
        const Node* n = node(id);
        if (!n) break;
        p.push_back(id);
        id = n->parent;
    }
    return p;
}

bool History::onPathTo(int ancestor, int nodeId) const {
    for (int id : pathToRoot(nodeId))
        if (id == ancestor) return true;
    return false;
}

bool History::goTo(Document& d, int target) {
    if (!node(target)) return false;
    std::vector<int> a = pathToRoot(s_.head), b = pathToRoot(target);
    // lowest common ancestor
    int lca = 0;
    for (int id : a)
        if (std::find(b.begin(), b.end(), id) != b.end()) {
            lca = id;
            break;
        }
    while (s_.head != lca) undo(d);
    std::vector<int> down;
    for (int id : b) {
        if (id == lca) break;
        down.push_back(id);
    }
    std::reverse(down.begin(), down.end());
    for (int id : down) {
        const Node& n = s_.nodes[id];
        applyNode(d, n, true);
        s_.redoChild[n.parent] = id;
        s_.head = id;
        s_.currentBranch = n.branch;
    }
    d.flush();
    return true;
}

std::vector<int> History::nodesOfBranch(int branchId) const {
    std::vector<int> v;
    for (auto& kv : s_.nodes)
        if (kv.second.branch == branchId && kv.first != 0) v.push_back(kv.first);
    return v;
}

int History::branchTip(int branchId) const {
    auto v = nodesOfBranch(branchId);
    if (!v.empty()) return v.back();
    const Branch* b = branch(branchId);
    return b && b->forkNode >= 0 ? b->forkNode : 0;
}

bool History::goToBranchTip(Document& d, int branchId) { return goTo(d, branchTip(branchId)); }

bool History::canDeleteBranch(int branchId) const {
    if (branchId == 0 || !branch(branchId)) return false;
    auto mine = nodesOfBranch(branchId);
    // the current position must not be on this road
    for (int id : mine)
        if (onPathTo(id, s_.head)) return false;
    // no other road may fork from one of its nodes
    for (auto& kv : s_.branches)
        if (kv.first != branchId && std::find(mine.begin(), mine.end(), kv.second.forkNode) != mine.end())
            return false;
    return true;
}

bool History::deleteBranch(int branchId) {
    if (!canDeleteBranch(branchId)) return false;
    auto mine = nodesOfBranch(branchId);
    for (int id : mine) {
        int parent = s_.nodes[id].parent;
        auto pit = s_.nodes.find(parent);
        if (pit != s_.nodes.end()) {
            auto& ch = pit->second.children;
            ch.erase(std::remove(ch.begin(), ch.end(), id), ch.end());
        }
        s_.redoChild.erase(id);
        for (auto it = s_.redoChild.begin(); it != s_.redoChild.end();)
            it = (it->second == id) ? s_.redoChild.erase(it) : std::next(it);
        s_.nodes.erase(id);
    }
    s_.branches.erase(branchId);
    return true;
}

bool History::renameBranch(int branchId, const std::string& name) {
    auto it = s_.branches.find(branchId);
    if (it == s_.branches.end() || name.empty()) return false;
    it->second.name = name;
    return true;
}

size_t History::memoryBytes() const {
    size_t total = 0;
    for (auto& kv : s_.nodes)
        for (auto& p : kv.second.patches)
            total += (p.before.px.size() + p.after.px.size()) * sizeof(Color);
    return total;
}

// ---- EditCapture ----------------------------------------------------------------------------

EditCapture::EditCapture(const Document& d, std::vector<int> partIds, bool trackStruct)
    : ids_(std::move(partIds)), trackStruct_(trackStruct) {
    for (int id : ids_) {
        const Image* img = d.partImage(id);
        before_.push_back(img ? *img : Image());
    }
    if (trackStruct_) sb_ = d.captureStruct();
}

HistAction EditCapture::finish(const Document& d, const std::string& label) const {
    HistAction a;
    a.label = label;
    for (size_t k = 0; k < ids_.size(); k++) {
        const Image* now = d.partImage(ids_[k]);
        const Image& was = before_[k];
        if (!now || !was.valid() || now->w != was.w || now->h != was.h) continue;
        int x0 = now->w, y0 = now->h, x1 = -1, y1 = -1;
        for (int y = 0; y < now->h; y++) {
            const Color* a0 = &now->at(0, y);
            const Color* b0 = &was.at(0, y);
            for (int x = 0; x < now->w; x++)
                if (a0[x] != b0[x]) {
                    x0 = std::min(x0, x);
                    x1 = std::max(x1, x);
                    y0 = std::min(y0, y);
                    y1 = std::max(y1, y);
                }
        }
        if (x1 < 0) continue;
        Patch p;
        p.partId = ids_[k];
        p.r = IRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
        p.before = was.crop(p.r);
        p.after = now->crop(p.r);
        a.patches.push_back(std::move(p));
    }
    if (trackStruct_) {
        StructSnap sa = d.captureStruct();
        if (!sameStruct(sa, sb_)) {
            a.hasStruct = true;
            a.sb = sb_;
            a.sa = std::move(sa);
        }
    }
    return a;
}

}  // namespace sk
