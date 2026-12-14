// #703 The person card and the person menu: what they offer, in what order, and where they go (task
// 20; board 8, decision 7, rules 7.9 and 8.4). Std-only, host-tested (scripts/check/test_newui_person.cpp,
// check newui-person); drawn by ssnewuiperson.cpp (SSNewUIPersonDocs::kPersonRml).
//
// The card (a click on a name): the round picture, the name (a friend's in the friend colour, the friend icon too
// while SLFriendIcon is on),
// the user name and the distance; the face in order of likelihood, Message (the only filled one),
// Profile, Offer teleport, Pay, and the more button; Add friend under them for someone who is not a
// friend; a friend's three permissions as switches with what they allow you in one read-only line.
// The more button holds the rest of the classic contact menu, then the last group: Remove friend,
// Block (Unblock), Report.
// The menu (a right-click on a name or a line): Message, Profile, Add friend, Offer teleport, More (the
// rest that is not harm), Copy this line, then the last group. Block and Remove friend destroy and are
// in the bad colour (rule 6.5); Report destroys nothing and is not. Harm (rule 8.4) is never on a face
// and always the last group of a menu the user opened on purpose.
// What cannot apply is absent (Look at someone not here, a history that does not exist); what is
// possible but not now (offline, restricted by RLVa, voice off) is greyed, and the face keeps its shape.
// Under RLVa's @shownames the card is the classic nearby list's menu under it: the anonym, no picture,
// no user name, no friend mark, and only Offer and Request teleport, Look at, Block and Report.
// Yourself: Edit profile, filled (board 9b: your profile is the same page, editable).
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace ssperson
{
enum class Act
{
    Message,
    Profile,
    EditProfile, // your own card's (board 9b): your profile, the same page, editable
    OfferTeleport,
    Pay,
    AddFriend,
    RequestTeleport,
    FindOnMap,
    Call,
    Share,
    InviteToGroup,
    ZoomIn,      // look at (nearby)
    ChatHistory, // the transcript
    CopyName,
    CopySlurl,
    CopyLine, // the chat line the menu opened on
    More,     // the menu's submenu
    RemoveFriend,
    Block,
    Unblock,
    Report,
    // a friend's permissions from the menu (owner, 2026-11-29): the card's three switches as check rows
    Permissions, // the menu's row that opens them (Add friend's place)
    PermOnline,  // "Can see when I'm online"
    PermMap,     // "Can find me on the map"
    PermEdit,    // "Can edit my objects" (granting asks first, as the card's switch)
    PermNote     // what they allow you (muted, runs nothing)
};

// Rule 8.4: hurts someone or cannot be undone (the last group of a menu, never on a face).
inline bool harmful(Act a) { return a == Act::RemoveFriend || a == Act::Block || a == Act::Report; }
// Rule 6.5: destroys (the bad colour). Report destroys nothing; Unblock undoes.
inline bool destroys(Act a) { return a == Act::RemoveFriend || a == Act::Block; }

// The kind of list a name was clicked in, for RLVa's @shownames as classic checks it there:
//  Contacts: a friends / recent / blocked list (classic PeopleContextMenu): names are not checked, but
//            friendship needs the name (can_add / can_delete);
//  Chat:     a chat line's or a notification's name (classic NearbyPeopleContextMenu): a hidden name
//            keeps offer / request teleport, zoom, the land tools, block and report;
//  Radar:    People's Nearby (the radar list, fsradarlistctrl.cpp / fspanelradar.cpp): a hidden name
//            gets no menu, no gear and no double-click action: nothing.
enum class List
{
    Contacts,
    Chat,
    Radar
};

// What is known about the person (the controller asks the viewer).
struct Facts
{
    bool self     = false; // the agent
    bool hidden   = false; // RLVa @shownames hides their name
    bool friendOf = false;
    bool blocked  = false;
    bool line     = false; // opened on a chat line (Copy this line)
    List list     = List::Chat;
    bool canFriend = true; // RLVa shows their name: friendship may be offered or ended (every list)
    // possible now (greyed when not): RLVa @sendim / @startim, @tplure under @showloc, @pay, @share ...
    bool canMessage = false, canOfferTeleport = false, canPay = false, canMap = false, canCall = false, canShare = false,
         canBlock = false;
    // applies at all (absent when not)
    bool canZoom = false, hasHistory = false;
    // a friend: what you grant them (the card's switches)
    bool grantOnline = false, grantMap = false, grantEdit = false;
};

struct Item
{
    Act  act;
    bool on         = true;  // greyed when false
    bool accent     = false; // filled (the face's first)
    bool groupStart = false; // a separator before it
    bool bad        = false; // the bad colour (destroys)
    bool check      = false, checked = false; // a check row (a friend's permission) and its tick
    bool note       = false; // a muted line that runs nothing (what a friend allows you)
};

struct Card
{
    std::vector<Item> face;
    bool              addFriend = false; // the button under the face
    bool              addFriendOn = true; // greyed: RLVa hides the name (classic can_add)
    bool              perms     = false; // a friend's three permissions
    std::vector<Item> more;
};

namespace detail
{
inline Item item(Act a, bool on = true) { return Item{ a, on, false, false, destroys(a) }; }

// The rows the card's more button and the menu's More share (nothing harmful).
inline void rest(const Facts& f, std::vector<Item>& out)
{
    out.push_back(item(Act::RequestTeleport));
    if (f.hidden)
    {
        if (f.canZoom)
            out.push_back(item(Act::ZoomIn));
        return;
    }
    out.push_back(item(Act::FindOnMap, f.canMap));
    out.push_back(item(Act::Call, f.canCall));
    out.push_back(item(Act::Share, f.canShare));
    out.push_back(item(Act::InviteToGroup));
    if (f.canZoom)
        out.push_back(item(Act::ZoomIn));
    if (f.hasHistory)
        out.push_back(item(Act::ChatHistory));
    out.push_back(item(Act::CopyName));
    out.push_back(item(Act::CopySlurl));
}

// The last group: Remove friend, Block (or Unblock), Report; a separator before it.
inline void harm(const Facts& f, std::vector<Item>& out)
{
    const size_t first = out.size();
    if (f.friendOf && !f.hidden)
        out.push_back(item(Act::RemoveFriend, f.canFriend));
    out.push_back(f.blocked ? item(Act::Unblock) : item(Act::Block, f.canBlock));
    out.push_back(item(Act::Report));
    if (first > 0)
        out[first].groupStart = true;
}
} // namespace detail

inline Card card(const Facts& f)
{
    Card c;
    if (f.self)
    {
        c.face.push_back(detail::item(Act::EditProfile));
        c.face.back().accent = true;
        return c;
    }
    if (f.hidden && f.list == List::Radar)
        return c; // the radar offers nothing for a hidden name
    if (f.hidden)
        c.face = { detail::item(Act::OfferTeleport, f.canOfferTeleport) };
    else
        c.face = { detail::item(Act::Message, f.canMessage), detail::item(Act::Profile),
                   detail::item(Act::OfferTeleport, f.canOfferTeleport), detail::item(Act::Pay, f.canPay) };
    c.face.front().accent = true;
    c.addFriend           = !f.friendOf && !f.hidden;
    c.addFriendOn         = f.canFriend;
    c.perms               = f.friendOf && !f.hidden;
    detail::rest(f, c.more);
    detail::harm(f, c.more);
    return c;
}

// The menu's More: Pay and the card's more rows that are not harm.
inline std::vector<Item> moreMenu(const Facts& f)
{
    std::vector<Item> m;
    if (f.self || (f.hidden && f.list == List::Radar))
        return m;
    if (!f.hidden)
        m.push_back(detail::item(Act::Pay, f.canPay));
    detail::rest(f, m);
    return m;
}

// A friend's permissions are offered: a friend whose name shows (RLVa: friendship needs the name), not you.
inline bool hasPerms(const Facts& f) { return f.friendOf && !f.self && !f.hidden && f.canFriend; }

// Permissions ›: the card's three switches as check rows (ticked: granted), then what they allow you.
inline std::vector<Item> permsMenu(const Facts& f)
{
    std::vector<Item> m;
    if (!hasPerms(f))
        return m;
    for (const auto& p : { std::make_pair(Act::PermOnline, f.grantOnline), std::make_pair(Act::PermMap, f.grantMap),
                           std::make_pair(Act::PermEdit, f.grantEdit) })
    {
        Item i{ p.first };
        i.check   = true;
        i.checked = p.second;
        m.push_back(i);
    }
    Item note{ Act::PermNote };
    note.on         = false;
    note.note       = true;
    note.groupStart = true;
    m.push_back(note);
    return m;
}

inline std::vector<Item> menu(const Facts& f)
{
    std::vector<Item> m;
    if (f.self)
    {
        m.push_back(detail::item(Act::EditProfile));
        if (f.line)
            m.push_back(detail::item(Act::CopyLine));
        return m;
    }
    if (f.hidden && f.list == List::Radar)
        return m;
    if (!f.hidden)
    {
        m.push_back(detail::item(Act::Message, f.canMessage));
        m.push_back(detail::item(Act::Profile));
        if (!f.friendOf)
            m.push_back(detail::item(Act::AddFriend, f.canFriend));
        else if (hasPerms(f))
            m.push_back(detail::item(Act::Permissions)); // (where a stranger has Add friend)
    }
    m.push_back(detail::item(Act::OfferTeleport, f.canOfferTeleport));
    if (!moreMenu(f).empty())
        m.push_back(detail::item(Act::More));
    if (f.line)
        m.push_back(detail::item(Act::CopyLine));
    detail::harm(f, m);
    return m;
}

// ---- what the card shows of them ----

struct Shown
{
    std::string name, user;   // the name on the card; the user name in its caption ("" when hidden)
    bool picture    = false;  // their profile picture may show
    bool friendMark = false;  // the friend colour; the icon too when SLFriendIcon is on (decision 7: where people are listed or shown)
};

// `hidden`: RLVa's @shownames hides them; `known`: the name cache has them; `anonym`: classic
// RlvStrings::getAnonym for them; `loading`: the text while the name is not known yet.
inline Shown shown(bool hidden, bool known, bool friendOf, const std::string& display, const std::string& account,
                   const std::string& anonym, const std::string& loading)
{
    Shown s;
    if (hidden)
    {
        s.name = known && !anonym.empty() ? anonym : loading;
        return s; // no user name, no picture, no friend mark: each would tell who it is
    }
    s.name       = known && !display.empty() ? display : loading;
    s.user       = known ? account : std::string();
    s.picture    = true;
    s.friendMark = friendOf;
    return s;
}

// "a · b": the caption's parts, empty ones left out.
inline std::string dotJoin(std::initializer_list<std::string> parts)
{
    std::string out;
    for (const std::string& p : parts)
    {
        if (p.empty())
            continue;
        if (!out.empty())
            out += " \xC2\xB7 ";
        out += p;
    }
    return out;
}

// The avatar hover card's line (a name pointed at, ssnewuichatcards.cpp): a friend's starts with
// `friendWord` ("Friend"), so the friend colour is never the only cue while the friend icon is off
// (the owner, 2026-11-29: friends are the colour alone by default; rule 6 exception); then their
// profile's caption and bio, " — " between.
inline std::string hoverCardText(bool friendOf, const std::string& friendWord, const std::string& caption, const std::string& bio)
{
    const std::string profile = caption.empty() ? bio : bio.empty() ? caption : caption + " \xE2\x80\x94 " + bio;
    return dotJoin({ friendOf ? friendWord : std::string(), profile });
}

// "a", "a and b", "a, b and c".
inline std::string listJoin(const std::vector<std::string>& parts, const std::string& andWord)
{
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i)
            out += i + 1 == parts.size() ? " " + andWord + " " : ", ";
        out += parts[i];
    }
    return out;
}

