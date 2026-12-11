// BetterUndo window: every action, grouped by Road. Click a step to travel there.
#include <algorithm>
#include <cmath>
#include <ctime>

#include "app.h"

namespace sk {

namespace {

// Text that looks out of focus: several faint copies around the real position.
void blurredText(ImDrawList* dl, ImVec2 p, ImU32 baseCol, const char* text, float spread) {
    ImVec4 c = ImGui::ColorConvertU32ToFloat4(baseCol);
    const ImVec2 offs[] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-0.7f, -0.7f}, {0.7f, 0.7f}, {-0.7f, 0.7f}, {0.7f, -0.7f}};
    ImU32 faint = ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * 0.22f));
    for (auto& o : offs) dl->AddText(ImVec2(p.x + o.x * spread, p.y + o.y * spread), faint, text);
}

std::string clockText(int64_t t) {
    std::time_t tt = (std::time_t)t;
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &tt);
#else
    localtime_r(&tt, &tmv);
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%H:%M:%S", &tmv);
    return buf;
}

}  // namespace

void App::drawHistoryWindow() {
    if (!showHistory_) return;
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f - S(120), vp->WorkPos.y + S(80)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(S(340), S(520)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(S(260), S(220)), ImVec2(S(700), S(2000)));
    std::string title = std::string(tr("BetterUndo")) + "###betterundo";
    if (!ImGui::Begin(title.c_str(), &showHistory_, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    setAnchor("history", ImGui::GetWindowPos(), ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth(), ImGui::GetWindowPos().y + ImGui::GetWindowHeight()));

    // --- top bar
    if (!hist_.canUndo()) ImGui::BeginDisabled();
    if (ImGui::Button(tr("< Undo"))) doUndo();
    if (!hist_.canUndo()) ImGui::EndDisabled();
    ImGui::SameLine();
    if (!hist_.canRedo()) ImGui::BeginDisabled();
    if (ImGui::Button(tr("Redo >"))) doRedo();
    if (!hist_.canRedo()) ImGui::EndDisabled();
    ImGui::SameLine();
    if (cfg_.roads) ImGui::TextDisabled("%d %s", (int)hist_.nodes().size() - 1, tr("steps"));
    ImGui::SameLine();
    if (ImGui::Checkbox(trId("Roads", "roadsonoff"), &cfg_.roads)) saveSettings();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("Roads keep every alternative version when you edit from the past. Off: they are created silently, without asking for a name."));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextWrapped("%s", cfg_.roads ? tr("Click a step to go back to it. Blurred steps are in the future: click to redo them. Editing from the past starts a new Road; nothing is ever deleted.")
                                        : tr("Click a step to go back to it. Blurred steps are in the future: click to redo them. Nothing is ever deleted."));
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::Separator();

    const int head = hist_.head();
    const int curBranch = hist_.currentBranch();
    ImGui::BeginChild("##histlist", ImVec2(0, 0), false);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Order roads: main first, then in creation order. The current road is highlighted.
    std::vector<int> roads;
    for (auto& kv : hist_.branches()) roads.push_back(kv.first);
    int goTo = -1, deleteRoad = -1;
    bool scrollToHead = lastHistHead_ != head;
    lastHistHead_ = head;

    auto drawNode = [&](int id) {
            const History::Node* n = hist_.node(id);
            if (!n) return;
            ImGui::PushID(id);
            bool isHead = id == head;
            bool onPath = hist_.onPathTo(id, head);       // already applied (an ancestor of head or head itself)
            bool future = !onPath && hist_.onPathTo(head, id);  // reachable by redo from here
            ImVec2 p = ImGui::GetCursorScreenPos();
            float rh = ImGui::GetTextLineHeight() + S(8);
            ImVec2 sz(ImGui::GetContentRegionAvail().x, rh);
            ImGui::InvisibleButton("##node", sz);
            bool hov = ImGui::IsItemHovered();
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !isHead) goTo = id;
            if (isHead && scrollToHead) ImGui::SetScrollHereY(0.5f);
            ImU32 bg = isHead ? IM_COL32(60, 150, 110, 200) : hov ? IM_COL32(70, 78, 96, 255) : IM_COL32(0, 0, 0, 0);
            if (bg & 0xFF000000) dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + rh), bg, S(4));
            // timeline dot
            ImVec2 dc(p.x + S(14), p.y + rh * 0.5f);
            ImU32 dot = isHead ? IM_COL32(255, 255, 255, 255) : onPath ? IM_COL32(110, 230, 175, 255) : future ? IM_COL32(150, 160, 180, 90) : IM_COL32(120, 128, 150, 200);
            dl->AddCircleFilled(dc, S(4), dot);
            dl->AddLine(ImVec2(dc.x, p.y), ImVec2(dc.x, p.y + rh), IM_COL32(110, 120, 140, 90));
            std::string label = tr(n->label.c_str());
            ImVec2 tp(p.x + S(30), p.y + 4 * ui_);
            ImU32 tc = isHead ? IM_COL32(255, 255, 255, 255) : onPath ? IM_COL32(225, 232, 240, 255) : IM_COL32(190, 198, 215, 255);
            if (future) {
                blurredText(dl, tp, tc, label.c_str(), S(1.3f));
            } else {
                dl->AddText(tp, tc, label.c_str());
            }
            std::string tm = clockText(n->time);
            ImVec2 ts = ImGui::CalcTextSize(tm.c_str());
            dl->AddText(ImVec2(p.x + sz.x - ts.x - S(8), tp.y), IM_COL32(140, 150, 170, future ? 90 : 200), tm.c_str());
            if (hov) {
                ImGui::BeginTooltip();
                ImGui::Text("%s", label.c_str());
                ImGui::TextDisabled("%s", isHead ? tr("You are here") : future ? tr("Click to redo up to here") : onPath ? tr("Click to go back to here") : tr("Click to jump to this step on another Road"));
                ImGui::EndTooltip();
            }
            ImGui::PopID();
    };

    if (!cfg_.roads) {
        // Roads are off: show one straight line (the current path plus what can be redone).
        // Other Roads that already exist are kept safe and come back when Roads are enabled.
        std::vector<int> line = hist_.pathToRoot(head);
        std::reverse(line.begin(), line.end());
        int cur = head;
        for (int guard = 0; guard < 100000; guard++) {
            const History::Node* n = hist_.node(cur);
            if (!n || n->children.empty()) break;
            auto it = hist_.state().redoChild.find(cur);
            int nx = it != hist_.state().redoChild.end() ? it->second : n->children.back();
            line.push_back(nx);
            cur = nx;
        }
        for (int id : line) drawNode(id);
        if (hist_.branches().size() > 1) {
            ImGui::Spacing();
            ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", tr("Other Roads exist and are safe. Turn Roads on to see them.")); ImGui::PopTextWrapPos();
        }
        roads.clear();
    }
    for (int rid : roads) {
        const History::Branch* br = hist_.branch(rid);
        if (!br) continue;
        ImGui::PushID(rid + 1000);
        bool isCur = rid == curBranch;
        // Road header
        ImVec2 hp = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        float hh = ImGui::GetFrameHeight();
        dl->AddRectFilled(hp, ImVec2(hp.x + w, hp.y + hh), isCur ? IM_COL32(38, 90, 70, 255) : IM_COL32(44, 48, 58, 255), S(4));
        if (renameRoad_ == rid) {
            ImGui::SetCursorScreenPos(ImVec2(hp.x + S(4), hp.y));
            ImGui::SetNextItemWidth(w - S(60));
            if (ImGui::IsWindowAppearing() || renameRoadFocus_) {
                ImGui::SetKeyboardFocusHere();
                renameRoadFocus_ = false;
            }
            bool enter = ImGui::InputText("##rr", roadBuf_, sizeof roadBuf_, ImGuiInputTextFlags_EnterReturnsTrue);
            if (enter || (ImGui::IsItemDeactivated() && !ImGui::IsItemDeactivatedAfterEdit())) {
                if (roadBuf_[0]) hist_.renameBranch(rid, roadBuf_);
                renameRoad_ = -1;
            }
        } else {
            ImGui::SetCursorScreenPos(ImVec2(hp.x + S(8), hp.y + (hh - ImGui::GetTextLineHeight()) * 0.5f));
            std::string head1 = std::string(tr("Road")) + ": " + tr(br->name.c_str());
            ImGui::TextColored(isCur ? ImVec4(0.6f, 1.0f, 0.8f, 1) : ImVec4(0.85f, 0.88f, 0.95f, 1), "%s", head1.c_str());
            ImGui::SetCursorScreenPos(ImVec2(hp.x + w - S(66), hp.y));
            if (ImGui::SmallButton("Aa")) {
                renameRoad_ = rid;
                renameRoadFocus_ = true;
                std::snprintf(roadBuf_, sizeof roadBuf_, "%s", br->name.c_str());
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Rename this Road"));
            ImGui::SameLine();
            bool canDel = hist_.canDeleteBranch(rid);
            if (!canDel) ImGui::BeginDisabled();
            if (ImGui::SmallButton("x")) deleteRoad = rid;
            if (!canDel) ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", rid == 0 ? tr("The main Road cannot be deleted") : canDel ? tr("Delete this Road (only you can do this, never automatic)") : tr("You cannot delete the Road you are on, or one that other Roads start from"));
        }
        ImGui::SetCursorScreenPos(ImVec2(hp.x, hp.y + hh + S(2)));

        // Steps. The main road also shows the "Start" node.
        std::vector<int> ids;
        if (rid == 0) ids.push_back(0);
        for (int n : hist_.nodesOfBranch(rid)) ids.push_back(n);
        if (br->forkNode >= 0) {
            const History::Node* fn = hist_.node(br->forkNode);
            if (fn) {
                std::string t = std::string(tr("starts after")) + ": " + tr(fn->label.c_str());
                ImGui::Indent(S(10));
                ImGui::TextDisabled("%s", t.c_str());
                ImGui::Unindent(S(10));
            }
        }
        if (ids.empty() || (ids.size() == 1 && rid != 0 && false)) ImGui::TextDisabled("%s", tr("(empty)"));
        for (int id : ids) drawNode(id);
        ImGui::Spacing();
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::End();

    if (goTo >= 0) goToNode(goTo);
    if (deleteRoad >= 0) {
        const History::Branch* br = hist_.branch(deleteRoad);
        if (br && !confirm_.open) {
            int rid = deleteRoad;
            confirm_ = ConfirmDialog();
            confirm_.open = true;
            confirm_.title = tr("Delete Road");
            confirm_.message = std::string(tr("Delete the Road \"")) + br->name + tr("\" and all its steps? This cannot be undone.");
            confirm_.yes = tr("Delete");
            confirm_.hasNo = false;
            confirm_.onYes = [this, rid] {
                if (hist_.deleteBranch(rid)) notify(tr("Road deleted"));
            };
        }
    }
}

}  // namespace sk
