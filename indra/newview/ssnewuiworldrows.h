// #703 The world menu's pure rules (decision 14, board 14; rules 1.4, 2.10, 4.1, 6.2, 6.5, 8.4): what a
// right-click in the world offers, grouped and ordered, built from the classic context menu's own entries.
// Std-only, host-tested (scripts/check/test_newui_worldmenu.cpp, check newui-worldmenu); drawn and run by
// ssnewuiworldmenu.cpp.
//
// The controller reads the classic menu the viewer would show (menu_avatar_other.xml, menu_object.xml, ...)
// after its callbacks ran (visible, enabled, checked: RLVa's restrictions are theirs) and hands every entry
// here by its classic path ("Avatar Manage/Freeze..."). These rules only place them:
//  - one menu per kind of thing clicked (Kind); the person kinds are the person menu (ssnewuipersoncard.h,
//    ssperson::menu / moreMenu: the same rows as a right-click on the name) with Zoom in added, and the
//    world's own rows under More after the person menu's;
//  - at most nine rows at the top (rule 1.4): the likely rows, More, a tail group, harm; when they do not
//    fit, the least likely top rows go to the front of More;
//  - absent (rule 2.10): an entry the classic menu hides, or one it disables that is marked "absent when
//    off" (Edit or Take on an object you may not change, Return where you do not manage the land, Buy where
//    nothing is for sale), unless the controller knows it applies (Touch on an object with a touch script:
//    then greyed); greyed (rule 6.2): an entry the classic menu disables, with the controller's reason;
//  - harm last (rule 8.4), what destroys in the bad colour (rule 6.5); a line between groups, never first,
//    never two together; an empty submenu is absent;
//  - every classic entry these tables do not name is not dropped: it goes under More in the classic words,
//    in its classic submenu (named by the classic submenu's label) when it sat in one.
#pragma once

#include "ssnewuipersoncard.h" // ssperson::Facts, Item, menu, moreMenu

#include <algorithm>
#include <string>
#include <vector>