namespace detail
{
// Finite by its bits: a NaN or infinity compares unreliably under /fp:fast.
inline bool finite(double d)
{
    std::uint64_t bits = 0;
    std::memcpy(&bits, &d, sizeof bits);
    return (bits & 0x7ff0000000000000ull) != 0x7ff0000000000000ull;
}
inline float sane(float v, float fallback)
{
    return finite(double(v)) && v > -1e6f && v < 1e6f ? v : fallback;
}
} // namespace detail

// Whole metres away, or -1 (not a finite, sensible distance).
inline int metres(double d)
{
    if (!detail::finite(d) || d < 0.0 || d > 1e6)
        return -1;
    return int(d + 0.5);
}

// ---- sizes: the document's (ssnewuipersondocs.h kPersonRml), kept in step; dp ----
constexpr float kCardW      = 348.f; // board 8
constexpr float kCardPadDp  = 10.f;
constexpr float kCardGapDp  = 10.f;
constexpr float kPictureDp  = 40.f;
constexpr float kButtonDp   = 22.f;
// a friend's permissions: 1 dp line, 8 dp in, the "Friendship" caption (14 + 2), three 28 dp switch
// rows, and the line of what they allow you (4 + 14)
constexpr float kPermsDp    = 1.f + 8.f + 16.f + 3.f * 28.f + 18.f;
constexpr float kMenuW      = 212.f; // board 8
constexpr float kMenuPadDp  = 6.f;
constexpr float kRowDp      = 28.f;
constexpr float kSepDp      = 11.f;  // 1 dp, 5 dp either side
constexpr float kGapDp      = 4.f;   // between a name and its card
constexpr float kBesideDp   = 16.f;  // between a panel and the card beside it (board 9)
constexpr float kBesideTopDp = 32.f; // the card's top under the panel's (board 9)
constexpr float kMarginDp   = 8.f;   // from the screen's edges
constexpr float kSubGapDp   = 2.f;   // between a menu and its submenu
constexpr float kNoteDp     = 36.f;  // a menu's muted note: two 14 dp lines, 4 dp above and below

