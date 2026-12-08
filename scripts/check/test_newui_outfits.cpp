// #703 Tests for the outfit windows' pure rules (indra/newview/ssnewuioutfitsmodel.h, decision 22): the My Outfits
// tree as rows (folders first, the given order, closed folders, the search), the worn outfit's word, the save
// buttons, the Wearing list's groups and controls, the list geometry of two row heights, the add list's choice.
#include "ssnewuioutfitsmodel.h"

#include <cstdio>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
ssoutfits::Node node(const char* id, const char* parent, const char* name, bool folder)
{
    ssoutfits::Node n;
    n.id     = id;
    n.parent = parent;
    n.name   = name;
    for (const char* c = name; *c; ++c)
        n.folded += char(*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
    n.folder = folder;
    return n;
}
// The rows as "name/depth" joined by spaces.
std::string shape(const std::vector<ssoutfits::Node>& nodes, const std::vector<ssoutfits::Line>& lines)
{
    std::string s;
    for (const ssoutfits::Line& l : lines)
        s += (s.empty() ? "" : " ") + nodes[l.node].name + "/" + std::to_string(l.depth);
    return s;
}
ssoutfits::Worn worn(const char* id, ssoutfits::Group g, int order, const char* key = "", bool removable = true)
{
    ssoutfits::Worn w;
    w.id        = id;
    w.name      = id;
    w.folded    = id;
    w.group     = g;
    w.order     = order;
    w.sortKey   = key;
    w.removable = removable;
    return w;
}
std::string wshape(const std::vector<ssoutfits::Worn>& items, const std::vector<ssoutfits::WornLine>& lines)
{
    std::string s;
    for (const ssoutfits::WornLine& l : lines)
        s += (s.empty() ? "" : " ") + (l.header ? std::string("[") + ssoutfits::groupLabel(l.group) + " " + std::to_string(l.count) + "]"
                                                : items[l.item].id);
    return s;
}
struct L
{
    bool header;
};
} // namespace