namespace ssworld
{
enum class Kind
{
    Person,           // another avatar (menu_avatar_other)
    PersonAttachment, // someone else's attachment (menu_attachment_other): their person menu + Attachment ›
    Object,           // an object in the world (menu_object)
    Self,             // your own avatar (menu_avatar_self)
    OwnAttachment,    // something you wear (menu_attachment_self): its rows, then You ›
    Land              // the ground (menu_land)
};

// Whether a row that is absent when off applies here all the same (then it is greyed, not absent).
enum class Applies
{
    Unknown, // absent when off
    Yes,     // greyed when off (it applies: Touch on an object with a touch script, under RLVa)
    No
};

// A classic entry as the controller read it, in the classic menu's order (separators and submenu entries
// included). `path`: the classic names from the menu's root, '/' between them.
struct Entry
{
    std::string path;
    std::string label;        // the classic label (what a leftover row says)
    bool        visible = true, enabled = true;
    bool        check = false, checked = false; // a check entry and its state
    bool        branch = false;                 // a classic submenu (its entries follow, under its path)
    bool        sep    = false;                 // a classic separator
    Applies     applies = Applies::Unknown;
    std::string reason;  // why it is greyed now ("": none known)
    std::string labelNow; // the words for its state now ("Stand up" / "Sit down"; "Buy this land (L$4,500)...")
};

enum class RowType
{
    Classic, // runs the classic entry `path`
    Person,  // runs the person menu's action `act` (SSNewUIPerson::run)
    Sub      // opens `sub` beside it
};

struct Row
{
    RowType          type = RowType::Classic;
    std::string      label; // "" for a person row: the person menu's own words (the controller's)
    std::string      path;
    ssperson::Act    act = ssperson::Act::More;
    bool             on = true; // greyed when false
    std::string      reason;
    bool             lineAbove = false, bad = false, check = false, checked = false;
    bool             note = false; // a muted line that runs nothing (what a friend allows you)
    std::vector<Row> sub;
};

// ---- the tables ----
enum Flag : unsigned
{
    kAbsentOff = 1, // absent when the classic entry is off (unless the controller says it applies)
    kBad       = 2, // destroys: the bad colour
    kMirror    = 4, // a classic submenu shown whole (its entries in the classic order and words; the ones
                    // that are off are absent: an attachment point with nothing on it)
    kLine      = 8  // a line before this slot (inside a submenu)
};
// A slot: the classic entry it shows (`names`: alternatives split by '|'; a name without '/' matches the
// entry of that name anywhere in the menu, the first one) in `label`'s words; or, with `sub`, a submenu
// named `label` (absent when empty).
struct Slot
{
    std::string       names;
    std::string       label;
    unsigned          flags = 0;
    std::vector<Slot> sub;
};
using Group = std::vector<Slot>;

struct Spec
{
    std::vector<Group> top;      // the likely rows, in order of likelihood; a line between groups
    Group              tail;     // after More, its own group (land: Buy; something you wear: You ›)
    Group              harm;     // the top's last group (after the person menu's harm, for a person)
    std::vector<Group> more;     // More's groups (after the person menu's More)
    Group              moreHarm; // More's last group
    std::vector<std::string> covered; // classic entries the person menu shows (never leftovers)
    bool               selfSub = false; // You ›: the self menu over the same entries (something you wear)
};

namespace detail
{
inline Slot e(const char* names, const char* label, unsigned flags = 0) { return Slot{ names, label, flags, {} }; }
inline Slot sub(const char* label, std::vector<Slot> rows, unsigned flags = 0) { return Slot{ "", label, flags, std::move(rows) }; }

inline std::vector<std::string> split(const std::string& s, char by)
{
    std::vector<std::string> out;
    size_t                   at = 0;
    while (at <= s.size())
    {
        const size_t end = std::min(s.find(by, at), s.size());
        if (end > at)
            out.push_back(s.substr(at, end - at));
        at = end + 1;
    }
    return out;
}
inline std::string leaf(const std::string& path)
{
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}
inline std::string parent(const std::string& path)
{
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}
inline bool under(const std::string& path, const std::string& branch)
{
    return path.size() > branch.size() && path.compare(0, branch.size(), branch) == 0 && path[branch.size()] == '/';
}
} // namespace detail

// The self rows (menu_avatar_self, and the same entries inside menu_attachment_self: You ›).
inline Spec selfSpec()
{
    using detail::e;
    Spec s;
    s.top  = { { e("Sit stand", "Sit down"), e("Fly land", "Fly"), e("Chenge Outfit|Change Outfit", "Appearance"),
                 e("Take Off >", "Take off", kMirror), e("Hover Height", "Hover height"), e("Stop Animating My Avatar", "Stop animations"),
                 e("Profile...", "Edit profile") } };
    s.more = { { e("NowWearing", "Now wearing"), e("Edit Outfit", "Edit outfit parts"), e("Edit Shape", "Edit shape"),
                 e("Friends...", "Friends"), e("Groups...", "Groups") },
               { e("Refresh Textures", "Refresh textures"), e("Reset Skeleton", "Reset skeleton"),
                 e("Reset Skeleton And Animations", "Reset skeleton and animations"), e("Refresh Animations", "Refresh animations"),
                 e("Debug...", "Debug textures"), e("Dump XML", "Dump XML") } };
    s.harm = { e("Mute Particle", "Block particle owner", kAbsentOff | kBad) };
    return s;
}

inline Spec spec(Kind kind)
{
    using detail::e;
    using detail::sub;
    Spec s;
    switch (kind)
    {
        case Kind::Person:
        case Kind::PersonAttachment:
        {
            s.top = { { e("Zoom In", "Zoom in") } };
            if (kind == Kind::PersonAttachment)
                s.top[0].push_back(sub("Attachment", { e("Object Profile", "Object profile"), e("Object Inspect", "Inspect"),
                                                       e("Derender Attachment", "Hide this attachment"),
                                                       e("Derender Attachment Permanently", "Always hide this attachment"),
                                                       e("Copy Object ID", "Copy its UUID") }));
            s.harm = { e("Mute Particle", "Block particle owner", kAbsentOff | kBad) };
            s.more = { { e("Teleport To", "Teleport to"),
                         sub("Appearance", { e("RenderNormally", "Draw normally"), e("AlwaysRenderFully", "Always in full"),
                                             e("DoNotRender", "Never in full"), e("Derender Avatar", "Hide until I log out", kLine),
                                             e("Derender Avatar Permanently", "Hide always"), e("Cel Shade Avatar", "Cel shade", kLine),
                                             e("Refresh Textures", "Refresh textures"), e("Reset Skeleton", "Reset skeleton"),
                                             e("Reset Skeleton And Animations", "Reset skeleton and animations"),
                                             e("Refresh Animations", "Refresh animations"), e("RenderExceptions", "Render exceptions", kLine) }),
                         sub("Copy", { e("copy_full_name", "Name"), e("copy_display_name", "Display name"), e("copy_username", "User name"),
                                       e("copy_slurl", "Profile link"), e("Copy ID|Copy Agent ID", "UUID") }),
                         e("add_to_contact_set", "Add to a contact set"),
                         sub("Block sounds", { e("BlacklistSoundEmitter", "Until I log out"), e("BlacklistSoundEmitterPermanent", "Always") }) } };
            s.moreHarm = { e("Freeze...", "Freeze"), e("Eject...", "Eject from this parcel", kBad),
                           sub("Estate", { e("Teleport Home...", "Send home"), e("Estate Kick...", "Kick from the estate", kBad),
                                           e("Estate Ban...", "Ban from the estate", kBad) }) };
            // the person menu's own rows (Message, Profile, Add friend, Call, Invite, Pay, Block, Report)
            s.covered = { "Profile...", "Add Friend", "Send IM...", "Call", "Invite...", "Pay...", "Avatar Mute", "abuse" };
            break;
        }
        case Kind::Object:
            s.top  = { { e("Object Touch", "Touch", kAbsentOff), e("Object Sit", "Sit here"), e("Object Stand Up", "Stand up"),
                         e("Pay...", "Pay", kAbsentOff), e("Buy...", "Buy", kAbsentOff), e("Open", "Open", kAbsentOff),
                         e("Edit...", "Edit", kAbsentOff), e("Pie Object Take", "Take", kAbsentOff), e("Take combined", "Take", kAbsentOff),
                         e("Take Copy", "Take a copy", kAbsentOff), e("Take Copy combined", "Take a copy", kAbsentOff),
                         e("Object Profile", "Object profile"), e("Zoom In", "Zoom in") } };
            s.harm = { e("Object Mute", "Mute this object", kBad), e("Object Unmute", "Unmute this object"), e("Report Abuse...", "Report"),
                       e("Mute Particle", "Block particle owner", kAbsentOff | kBad), e("Delete", "Delete", kAbsentOff | kBad) };
            s.more = { { e("Object Inspect", "Inspect"), e("Object Sound Explorer", "Show its sounds"), e("RefreshTextures", "Refresh textures"),
                         sub("Hide this object", { e("Object Session Derender", "Until I log out"), e("Object Permanent Derender", "Always") }),
                         sub("Block sounds", { e("BlacklistSoundEmitter", "Until I log out"), e("BlacklistSoundEmitterPermanent", "Always") }),
                         sub("Copy", { e("Copy ID", "UUID") }) },
                       { e("Build", "Build", kAbsentOff), e("EditGLTFMaterial", "Edit PBR material"), e("Put On", "Put on", kMirror),
                         e("Take Separate", "Take as separate items", kAbsentOff), e("Take Copy Separate", "Take copies as separate items", kAbsentOff),
                         e("Export glTF", "Export as glTF", kAbsentOff), e("PlayLocalAnim", "Play a local animation"),
                         e("StopLocalAnim", "Stop the local animation"),
                         sub("Scripts", { e("Mono", "Recompile (Mono)", kAbsentOff), e("LSL", "Recompile (LSL)", kAbsentOff),
                                          e("Reset Scripts", "Reset", kAbsentOff), e("Set Scripts to Running", "Set running", kAbsentOff),
                                          e("Set Scripts to Not Running", "Set not running", kAbsentOff),
                                          e("Delete Scripts", "Delete scripts", kAbsentOff | kBad | kLine) }),
                         e("Menu Object Edit Particles", "Edit particles", kAbsentOff),
                         e("Menu Object Speaker Setup", "Set up as a speaker", kAbsentOff),
                         e("show_in_linksets", "Show in region objects", kAbsentOff), e("show_in_characters", "Show in characters", kAbsentOff),
                         e("Reset Skeleton", "Reset skeleton"), e("Refresh Animations", "Refresh animations"), e("Dump XML", "Dump XML") } };
            s.moreHarm = { e("Return...", "Return to its owner", kAbsentOff | kBad) };
            break;
        case Kind::Self:
            return selfSpec();
        case Kind::OwnAttachment:
            s.top     = { { e("Edit...", "Edit item", kAbsentOff), e("Attachment Object Touch", "Touch", kAbsentOff), e("Detach", "Detach"),
                            e("Drop", "Drop"), e("Show original", "Show in inventory", kAbsentOff), e("Object Profile", "Object profile") } };
            s.more    = { { e("Object Inspect", "Inspect"), e("EditGLTFMaterial", "Edit PBR material"), e("Copy Object ID", "Copy its UUID") } };
            s.selfSub = true; // the tail: You ›
            break;
        case Kind::Land:
            s.top  = { { e("Place Information...", "About this place"), e("Sit Here", "Sit here"), e("@Go Here", "Go here"),
                         e("Create", "Build here"), e("Edit Terrain", "Edit terrain", kAbsentOff) } };
            s.tail = { e("Land Buy", "Buy this land", kAbsentOff), e("Land Buy Pass", "Buy a pass", kAbsentOff) };
            s.harm = { e("Mute Particle", "Block particle owner", kAbsentOff | kBad) };
            break;
    }
    return s;
}

constexpr size_t kMaxTop = 9; // rule 1.4: rows at the top, More and the last groups included

namespace detail
{
// The entries and which of them a table placed (the rest are leftovers).
struct Reader
{
    const std::vector<Entry>& entries;
    std::vector<bool>         placed;
    explicit Reader(const std::vector<Entry>& all) : entries(all), placed(all.size(), false) {}