// Height with its 1 dp borders.
inline float cardHeight(const Card& c)
{
    float h = 2.f + 2.f * kCardPadDp + kPictureDp;
    if (!c.face.empty())
        h += kCardGapDp + kButtonDp;
    if (c.addFriend)
        h += kCardGapDp + kButtonDp;
    if (c.perms)
        h += kCardGapDp + kPermsDp;
    return h;
}

inline float menuHeight(const std::vector<Item>& items)
{
    float h = 2.f + 2.f * kMenuPadDp;
    for (const Item& i : items)
        h += (i.note ? kNoteDp : kRowDp) + (i.groupStart ? kSepDp : 0.f);
    return h;
}

// ---- placement (dp, top-left origin, y down) ----
struct Rect
{
    float x = 0, y = 0, w = 0, h = 0;
};
struct Screen
{
    float left = 0, top = 0, right = 0, bottom = 0;
};
struct Pos
{
    float x = 0, y = 0;
};

namespace detail
{
inline float clampIn(float v, float size, float lo, float hi)
{
    v = sane(v, lo);
    return std::max(lo, std::min(v, hi - size)); // the start wins when it does not fit
}
} // namespace detail

// The card under the name, its left edge at the name's; above it when there is no room below; kept
// inside the screen.
inline Pos placeCard(const Rect& name, float w, float h, const Screen& s)
{
    Pos         p;
    const float lo = s.left + kMarginDp, hi = s.right - kMarginDp;
    const float nx = detail::sane(name.x, lo), ny = detail::sane(name.y, s.top), nh = detail::sane(name.h, 0.f);
    p.x               = detail::clampIn(nx, w, lo, hi);
    const float below = ny + nh + kGapDp, above = ny - kGapDp - h;
    if (below + h <= s.bottom - kMarginDp)
        p.y = below;
    else if (above >= s.top + kMarginDp)
        p.y = above;
    else
        p.y = detail::clampIn(below, h, s.top + kMarginDp, s.bottom - kMarginDp);
    return p;
}

