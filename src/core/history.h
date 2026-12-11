// BetterUndo: a non-destructive history tree. Going back and editing again forks a new named
// "Road" (branch); nothing is ever discarded unless the user deletes it by hand.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "document.h"

namespace sk {

struct HistAction {
    std::string label;
    std::vector<Patch> patches;
    bool hasStruct = false;
    StructSnap sb, sa;
    bool empty() const { return patches.empty() && !hasStruct; }
};

bool sameStruct(const StructSnap& a, const StructSnap& b);

class History {
public:
    struct Node {
        int id = 0;
        int parent = -1;
        int branch = 0;
        std::string label;
        int64_t time = 0;
        std::vector<Patch> patches;
        bool hasStruct = false;
        StructSnap sb, sa;
        std::vector<int> children;
    };
    struct Branch {
        int id = 0;
        std::string name;
        int forkNode = -1;  // node this road forks from (-1 for the main road)
    };
    struct State {
        std::map<int, Node> nodes;
        std::map<int, Branch> branches;
        int head = 0;
        int currentBranch = 0;
        int nextNode = 1;
        int nextBranch = 1;
        std::map<int, int> redoChild;  // node -> child to follow on redo
    };

    History() { reset(); }
    void reset();

    int head() const { return s_.head; }
    int currentBranch() const { return s_.currentBranch; }
    const Node* node(int id) const;
    const Branch* branch(int id) const;
    const std::map<int, Node>& nodes() const { return s_.nodes; }
    const std::map<int, Branch>& branches() const { return s_.branches; }
    const State& state() const { return s_; }
    void setState(State st) { s_ = std::move(st); }

    // True when the next edit would start a new road (head already has later actions).
    bool needsFork() const;
    // Records an action that has *already been applied* to the document. If a new road is
    // needed `forkName` must be non-empty, otherwise nothing is recorded and false is returned.
    // On success the action is moved into the history; if refused it is left untouched.
    bool commit(HistAction& a, const std::string& forkName = "");
    bool commit(HistAction&& a, const std::string& forkName = "") { return commit(a, forkName); }

    bool canUndo() const { return s_.head != 0; }
    bool canRedo() const;
    bool undo(Document& d);
    bool redo(Document& d);
    bool goTo(Document& d, int nodeId);
    bool goToBranchTip(Document& d, int branchId);

    // Utility for the UI
    std::vector<int> pathToRoot(int nodeId) const;  // nodeId, parent, ..., 0
    bool onPathTo(int ancestor, int nodeId) const;  // is `ancestor` on the root->nodeId path
    std::vector<int> nodesOfBranch(int branchId) const;  // creation order
    int branchTip(int branchId) const;  // last node of a road (its fork node if empty)
    bool canDeleteBranch(int branchId) const;
    bool deleteBranch(int branchId);
    bool renameBranch(int branchId, const std::string& name);
    size_t memoryBytes() const;

private:
    void applyNode(Document& d, const Node& n, bool forward);
    State s_;
};

// Captures "before" images of parts (and optionally the structure) so that the finished edit
// can be turned into minimal patches.
class EditCapture {
public:
    EditCapture(const Document& d, std::vector<int> partIds, bool trackStruct);
    HistAction finish(const Document& d, const std::string& label) const;

private:
    std::vector<int> ids_;
    std::vector<Image> before_;
    bool trackStruct_;
    StructSnap sb_;
};

}  // namespace sk