    int find(const std::string& names) const
    {
        for (const std::string& name : split(names, '|'))
            for (size_t i = 0; i < entries.size(); ++i)
                if (!entries[i].sep && (name.find('/') != std::string::npos ? entries[i].path == name : leaf(entries[i].path) == name))
                    return int(i);
        return -1;
    }
    // Marks an entry and everything under it placed.
    void place(int i)
    {
        if (i < 0)
            return;
        placed[size_t(i)] = true;
        for (size_t j = 0; j < entries.size(); ++j)
            if (under(entries[j].path, entries[size_t(i)].path))
                placed[j] = true;
    }
};

// Lines: before the first row of every group but the first; never first, never two together.
inline void addGroup(std::vector<Row>& out, std::vector<Row> rows)
{
    if (rows.empty())
        return;
    rows.front().lineAbove = !out.empty();
    for (Row& r : rows)
        out.push_back(std::move(r));
}
inline void tidyLines(std::vector<Row>& rows)
{
    if (!rows.empty())
        rows.front().lineAbove = false;
}

// A classic entry as a row: absent (false) when hidden, or off and absent when off.
inline bool rowOf(const Entry& en, const std::string& label, unsigned flags, Row& out)
{
    if (!en.visible)
        return false;
    if (!en.enabled && (flags & kAbsentOff) && en.applies != Applies::Yes)
        return false;
    out         = Row{};
    out.type    = RowType::Classic;
    out.path    = en.path;
    out.label   = !en.labelNow.empty() ? en.labelNow : !label.empty() ? label : en.label;
    out.on      = en.enabled;
    out.reason  = en.enabled ? std::string() : en.reason;
    out.bad     = (flags & kBad) != 0;
    out.check   = en.check;
    out.checked = en.check && en.checked;
    return true;
}

// A classic submenu shown whole: its entries in their order and words; what is off is absent (an attachment
// point with nothing on it), a check keeps its state; separators become lines; an empty submenu is absent.
inline std::vector<Row> mirror(Reader& r, const std::string& branch)
{
    std::vector<Row> rows;
    bool             line = false;
    for (size_t i = 0; i < r.entries.size(); ++i)
    {
        const Entry& en = r.entries[i];
        if (parent(en.path) != branch || !under(en.path, branch))
            continue;
        r.placed[i] = true;
        if (en.sep)
        {
            line = !rows.empty();
            continue;
        }
        if (!en.visible)
            continue;
        Row row;
        if (en.branch)
        {
            row.type  = RowType::Sub;
            row.label = en.label;
            row.sub   = mirror(r, en.path);
            if (row.sub.empty())
                continue;
        }
        else if (!rowOf(en, std::string(), en.check ? 0u : kAbsentOff, row))
            continue;
        row.lineAbove = line;
        line          = false;
        rows.push_back(std::move(row));
    }
    return rows;
}

inline std::vector<Row> slots(Reader& r, const Group& group);

inline bool slotRow(Reader& r, const Slot& s, Row& out)
{
    if (!s.sub.empty())
    {
        out       = Row{};
        out.type  = RowType::Sub;
        out.label = s.label;
        out.bad   = (s.flags & kBad) != 0;
        out.sub   = slots(r, s.sub);
        return !out.sub.empty();
    }
    const int i = r.find(s.names);
    if (i < 0)
        return false;
    r.place(i);
    const Entry& en = r.entries[size_t(i)];
    if (s.flags & kMirror)
    {
        if (!en.visible)
            return false;
        out       = Row{};
        out.type  = RowType::Sub;
        out.label = s.label.empty() ? en.label : s.label;
        out.sub   = mirror(r, en.path);
        return !out.sub.empty();
    }
    return rowOf(en, s.label, s.flags, out);
}

inline std::vector<Row> slots(Reader& r, const Group& group)
{
    std::vector<Row> rows;
    bool             line = false;
    for (const Slot& s : group)
    {
        line = line || ((s.flags & kLine) && !rows.empty());
        Row row;
        if (!slotRow(r, s, row))
            continue;
        row.lineAbove = line;
        line          = false;
        rows.push_back(std::move(row));
    }
    tidyLines(rows);
    return rows;
}

inline std::vector<Row> groups(Reader& r, const std::vector<Group>& gs)
{
    std::vector<Row> out;
    for (const Group& g : gs)
        addGroup(out, slots(r, g));
    return out;
}

inline Row personRow(const ssperson::Item& i)
{
    Row row;
    row.type      = RowType::Person;
    row.act       = i.act;
    row.on        = i.on;
    row.bad       = i.bad;
    row.check     = i.check;
    row.checked   = i.checked;
    row.note      = i.note;
    row.lineAbove = i.groupStart;
    return row;
}

// The person menu's Permissions ›: its submenu of the card's three switches and the note (ssperson).
inline Row permissionsRow(const ssperson::Facts& f)
{
    Row row;
    row.type  = RowType::Sub;
    row.act   = ssperson::Act::Permissions;
    row.label = "Permissions";
    for (const ssperson::Item& i : ssperson::permsMenu(f))
        row.sub.push_back(personRow(i));
    tidyLines(row.sub);
    return row;
}

// Every classic entry no table placed, under More in the classic words: one at the menu's root as a row,
// one inside a classic submenu in a submenu of that submenu's label (in the classic order).
inline std::vector<Row> leftovers(Reader& r)
{
    std::vector<Row> rows;
    for (size_t i = 0; i < r.entries.size(); ++i)
    {
        const Entry& en = r.entries[i];
        if (r.placed[i] || en.sep || en.branch || en.path.empty() || en.path[0] == '@')
            continue;
        r.placed[i] = true;
        Row row;
        if (!rowOf(en, std::string(), 0, row))
            continue;
        const std::string branch = parent(en.path);
        if (branch.empty())
        {
            rows.push_back(std::move(row));
            continue;
        }
        // its classic submenu's row (made once, where its first leftover falls)
        std::string label = leaf(branch);
        bool        shown = true;
        for (const Entry& b : r.entries)
            if (b.branch && b.path == branch)
            {
                label = b.label;
                shown = b.visible;
            }
        if (!shown)
            continue;
        Row* holder = nullptr;
        for (Row& h : rows)
            if (h.type == RowType::Sub && h.path == branch)
                holder = &h;
        if (!holder)
        {
            Row h;
            h.type  = RowType::Sub;
            h.label = label;
            h.path  = branch; // (only to find it again)
            rows.push_back(std::move(h));
            holder = &rows.back();
        }
        holder->sub.push_back(std::move(row));
    }
    for (Row& h : rows)
        if (h.type == RowType::Sub)
            h.path.clear();
    return rows;
}

inline Row moreRow(std::vector<Row> rows)
{
    Row more;
    more.type  = RowType::Sub;
    more.label = "More";
    more.sub   = std::move(rows);
    tidyLines(more.sub);
    return more;
}

// Top rows, More, the tail and the harm group within kMaxTop: the least likely top rows go to the front
// of More, in their order.
inline std::vector<Row> assemble(std::vector<Row> top, std::vector<Row> more, std::vector<Row> tail, std::vector<Row> harm)
{
    tidyLines(top);
    tidyLines(more);
    tidyLines(tail);
    tidyLines(harm);
    std::vector<Row> moved;
    auto             count = [&]() { return top.size() + ((more.empty() && moved.empty()) ? 0 : 1) + tail.size() + harm.size(); };
    while (!top.empty() && count() > kMaxTop)
    {
        moved.insert(moved.begin(), std::move(top.back()));
        top.pop_back();
    }
    if (!moved.empty())
    {
        tidyLines(moved);
        if (!more.empty())
            more.front().lineAbove = true;
        moved.insert(moved.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
        more = std::move(moved);
    }
    std::vector<Row> out = std::move(top);
    if (!more.empty())
        out.push_back(moreRow(std::move(more)));
    addGroup(out, std::move(tail));
    addGroup(out, std::move(harm));
    tidyLines(out);
    return out;
}

inline std::vector<Row> build(Reader& r, const Spec& s, Kind kind, const ssperson::Facts* person, bool rest = true);
} // namespace detail

// The menu for `kind` over the classic entries `entries` (the classic menu read after its callbacks ran).
// `person`: the person clicked (the person kinds; ssperson's facts as the person menu has them).
inline std::vector<Row> menu(Kind kind, const std::vector<Entry>& entries, const ssperson::Facts* person = nullptr)
{
    detail::Reader r(entries);
    return detail::build(r, spec(kind), kind, person);
}

namespace detail
{
inline std::vector<Row> build(Reader& r, const Spec& s, Kind kind, const ssperson::Facts* person, bool rest)
{
    const bool isPerson = kind == Kind::Person || kind == Kind::PersonAttachment;
    for (const std::string& name : s.covered)
        r.place(r.find(name));
    std::vector<Row> top, more, tail, harm;
    if (isPerson && person)
    {
        // the person menu (ssperson::menu): its rows up to More, then the world's top rows (Zoom in); its
        // last group (Remove friend, Block, Report) first in the harm group; its More first in ours
        // (without Copy name and Copy profile link: Copy › has them, with the rest of what can be copied)
        bool inHarm = false;
        for (const ssperson::Item& i : ssperson::menu(*person))
        {
            inHarm = inHarm || ssperson::harmful(i.act);
            if (i.act == ssperson::Act::More || i.act == ssperson::Act::CopyLine)
                continue;
            Row row = i.act == ssperson::Act::Permissions ? permissionsRow(*person) : personRow(i);
            row.lineAbove = false; // (the person menu's own line before its harm group: addGroup's)
            (inHarm ? harm : top).push_back(std::move(row));
        }
        for (const ssperson::Item& i : ssperson::moreMenu(*person))
            if (i.act != ssperson::Act::CopyName && i.act != ssperson::Act::CopySlurl)
                more.push_back(personRow(i));
    }
    std::vector<Row> world = groups(r, s.top);
    if (!world.empty())
        world.front().lineAbove = false; // (the world's Zoom in follows the person menu's rows, no line)
    for (Row& row : world)
        top.push_back(std::move(row));
    addGroup(more, groups(r, s.more)); // (a line after the person menu's More)
    tail = slots(r, s.tail);
    if (s.selfSub)
    {
        Row you;
        you.type  = RowType::Sub;
        you.label = "You";
        you.sub   = build(r, selfSpec(), Kind::Self, nullptr, false);
        if (!you.sub.empty())
            tail.push_back(std::move(you));
    }
    for (Row& row : slots(r, s.harm))
        harm.push_back(std::move(row));
    std::vector<Row> moreHarm = slots(r, s.moreHarm); // (placed before the leftovers are gathered)
    if (rest) // (the whole menu's leftovers, once, in the outer menu's More)
        addGroup(more, leftovers(r));
    addGroup(more, std::move(moreHarm));
    return assemble(std::move(top), std::move(more), std::move(tail), std::move(harm));
}
} // namespace detail

// ---- sizes (dp), kept in step with ssnewuiworldmenudocs.h ----
constexpr float kMenuW    = 236.f; // board 14 (the person menu's rows and look, wider: a name and whose it is)
constexpr float kCaptionDp = 25.f; // the first line (14 + 6 dp) and the line under it (1 + 4 dp): board 14's .mcap
constexpr size_t kMaxDepth = 5;    // menus open at once (the root and its submenus)

inline float menuHeight(const std::vector<Row>& rows, bool caption)
{
    float h = 2.f + 2.f * ssperson::kMenuPadDp + (caption ? kCaptionDp : 0.f);
    for (const Row& r : rows)
        h += (r.note ? ssperson::kNoteDp : ssperson::kRowDp) + (r.lineAbove ? ssperson::kSepDp : 0.f);
    return h;
}
// The top of row `i` from the menu's top (its border, padding, caption and the rows and lines above it).
inline float rowTop(const std::vector<Row>& rows, size_t i, bool caption)
{
    float y = 1.f + ssperson::kMenuPadDp + (caption ? kCaptionDp : 0.f);
    for (size_t r = 0; r < rows.size() && r <= i; ++r)
        y += (rows[r].lineAbove ? ssperson::kSepDp : 0.f) + (r < i ? (rows[r].note ? ssperson::kNoteDp : ssperson::kRowDp) : 0.f);
    return y;
}

// The rows at a depth: `open[d]` the row opened at depth d (its submenu is depth d + 1). Empty when a
// step is not a submenu (the menu changed under it).
inline const std::vector<Row>* rowsAt(const std::vector<Row>& root, const std::vector<int>& open, size_t depth)
{
    const std::vector<Row>* rows = &root;
    for (size_t d = 0; d < depth; ++d)
    {
        if (d >= open.size() || open[d] < 0 || size_t(open[d]) >= rows->size() || (*rows)[size_t(open[d])].type != RowType::Sub)
            return nullptr;
        rows = &(*rows)[size_t(open[d])].sub;
    }
    return rows;
}

// "Lantern Vendor · Hollis Marsh's": the caption after the name ("" none).
inline std::string possessive(const std::string& name)
{
    if (name.empty())
        return name;
    return name + (name.back() == 's' ? "\xE2\x80\x99" : "\xE2\x80\x99s");
}
} // namespace ssworld