// The card beside a panel (a row of People, a notification card): right of it, else left of it, its top
// `topOffset` under the panel's (board 9: kBesideTopDp; level with a notification card: 0); over it when
// neither side has room; kept inside the screen.
inline Pos placeBeside(const Rect& panel, float w, float h, const Screen& s, float topOffset = kBesideTopDp)
{
    const float lo = s.left + kMarginDp, hi = s.right - kMarginDp;
    const float px = detail::sane(panel.x, lo), py = detail::sane(panel.y, s.top), pw = detail::sane(panel.w, 0.f);
    Pos         p;
    if (px + pw + kBesideDp + w <= hi)
        p.x = px + pw + kBesideDp;
    else if (px - kBesideDp - w >= lo)
        p.x = px - kBesideDp - w;
    else
        p.x = detail::clampIn(px + pw - w, w, lo, hi);
    p.y = detail::clampIn(py + detail::sane(topOffset, kBesideTopDp), h, s.top + kMarginDp, s.bottom - kMarginDp);
    return p;
}

// A menu at the pointer, down and right of it; left of it, above it, where it would leave the screen.
inline Pos placeMenu(float px, float py, float w, float h, const Screen& s)
{
    px = detail::sane(px, s.left + kMarginDp);
    py = detail::sane(py, s.top + kMarginDp);
    Pos p{ px, py };
    if (p.x + w > s.right - kMarginDp)
        p.x = px - w;
    if (p.y + h > s.bottom - kMarginDp)
        p.y = py - h;
    p.x = detail::clampIn(p.x, w, s.left + kMarginDp, s.right - kMarginDp);
    p.y = detail::clampIn(p.y, h, s.top + kMarginDp, s.bottom - kMarginDp);
    return p;
}