int main()
{
    using namespace ssoutfits;
    // My Outfits (root "R"): an outfit, a folder holding a folder and outfits, another outfit, in the order given
    // (the caller sorts as the classic list does).
    const std::vector<Node> nodes = {
        node("o1", "R", "Zebra party", false),
        node("f1", "R", "Casual", true),
        node("o2", "f1", "Beach day", false),
        node("f2", "f1", "Summer", true),
        node("o3", "f2", "Linen set", false),
        node("o4", "R", "Ballroom gown", false),
        node("lost", "nowhere", "Orphan", false), // (its folder is not in the tree)
        node("loop", "loop", "Loop", true),       // (a folder inside itself: never walked)
    };
    std::set<std::string> open = { "f1", "f2" };
    expect(shape(nodes, lines(nodes, "R", open)) == "Casual/0 Summer/1 Linen set/2 Beach day/1 Zebra party/0 Ballroom gown/0",
           "folders first, then outfits, each in the given order; nested by depth");
    expect(shape(nodes, lines(nodes, "R", { "f1" })) == "Casual/0 Summer/1 Beach day/1 Zebra party/0 Ballroom gown/0",
           "a closed folder hides what it holds");
    expect(shape(nodes, lines(nodes, "R", {})) == "Casual/0 Zebra party/0 Ballroom gown/0", "every folder closed");
    {
        const auto ls = lines(nodes, "R", open);
        expect(ls.size() == 6 && ls[0].open && !ls[2].open, "open folders say so; outfits are never open");
    }
    // the search: matches, the folders on their way (open), a matching folder's whole content
    expect(shape(nodes, lines(nodes, "R", {}, "linen")) == "Casual/0 Summer/1 Linen set/2", "a match deep down shows its folders, open");
    expect(shape(nodes, lines(nodes, "R", {}, "summer")) == "Casual/0 Summer/1 Linen set/2", "a matching folder shows what it holds");
    expect(shape(nodes, lines(nodes, "R", open, "ball")) == "Ballroom gown/0", "a match at the root alone");
    expect(lines(nodes, "R", open, "nothing like it").empty(), "no match: no rows");
    expect(shape(nodes, lines(nodes, "R", {}, "a")) == "Casual/0 Summer/1 Linen set/2 Beach day/1 Zebra party/0 Ballroom gown/0",
           "a broad search opens every folder on the way");
    expect(lines({}, "R", {}).empty(), "an empty tree");

    // the worn outfit's word (rule 6.1)
    expect(std::string(wornWord(true, false)) == "worn" && std::string(wornWord(true, true)) == "worn, changed" &&
               std::string(wornWord(false, true)).empty(),
           "worn / worn, changed / nothing on any other outfit");

    // the save buttons
    {
        const Save s = saveState(true, true, false, "Weekend");
        expect(s.on && s.asNewOn && s.why.find("Weekend") != std::string::npos, "changed and worn: Save changes on, into it");
        const Save clean = saveState(true, false, false, "Weekend");
        expect(!clean.on && clean.asNewOn && clean.why.find("Nothing changed") == 0, "nothing changed: greyed, says why");
        const Save none = saveState(false, true, false, "");
        expect(!none.on && none.asNewOn && !none.why.empty(), "no saved outfit worn: greyed with its reason, Save as new… on");
        const Save busy = saveState(true, true, true, "Weekend");
        expect(!busy.on && !busy.asNewOn && !busy.why.empty() && !busy.asNewWhy.empty(), "an outfit change under way: both wait");
        expect(currentName(false, "x") == "Unsaved outfit" && currentName(true, "Weekend") == "Weekend", "the current outfit's name");
    }

    // the Wearing list
    {
        const std::vector<Worn> items = {
            worn("necklace", Group::Attachments, 0, "chest\x1fnecklace"),
            worn("shirt", Group::Clothing, 400),
            worn("shape", Group::BodyParts, 0, "", false),
            worn("ring", Group::Attachments, 0, "left hand\x1fring"),
            worn("skin", Group::BodyParts, 100, "", false),
            worn("pants", Group::Clothing, 500),
            worn("hat", Group::Attachments, 0, "chest\x1f" "a hat", false),
        };
        expect(wshape(items, wornLines(items)) == "[Body parts 2] shape skin [Clothing 2] shirt pants [Attachments 3] hat necklace ring",
               "groups in order, each under its line with its count; attachments by point then name");
        expect(wshape(items, wornLines(items, "s")) == "[Body parts 2] shape skin [Clothing 2] shirt pants",
               "the search keeps the things whose name has it; an empty group is absent");
        expect(wshape(items, wornLines(items, "ring", false)) == "ring", "without group lines");
        expect(wornLines({}).empty(), "nothing worn: no lines");
        expect(std::string(actionWord(items[2])).empty(), "a body part has no control (it can only be replaced)");
        expect(std::string(actionWord(items[1])) == "Take off" && std::string(actionWord(items[0])) == "Detach", "classic's words");
        expect(std::string(actionWord(items[6])).empty(), "a locked thing (RLVa) has no control");
        Worn temp = worn("temp", Group::Temporary, 0, "skull\x1ftemp");
        expect(std::string(actionWord(temp)) == "Detach", "a temporary attachment detaches");
        expect(std::string(groupLabel(Group::Temporary)) == "Temporary attachments", "its group");
    }

    // geometry: group lines 28 dp, rows 22
    {
        const std::vector<L> ls = { { true }, { false }, { false }, { true }, { false }, { false }, { false } };
        expect(lineHeight(ls[0]) == kHeadDp && lineHeight(ls[1]) == kRowDp, "heights");
        expect(fitFrom(ls, 0, 72.f) == 3, "28 + 22 + 22 fit in 72 dp");
        expect(fitFrom(ls, 0, 10.f) == 1, "at least one line");
        expect(lastFirst(ls, 66.f) == 4, "the end shows from the fifth line (3 rows)");
        expect(revealFirst(ls, 0, 6, 72.f) >= 4 && revealFirst(ls, 3, 1, 72.f) == 1 && revealFirst(ls, 0, 1, 72.f) == 0, "reveal");
        const std::vector<Line> tree(5);
        expect(lineHeight(tree[0]) == kRowDp && fitFrom(tree, 0, 44.f) == 2, "the tree's rows are all 22 dp");
    }

    // the add list's choice
    expect(addMatches(AddKind::All, -1, AddKind::Attachments, -1), "all: everything");
    expect(addMatches(AddKind::Clothing, -1, AddKind::Clothing, 4) && !addMatches(AddKind::Clothing, -1, AddKind::BodyParts, 0), "a kind");
    expect(addMatches(AddKind::Type, 4, AddKind::Clothing, 4) && !addMatches(AddKind::Type, 4, AddKind::Clothing, 5) &&
               !addMatches(AddKind::Type, -1, AddKind::Attachments, -1),
           "a wearable type; objects have none");

    // stage 2: Undo changes asks in the window first (owner, 2026-11-30): Enter never undoes, Esc keeps editing
    {
        int answered = -1;
        const ssparts::Question q = undoQuestion("Undo your changes?", "Put on the worn outfit as it was saved.", "Undo changes",
                                                 "Keep editing", [&answered](bool u) { answered = u ? 1 : 0; });
        const ssdialog::Plan p = ssdialog::plan(q.buttons, false);
        int undoAt = -1, keepAt = -1;
        for (size_t i = 0; i < q.buttons.size(); ++i)
            (q.buttons[i].label == "Undo changes" ? undoAt : keepAt) = int(i);
        expect(q.buttons.size() == 2 && undoAt >= 0 && keepAt >= 0 && q.message == "Put on the worn outfit as it was saved.", "undo_question_buttons");
        expect(q.buttons[size_t(undoAt)].destructive, "undo_question_destructive");
        expect(p.enter != undoAt, "undo_question_enter_keeps");
        expect(p.esc == keepAt, "undo_question_esc_keeps");
        expect(!p.order.empty() && p.order.back() == keepAt, "undo_question_keep_last");
        q.answer(undoAt);
        expect(answered == 1, "undo_question_answer_undoes");
    }

    if (gFailures)
        std::printf("%d failure(s)\n", gFailures);
    return gFailures ? 1 : 0;
}