// A submenu beside its menu, its first row level with the row at `rowY`: right, else left.
inline Pos placeSub(const Rect& menu, float rowY, float w, float h, const Screen& s)
{
    Pos p;
    p.x = menu.x + menu.w + kSubGapDp;
    if (p.x + w > s.right - kMarginDp)
        p.x = menu.x - kSubGapDp - w;
    p.x = detail::clampIn(p.x, w, s.left + kMarginDp, s.right - kMarginDp);
    p.y = detail::clampIn(rowY - kMenuPadDp, h, s.top + kMarginDp, s.bottom - kMarginDp);
    return p;
}

// ---- fix round 1 (review of 247fb71bfc) ----

// An open menu keeps the rows it showed (none come or go while it is open, rule 9.8); each takes its
// greyed state from `now`, and one gone from `now` is greyed in place. Nothing shown yet: `now`.
inline std::vector<Item> freeze(const std::vector<Item>& shown, const std::vector<Item>& now)
{
    if (shown.empty())
        return now;
    std::vector<Item> out = shown;
    for (Item& i : out)
    {
        bool on = false, checked = i.checked;
        for (const Item& n : now)
            if (n.act == i.act)
            {
                on      = n.on;
                checked = n.checked; // (a friend's permission: its tick follows the grant)
            }
        i.on      = on;
        i.checked = checked;
    }
    return out;
}

// Two rectangles share some area (touching edges do not); a garbage one shares none.
inline bool overlaps(const Rect& a, const Rect& b)
{
    for (float v : { a.x, a.y, a.w, a.h, b.x, b.y, b.w, b.h })
        if (!detail::finite(double(v)) || v < -1e6f || v > 1e6f)
            return false;
    return a.w > 0.f && a.h > 0.f && b.w > 0.f && b.h > 0.f && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h &&
           b.y < a.y + a.h;
}

// What a friend lets you see, in words (the [WHAT] of "They let you [WHAT]"); "" when nothing.
struct AllowWords
{
    std::string online;   // "see them online"
    std::string onMap;    // "on the map" (after "see them online")
    std::string findMap;  // "find them on the map" (alone)
    std::string edit;     // "edit their objects"
    std::string andWord;  // "and"
};
inline std::string allowText(bool online, bool map, bool edit, const AllowWords& w)
{
    std::string out;
    if (online)
        out = w.online + (map ? " " + w.andWord + " " + w.onMap : std::string());
    else if (map)
        out = w.findMap;
    if (edit)
        out = out.empty() ? w.edit : out + (online && map ? ", " : " ") + w.andWord + " " + w.edit;
    return out;
}

// How far away, as the radar says it: an avatar at an unknown altitude (AVATAR_UNKNOWN_Z_OFFSET,
// z == -1) is "over" the draw distance; -1 metres when nothing sensible can be said.
struct Away
{
    int  metres = -1;
    bool beyond = false;
};
inline Away away(double distance, double z, double farClip)
{
    Away a;
    if (z == -1.0)
    {
        a.metres = metres(farClip);
        a.beyond = a.metres >= 0;
        return a;
    }
    a.metres = metres(distance);
    return a;
}

// A friend's presence dot: 1 online (or here, whether or not they share their status), 2 the empty
// ring (neither), 0 none (not a friend, or a hidden name).
inline int presenceDot(bool friendMark, bool online, bool here)
{
    return !friendMark ? 0 : online || here ? 1 : 2;
}

// Under RLVa's @shownames in a nearby list: what the classic nearby menu still offers there
// (LLPanelPeopleMenus::NearbyPeopleContextMenu: offer / request teleport, zoom in, the manage menu, block,
// report). Everything else would name them.
inline bool runsHidden(const std::string& id)
{
    for (const char* ok : { "offer_tp", "request_tp", "zoom", "block", "unblock", "report", "freeze", "eject", "estate_home", "estate_kick",
                            "estate_ban" })
        if (id == ok)
            return true;
    return false;
}

// A friend's three switches: the click that follows RmlUi's dblclick on a switch is the double click's
// second press, not a second toggle (deliberate fast clicks without a dblclick toggle each time); a
// switch whose question (modify rights) is still open takes no more.
struct PermGuard
{
    static constexpr double kStale = 1.0; // s: a dblclick whose click never came stops counting
    double                  at[3]   = { -1e9, -1e9, -1e9 };
    void doubled(int i, double now)
    {
        if (i >= 0 && i < 3)
            at[i] = detail::finite(now) ? now : -1e9;
    }
    bool allow(int i, bool asking, double now)
    {
        if (i < 0 || i >= 3 || asking)
            return false;
        const double was = at[i];
        at[i]            = -1e9;
        return !(detail::finite(now) && now >= was && now - was < kStale);
    }
};

// The action's id for SSNewUIPerson::run ("" for the card's own: Copy this line, More).
inline const char* actionId(Act a)
{
    switch (a)
    {
        case Act::Message: return "im";
        case Act::Profile:
        case Act::EditProfile: return "profile";
        case Act::OfferTeleport: return "offer_tp";
        case Act::Pay: return "pay";
        case Act::AddFriend: return "friend";
        case Act::RequestTeleport: return "request_tp";
        case Act::FindOnMap: return "map";
        case Act::Call: return "call";
        case Act::Share: return "share";
        case Act::InviteToGroup: return "invite";
        case Act::ZoomIn: return "zoom";
        case Act::ChatHistory: return "history";
        case Act::CopyName: return "copy_full";
        case Act::CopySlurl: return "copy_slurl";
        case Act::RemoveFriend: return "unfriend";
        case Act::Block: return "block";
        case Act::Unblock: return "unblock";
        case Act::Report: return "report";
        case Act::PermOnline: return "perm_online";
        case Act::PermMap: return "perm_map";
        case Act::PermEdit: return "perm_edit";
        case Act::CopyLine:
        case Act::More:
        case Act::Permissions:
        case Act::PermNote: return "";
    }
    return "";
}

// Whether action `id` runs for someone in a list of `list`'s kind, `named`: RLVa shows their name. One
// rule for run() and for every row that offers it, so a refused action is never an enabled row.
inline bool allowed(List list, const std::string& id, bool named)
{
    if (named)
        return true;
    if (id == "friend" || id == "unfriend" || id.rfind("perm_", 0) == 0)
        return false; // every list (classic can_add / can_delete; the radar's too); a friend's permissions with it
    switch (list)
    {
        case List::Contacts: return true;
        case List::Chat: return runsHidden(id);
        case List::Radar: return false;
    }
    return false;
}

// A native window's classic map draws (and may be covered) only where its window shows it: not
// minimised, not folded to its edge tab (docked and collapsed, unless out beside its pin).
inline bool mapDrawn(bool minimised, bool docked, bool collapsed, bool borrowed)
{
    return !minimised && !(docked && collapsed && !borrowed);
}

// The picture's stand-in: the first letters of the first two words ("Pip Larkspur" -> "PL"), ASCII
// upper-cased, a UTF-8 letter kept whole (a cut one left out).
inline std::string initials(const std::string& name)
{
    std::string out;
    int         words = 0;
    for (size_t i = 0; i < name.size() && words < 2;)
    {
        if (std::isspace(static_cast<unsigned char>(name[i])))
        {
            ++i;
            continue;
        }
        size_t              len = 1;
        const unsigned char c   = static_cast<unsigned char>(name[i]);
        if (c >= 0xF0)
            len = 4;
        else if (c >= 0xE0)
            len = 3;
        else if (c >= 0xC0)
            len = 2;
        if (i + len <= name.size())
        {
            std::string letter = name.substr(i, len);
            if (len == 1)
                letter[0] = char(std::toupper(c));
            out += letter;
        }
        ++words;
        while (i < name.size() && !std::isspace(static_cast<unsigned char>(name[i])))
            ++i;
    }
    return out;
}
} // namespace ssperson
