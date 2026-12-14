// Tests for indra/newview/ssnewuipersoncard.h: the person card and the person menu (#703, task 20,
// board 8, decision 7, rules 7.9 and 8.4). The card's face in order of likelihood (Message filled,
// Profile, Offer teleport, Pay, the more button), Add friend under it for someone who is not a friend,
// the rest behind the more button with Remove friend, Block and Report as its last group; a friend's
// card with the three permissions; the right-click menu (Message, Profile, Add friend, Offer teleport,
// More, Copy this line, then Remove friend, Block, Report); Block and Remove friend in the bad colour,
// Report not; harm only in a menu's last group, never on a face; RLVa's @shownames as the classic
// nearby list's menu (the anonym, no picture, no user name, no friend mark; only Offer and Request
// teleport, Look at, Block and Report); the card, menu and submenu kept inside the screen.
// Built and run by scripts/check/checks/newui_person.py.
#include "ssnewuipersoncard.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using ssperson::Act;
using ssperson::Item;

static std::vector<Act> acts(const std::vector<Item>& items)
{
    std::vector<Act> out;
    for (const Item& i : items)
        out.push_back(i.act);
    return out;
}

static const Item* find(const std::vector<Item>& items, Act a)
{
    for (const Item& i : items)
        if (i.act == a)
            return &i;
    return nullptr;
}

// Someone nearby, not a friend, everything possible (board 8's Pip Larkspur).
static ssperson::Facts stranger()
{
    ssperson::Facts f;
    f.canMessage = f.canOfferTeleport = f.canPay = f.canMap = f.canCall = f.canShare = f.canBlock = f.canZoom = true;
    return f;
}

static void cardFace()
{
    const ssperson::Card c = ssperson::card(stranger());
    // board 8: Message (filled), Profile, Offer teleport, Pay; then the more button
    CHECK((acts(c.face) == std::vector<Act>{ Act::Message, Act::Profile, Act::OfferTeleport, Act::Pay }));
    CHECK(!c.face.empty() && c.face[0].accent);
    for (size_t i = 1; i < c.face.size(); ++i)
        CHECK(!c.face[i].accent); // only the first may be filled (rule 8.4)
    CHECK(c.addFriend);           // not a friend: Add friend under the actions
    CHECK(!c.perms);              // not a friend: no permissions
    CHECK(!c.more.empty());

    ssperson::Facts f = stranger();
    f.friendOf        = true;
    const ssperson::Card fc = ssperson::card(f);
    CHECK(!fc.addFriend); // a friend: no Add friend (board 9)
    CHECK(fc.perms);      // and the three permissions
    CHECK(acts(fc.face) == acts(c.face));
}

static void destroysIsBad()
{
    // rule 6.5 / 8.4: Block and Remove friend in the bad colour; Report and Unblock destroy nothing
    CHECK(ssperson::destroys(Act::Block));
    CHECK(ssperson::destroys(Act::RemoveFriend));
    CHECK(!ssperson::destroys(Act::Report));
    CHECK(!ssperson::destroys(Act::Unblock));
    CHECK(ssperson::harmful(Act::Report));
    for (int bits = 0; bits < 16; ++bits)
    {
        ssperson::Facts f = stranger();
        f.friendOf = bits & 1;
        f.blocked  = bits & 2;
        f.line     = bits & 4;
        f.hidden   = bits & 8;
        const ssperson::Card c = ssperson::card(f);
        for (const std::vector<Item>* list : { &c.face, &c.more })
            for (const Item& i : *list)
                CHECK(i.bad == ssperson::destroys(i.act));
        for (const Item& i : ssperson::menu(f))
            CHECK(i.bad == ssperson::destroys(i.act));
        for (const Item& i : ssperson::moreMenu(f))
            CHECK(!i.bad);
    }
}

// Harm only in a menu's last group: a separator before it, nothing harmless after it, nothing harmful
// before it; never on a face.
static void harmLastGroup(const std::vector<Item>& items, bool expectHarm)
{
    bool inHarm = false;
    for (const Item& i : items)
    {
        const bool harm = ssperson::harmful(i.act) || i.act == Act::Unblock; // Unblock stands in Block's place
        if (harm && !inHarm)
        {
            inHarm = true;
            CHECK(i.groupStart);
        }
        CHECK(inHarm == harm); // nothing harmless after the group starts
        if (!harm)
            CHECK(!i.groupStart);
    }
    CHECK(inHarm == expectHarm);
}

static void nothingHarmfulOnTheFace()
{
    for (int bits = 0; bits < 16; ++bits)
    {
        ssperson::Facts f = stranger();
        f.friendOf = bits & 1;
        f.blocked  = bits & 2;
        f.line     = bits & 4;
        f.hidden   = bits & 8;
        const ssperson::Card c = ssperson::card(f);
        for (const Item& i : c.face)
            CHECK(!ssperson::harmful(i.act) && i.act != Act::Unblock);
        harmLastGroup(c.more, true);
        harmLastGroup(ssperson::menu(f), true);
        harmLastGroup(ssperson::moreMenu(f), false);
    }
}

static void cardMoreOrder()
{
    ssperson::Facts f = stranger();
    f.friendOf        = true;
    f.hasHistory      = true;
    const ssperson::Card c = ssperson::card(f);
    // decision 7: the rest of the classic contact menu, then Remove friend, Block, Report
    CHECK((acts(c.more) == std::vector<Act>{ Act::RequestTeleport, Act::FindOnMap, Act::Call, Act::Share, Act::InviteToGroup,
                                             Act::ZoomIn, Act::ChatHistory, Act::CopyName, Act::CopySlurl, Act::RemoveFriend,
                                             Act::Block, Act::Report }));
    CHECK(find(c.more, Act::RemoveFriend)->groupStart);
    // Block and Report last, in that order (board 8)
    CHECK(c.more.size() >= 2 && c.more[c.more.size() - 2].act == Act::Block && c.more.back().act == Act::Report);
    // not a friend: no Remove friend; Block opens the group
    const ssperson::Card s = ssperson::card(stranger());
    CHECK(!find(s.more, Act::RemoveFriend));
    CHECK(find(s.more, Act::Block)->groupStart);
}

static void blockedShowsUnblock()
{
    ssperson::Facts f = stranger();
    f.blocked         = true;
    const ssperson::Card c = ssperson::card(f);
    CHECK(find(c.more, Act::Unblock) && !find(c.more, Act::Block));
    CHECK(!find(c.more, Act::Unblock)->bad);
    CHECK(c.more.back().act == Act::Report);
    CHECK(find(ssperson::menu(f), Act::Unblock) && !find(ssperson::menu(f), Act::Block));
}

static void absentOrGreyed()
{
    // what cannot apply is absent (look at someone not here; a history that does not exist)
    ssperson::Facts f = stranger();
    f.canZoom         = false;
    f.hasHistory      = false;
    const ssperson::Card c = ssperson::card(f);
    CHECK(!find(c.more, Act::ZoomIn));
    CHECK(!find(c.more, Act::ChatHistory));
    // restricted (RLVa @sendim, @tplure / @showloc, @pay) or not possible now: shown, greyed (the face
    // keeps its shape)
    f.canMessage       = false;
    f.canOfferTeleport = false;
    f.canPay           = false;
    const ssperson::Card g = ssperson::card(f);
    CHECK(g.face.size() == 4);
    CHECK(find(g.face, Act::Message) && !find(g.face, Act::Message)->on);
    CHECK(find(g.face, Act::OfferTeleport) && !find(g.face, Act::OfferTeleport)->on);
    CHECK(find(g.face, Act::Pay) && !find(g.face, Act::Pay)->on);
    CHECK(find(g.face, Act::Profile)->on);
    CHECK(!find(ssperson::menu(f), Act::Message)->on);
    CHECK(!find(ssperson::menu(f), Act::OfferTeleport)->on);
    CHECK(!find(ssperson::moreMenu(f), Act::Pay)->on);
    f.canBlock = false;
    CHECK(find(ssperson::card(f).more, Act::Block) && !find(ssperson::card(f).more, Act::Block)->on);
    f.canShare = f.canMap = f.canCall = false;
    const ssperson::Card m = ssperson::card(f);
    CHECK(!find(m.more, Act::Share)->on && !find(m.more, Act::FindOnMap)->on && !find(m.more, Act::Call)->on);
}

static void rightClickMenu()
{
    ssperson::Facts f = stranger();
    f.line            = true;
    const std::vector<Item> m = ssperson::menu(f);
    // board 8: Message, Profile, Add friend, Offer teleport, More, Copy this line | Block, Report
    CHECK((acts(m) == std::vector<Act>{ Act::Message, Act::Profile, Act::AddFriend, Act::OfferTeleport, Act::More, Act::CopyLine,
                                        Act::Block, Act::Report }));
    CHECK(find(m, Act::Block)->groupStart && find(m, Act::Block)->bad);
    CHECK(!find(m, Act::Report)->groupStart && !find(m, Act::Report)->bad);
    for (const Item& i : m)
        CHECK(!i.accent); // a menu has no filled row
    // a name, not a line: no Copy this line
    CHECK(!find(ssperson::menu(stranger()), Act::CopyLine));
    // a friend: no Add friend; Remove friend (bad) opens the last group, before Block
    f.friendOf = true;
    const std::vector<Item> fm = ssperson::menu(f);
    CHECK(!find(fm, Act::AddFriend));
    CHECK((acts(fm) == std::vector<Act>{ Act::Message, Act::Profile, Act::Permissions, Act::OfferTeleport, Act::More, Act::CopyLine,
                                         Act::RemoveFriend, Act::Block, Act::Report }));
    CHECK(find(fm, Act::RemoveFriend)->groupStart && find(fm, Act::RemoveFriend)->bad);
    CHECK(!find(fm, Act::Block)->groupStart);
}

static void moreSubmenu()
{
    ssperson::Facts f = stranger();
    f.hasHistory      = true;
    const std::vector<Item> sub = ssperson::moreMenu(f);
    // the card's face and more rows that the menu's face does not have, nothing harmful
    CHECK((acts(sub) == std::vector<Act>{ Act::Pay, Act::RequestTeleport, Act::FindOnMap, Act::Call, Act::Share, Act::InviteToGroup,
                                          Act::ZoomIn, Act::ChatHistory, Act::CopyName, Act::CopySlurl }));
}

static void namesHidden()
{
    // RLVa @shownames: as the classic nearby list's menu under it: offer and request a teleport, look
    // at, block, report; nothing that names them (profile, IM, friendship, copy name, map)
    ssperson::Facts f = stranger();
    f.hidden          = true;
    f.friendOf        = true; // never shown: a friend mark would tell who it is
    f.hasHistory      = true;
    const ssperson::Card c = ssperson::card(f);
    CHECK((acts(c.face) == std::vector<Act>{ Act::OfferTeleport }));
    CHECK(c.face[0].accent);
    CHECK(!c.addFriend);
    CHECK(!c.perms);
    CHECK((acts(c.more) == std::vector<Act>{ Act::RequestTeleport, Act::ZoomIn, Act::Block, Act::Report }));
    CHECK((acts(ssperson::menu(f)) == std::vector<Act>{ Act::OfferTeleport, Act::More, Act::Block, Act::Report }));
    CHECK((acts(ssperson::moreMenu(f)) == std::vector<Act>{ Act::RequestTeleport, Act::ZoomIn }));
    f.line    = true; // the line itself is shown already (anonymised): it may be copied
    f.canZoom = false;
    CHECK((acts(ssperson::menu(f)) == std::vector<Act>{ Act::OfferTeleport, Act::More, Act::CopyLine, Act::Block, Act::Report }));
    CHECK((acts(ssperson::card(f).more) == std::vector<Act>{ Act::RequestTeleport, Act::Block, Act::Report }));
}

static void presentation()
{
    // the name shown: the display name, or under @shownames the anonym (classic RlvStrings::getAnonym);
    // while the name is not known yet, the loading text either way
    ssperson::Shown s = ssperson::shown(false, true, true, "Wren Halloway", "wren.halloway", "A resident", "Loading...");
    CHECK(s.name == "Wren Halloway" && s.user == "wren.halloway" && s.picture && s.friendMark);
    s = ssperson::shown(false, true, false, "Pip Larkspur", "pip.larkspur", "A resident", "Loading...");
    CHECK(s.name == "Pip Larkspur" && !s.friendMark); // not a friend: text colour, no icon (board 8)
    s = ssperson::shown(true, true, true, "Wren Halloway", "wren.halloway", "A resident", "Loading...");
    CHECK(s.name == "A resident" && s.user.empty() && !s.picture && !s.friendMark);
    s = ssperson::shown(true, false, false, "", "", "", "Loading...");
    CHECK(s.name == "Loading..." && s.user.empty() && !s.picture);
    s = ssperson::shown(false, false, true, "", "", "", "Loading...");
    CHECK(s.name == "Loading..." && s.user.empty() && s.picture && s.friendMark);
    // the caption: user name and distance (or a friend's presence), " · " between
    CHECK(ssperson::dotJoin({ "pip.larkspur", "8 m away" }) == "pip.larkspur \xC2\xB7 8 m away");
    CHECK(ssperson::dotJoin({ "", "8 m away" }) == "8 m away");
    CHECK(ssperson::dotJoin({}) == "");
    // the hover card (a name pointed at): a friend's says Friend first, so the friend colour is never the
    // only cue while the friend icon is off (the owner, 2026-11-29); then the profile's caption and bio
    CHECK(ssperson::hoverCardText(true, "Friend", "", "") == "Friend");
    CHECK(ssperson::hoverCardText(true, "Friend", "Builder", "Hello") == "Friend \xC2\xB7 Builder \xE2\x80\x94 Hello");
    CHECK(ssperson::hoverCardText(false, "Friend", "Builder", "Hello") == "Builder \xE2\x80\x94 Hello");
    CHECK(ssperson::hoverCardText(false, "Friend", "", "Hello") == "Hello");
    CHECK(ssperson::hoverCardText(false, "Friend", "Builder", "") == "Builder");
    // a whole metre, never "nan" or a negative distance
    CHECK(ssperson::metres(8.4) == 8);
    CHECK(ssperson::metres(-3.0) == -1);
    CHECK(ssperson::metres(std::nan("")) == -1);
    CHECK(ssperson::metres(1e12) == -1);
    // what a friend allows you, in words: "see them online, find them on the map and edit their objects"
    CHECK(ssperson::listJoin({ "a" }, "and") == "a");
    CHECK(ssperson::listJoin({ "a", "b" }, "and") == "a and b");
    CHECK(ssperson::listJoin({ "a", "b", "c" }, "and") == "a, b and c");
    CHECK(ssperson::listJoin({}, "and") == "");
}

static void yourself()
{
    ssperson::Facts f = stranger();
    f.self            = true;
    const ssperson::Card c = ssperson::card(f);
    // board 9b: your own card's filled first action is Edit profile (your profile is the same page, editable)
    CHECK((acts(c.face) == std::vector<Act>{ Act::EditProfile }));
    CHECK(c.face[0].accent);
    CHECK(std::string(ssperson::actionId(Act::EditProfile)) == "profile");
    CHECK(!ssperson::harmful(Act::EditProfile) && !ssperson::destroys(Act::EditProfile));
    CHECK(!c.addFriend && !c.perms);
    CHECK(c.more.empty());
    CHECK((acts(ssperson::menu(f)) == std::vector<Act>{ Act::EditProfile }));
    f.line = true;
    CHECK((acts(ssperson::menu(f)) == std::vector<Act>{ Act::EditProfile, Act::CopyLine }));
    CHECK(ssperson::moreMenu(f).empty());
}

static void sizes()
{
    // the document's fixed sizes (ssnewuipersondocs.h kPersonRml)
    ssperson::Card c = ssperson::card(stranger());
    const float base = 2.f + 2.f * ssperson::kCardPadDp + ssperson::kPictureDp;
    CHECK(ssperson::cardHeight(c) == base + 2.f * (ssperson::kCardGapDp + ssperson::kButtonDp));
    c.addFriend = false;
    CHECK(ssperson::cardHeight(c) == base + ssperson::kCardGapDp + ssperson::kButtonDp);
    c.perms = true;
    CHECK(ssperson::cardHeight(c) == base + ssperson::kCardGapDp + ssperson::kButtonDp + ssperson::kCardGapDp + ssperson::kPermsDp);
    c.perms = false;
    c.face.clear();
    CHECK(ssperson::cardHeight(c) == base);
    const std::vector<Item> m = ssperson::menu(stranger());
    CHECK(ssperson::menuHeight(m) == 2.f + 2.f * ssperson::kMenuPadDp + float(m.size()) * ssperson::kRowDp + ssperson::kSepDp);
    // dp grid (rule 5.2): the board's 28 dp rows, 22 dp controls, 40 dp picture, 348 dp card
    CHECK(ssperson::kRowDp == 28.f && ssperson::kButtonDp == 22.f && ssperson::kPictureDp == 40.f && ssperson::kCardW == 348.f);
}

static void placement()
{
    const ssperson::Screen s{ 0.f, 28.f, 1280.f, 720.f }; // under the bar
    // a name near the bottom (a line, board 8): the card above it, its left at the name's
    ssperson::Rect name{ 24.f, 590.f, 80.f, 20.f };
    ssperson::Pos  p = ssperson::placeCard(name, 348.f, 120.f, s);
    CHECK(p.x == 24.f);
    CHECK(p.y == name.y - ssperson::kGapDp - 120.f);
    // a name near the top: under it
    name = { 300.f, 100.f, 80.f, 20.f };
    p    = ssperson::placeCard(name, 348.f, 120.f, s);
    CHECK(p.y == name.y + name.h + ssperson::kGapDp);
    // at the right edge: pulled in, never off screen
    name = { 1250.f, 300.f, 30.f, 20.f };
    p    = ssperson::placeCard(name, 348.f, 120.f, s);
    CHECK(p.x + 348.f <= s.right - ssperson::kMarginDp);
    // no room above or below (a tiny window): inside the screen from its top
    p = ssperson::placeCard({ 10.f, 60.f, 20.f, 20.f }, 348.f, 700.f, s);
    CHECK(p.y >= s.top);

    // beside a panel (People, board 9): 16 dp right of it, level with its top + 32, so the card never
    // moves with the row picked; left of it when there is no room on the right; kept on screen
    const ssperson::Rect people{ 16.f, 40.f, 340.f, 422.f };
    p = ssperson::placeBeside(people, 348.f, 230.f, s);
    CHECK(p.x == 16.f + 340.f + ssperson::kBesideDp && p.y == 40.f + ssperson::kBesideTopDp);
    p = ssperson::placeBeside({ 900.f, 40.f, 340.f, 422.f }, 348.f, 230.f, s);
    CHECK(p.x == 900.f - ssperson::kBesideDp - 348.f);
    // a notification card at the right edge (board 2's column): left of it, level with its top
    p = ssperson::placeBeside({ 916.f, 40.f, 340.f, 120.f }, 348.f, 126.f, s, 0.f);
    CHECK(p.x == 916.f - ssperson::kBesideDp - 348.f && p.y == 40.f);
    p = ssperson::placeBeside({ 0.f, 600.f, 1280.f, 100.f }, 348.f, 230.f, s); // no room either side
    CHECK(p.x >= s.left + ssperson::kMarginDp && p.x + 348.f <= s.right - ssperson::kMarginDp);
    CHECK(p.y + 230.f <= s.bottom - ssperson::kMarginDp);
    // garbage in: finite and on screen
    p = ssperson::placeBeside({ std::nanf(""), std::nanf(""), 10.f, 10.f }, 348.f, 230.f, s);
    CHECK(std::isfinite(p.x) && std::isfinite(p.y) && p.x >= s.left && p.y >= s.top);

    // a menu at the pointer: down and right; flipped where it would leave the screen
    p = ssperson::placeMenu(150.f, 300.f, 200.f, 240.f, s);
    CHECK(p.x == 150.f && p.y == 300.f);
    p = ssperson::placeMenu(1200.f, 600.f, 200.f, 240.f, s);
    CHECK(p.x == 1000.f && p.y == 360.f); // left of and above the pointer
    p = ssperson::placeMenu(10.f, 40.f, 200.f, 900.f, s);
    CHECK(p.y >= s.top);
    p = ssperson::placeMenu(std::nanf(""), 40.f, 200.f, 200.f, s);
    CHECK(std::isfinite(p.x));

    // the submenu beside its row: right, else left
    ssperson::Rect menu{ 150.f, 300.f, 200.f, 240.f };
    p = ssperson::placeSub(menu, 400.f, 200.f, 200.f, s);
    CHECK(p.x == menu.x + menu.w + ssperson::kSubGapDp && p.y == 400.f - ssperson::kMenuPadDp);
    menu = { 1000.f, 300.f, 200.f, 240.f };
    p    = ssperson::placeSub(menu, 400.f, 200.f, 200.f, s);
    CHECK(p.x == menu.x - ssperson::kSubGapDp - 200.f);
    p = ssperson::placeSub(menu, 650.f, 200.f, 300.f, s);
    CHECK(p.y + 300.f <= s.bottom - ssperson::kMarginDp);
}

static void initials()
{
    CHECK(ssperson::initials("Pip Larkspur") == "PL");
    CHECK(ssperson::initials("AnnPone") == "A");
    CHECK(ssperson::initials("  mira  holt  quill ") == "MH");
    CHECK(ssperson::initials("") == "");
    CHECK(ssperson::initials("\xC3\x89lise Moreau") == "\xC3\x89M"); // a UTF-8 letter kept whole
    CHECK(ssperson::initials("\xC3") == "");                         // a cut letter: nothing, never past the end
}


// ---- fix round 1 ----

static void frozenRows()
{
    // a menu open keeps its rows: only their greyed state follows (no row comes or goes at 4 Hz)
    ssperson::Facts f = stranger();
    f.canZoom         = true;
    const std::vector<Item> shownMenu = ssperson::moreMenu(f);
    f.canZoom  = false; // they walked away: Look at would vanish
    f.canPay   = false; // and @pay came on
    const std::vector<Item> now = ssperson::moreMenu(f);
    const std::vector<Item> kept = ssperson::freeze(shownMenu, now);
    CHECK(acts(kept) == acts(shownMenu));
    CHECK(!find(kept, Act::ZoomIn)->on); // gone now: greyed in place
    CHECK(!find(kept, Act::Pay)->on);
    CHECK(find(kept, Act::RequestTeleport)->on);
    // a friend made meanwhile: Add friend greyed, no Remove friend pops in
    ssperson::Facts g = stranger();
    const std::vector<Item> m0 = ssperson::menu(g);
    g.friendOf = true;
    const std::vector<Item> m1 = ssperson::freeze(m0, ssperson::menu(g));
    CHECK(acts(m1) == acts(m0));
    CHECK(!find(m1, Act::AddFriend)->on);
    CHECK(!find(m1, Act::RemoveFriend));
    // the separator and the bad colour stay as shown
    CHECK(find(m1, Act::Block)->groupStart && find(m1, Act::Block)->bad);
    // nothing shown yet: the rows as they are now
    CHECK(acts(ssperson::freeze({}, m0)) == acts(m0));
}

static void overlap()
{
    // the classic map of People's Nearby view hides only under the card or a menu
    const ssperson::Rect map{ 20.f, 100.f, 300.f, 200.f };
    CHECK(ssperson::overlaps(map, { 300.f, 250.f, 348.f, 126.f }));
    CHECK(!ssperson::overlaps(map, { 336.f, 100.f, 348.f, 126.f })); // beside the panel
    CHECK(!ssperson::overlaps(map, { 20.f, 300.f, 100.f, 10.f }));   // touching edges only
    CHECK(!ssperson::overlaps(map, { 0.f, 0.f, 0.f, 0.f }));
    CHECK(!ssperson::overlaps(map, { std::nanf(""), 120.f, 50.f, 50.f }));
}

static void allowWords()
{
    const ssperson::AllowWords w{ "see them online", "on the map", "find them on the map", "edit their objects", "and" };
    CHECK(ssperson::allowText(true, true, false, w) == "see them online and on the map"); // board 9
    CHECK(ssperson::allowText(true, false, false, w) == "see them online");
    CHECK(ssperson::allowText(false, true, false, w) == "find them on the map");
    CHECK(ssperson::allowText(false, false, true, w) == "edit their objects");
    CHECK(ssperson::allowText(true, false, true, w) == "see them online and edit their objects");
    CHECK(ssperson::allowText(false, true, true, w) == "find them on the map and edit their objects");
    CHECK(ssperson::allowText(true, true, true, w) == "see them online and on the map, and edit their objects");
    CHECK(ssperson::allowText(false, false, false, w).empty()); // the controller says "nothing" in its own words
}

static void distance()
{
    // the radar's unknown altitude (AVATAR_UNKNOWN_Z_OFFSET, z == -1): "over <draw distance> m"
    ssperson::Away a = ssperson::away(8.4, 22.0, 256.0);
    CHECK(a.metres == 8 && !a.beyond);
    a = ssperson::away(3000.0, -1.0, 256.0);
    CHECK(a.metres == 256 && a.beyond);
    a = ssperson::away(std::nan(""), 22.0, 256.0);
    CHECK(a.metres == -1);
    a = ssperson::away(10.0, -1.0, std::nan(""));
    CHECK(a.metres == -1);
}

static void presence()
{
    // a friend's dot: green online; in the world counts as online (they may not share their status);
    // the empty ring only when not online and not here; nobody else gets a dot
    CHECK(ssperson::presenceDot(true, true, false) == 1);
    CHECK(ssperson::presenceDot(true, false, true) == 1);
    CHECK(ssperson::presenceDot(true, false, false) == 2);
    CHECK(ssperson::presenceDot(false, true, true) == 0);
}

static void hiddenRuns()
{
    // under @shownames (a nearby list) only what the classic nearby menu offers there runs
    for (const char* id : { "offer_tp", "request_tp", "zoom", "block", "report", "freeze", "eject", "estate_home", "estate_kick",
                            "estate_ban" })
        CHECK(ssperson::runsHidden(id));
    for (const char* id : { "im", "profile", "pay", "friend", "unfriend", "copy_full", "copy_display", "copy_username", "map", "share",
                            "invite", "call", "history", "contact_set", "track", "face", "teleport_to", "copy_slurl", "copy_id", "" })
        CHECK(!ssperson::runsHidden(id));
}

static void permRepeat()
{
    // the second click of a double click (RmlUi's dblclick came first) is the same toggle; two deliberate
    // fast clicks are two; a switch waiting on its question (modify) toggles no more
    ssperson::PermGuard g;
    CHECK(g.allow(0, false, 10.0));
    CHECK(g.allow(0, false, 10.1));   // a deliberate second flip, no dblclick: allowed
    g.doubled(0, 10.2);
    CHECK(!g.allow(0, false, 10.25)); // the double click's own second click
    CHECK(g.allow(0, false, 10.3));   // and only that one
    g.doubled(1, 20.0);
    CHECK(g.allow(0, false, 20.1));   // another switch is its own
    CHECK(g.allow(1, false, 22.0));   // a dblclick whose click never came does not eat a later click
    CHECK(!g.allow(2, true, 25.0));   // its question still open
    CHECK(g.allow(2, false, 25.0));   // answered
    CHECK(!g.allow(3, false, 30.0) && !g.allow(-1, false, 30.0));
    g.doubled(0, std::nan(""));
    CHECK(g.allow(0, false, std::nan(""))); // a broken clock never locks a switch
}

// ---- fix round 2 ----

static void allowedPerList()
{
    using ssperson::List;
    // a friends / recent list (classic PeopleContextMenu without the name check): everything, but
    // friendship needs the name (llpanelpeoplemenus.cpp can_add / can_delete)
    for (const char* id : { "im", "profile", "pay", "map", "offer_tp", "zoom", "block", "report", "copy_full" })
        CHECK(ssperson::allowed(List::Contacts, id, false) && ssperson::allowed(List::Contacts, id, true));
    CHECK(!ssperson::allowed(List::Contacts, "friend", false) && !ssperson::allowed(List::Contacts, "unfriend", false));
    CHECK(ssperson::allowed(List::Contacts, "friend", true) && ssperson::allowed(List::Contacts, "unfriend", true));
    // a chat line's name (NearbyPeopleContextMenu): its hidden subset
    CHECK(ssperson::allowed(List::Chat, "offer_tp", false) && ssperson::allowed(List::Chat, "unblock", false));
    CHECK(!ssperson::allowed(List::Chat, "im", false) && !ssperson::allowed(List::Chat, "friend", false));
    CHECK(ssperson::allowed(List::Chat, "im", true));
    // People's Nearby (the radar, fsradarlistctrl.cpp / fspanelradar.cpp): under @shownames no menu, no
    // gear, no double-click action: nothing for a hidden name
    for (const char* id : { "im", "profile", "offer_tp", "request_tp", "zoom", "block", "report", "track", "render_never", "freeze" })
    {
        CHECK(!ssperson::allowed(List::Radar, id, false));
        CHECK(ssperson::allowed(List::Radar, id, true));
    }
    CHECK(!ssperson::allowed(List::Radar, "friend", false));

    // the card and menus offer exactly what runs (never a row that does nothing)
    ssperson::Facts f = stranger();
    f.hidden          = true;
    f.list            = List::Radar;
    const ssperson::Card c = ssperson::card(f);
    CHECK(c.face.empty() && c.more.empty() && !c.addFriend && !c.perms);
    CHECK(ssperson::menu(f).empty() && ssperson::moreMenu(f).empty());
    // a friends list under @shownames: the name shows, friendship greyed (both ways)
    ssperson::Facts k = stranger();
    k.list            = List::Contacts;
    k.canFriend       = false;
    const ssperson::Card kc = ssperson::card(k);
    CHECK(kc.addFriend && !kc.addFriendOn);
    CHECK(!find(ssperson::menu(k), Act::AddFriend)->on);
    k.friendOf = true;
    CHECK(!find(ssperson::card(k).more, Act::RemoveFriend)->on);
    CHECK(!find(ssperson::menu(k), Act::RemoveFriend)->on);
    CHECK(ssperson::card(stranger()).addFriendOn);
    // every row the card or a menu offers enabled is one run() lets through
    for (List l : { List::Contacts, List::Chat, List::Radar })
        for (int bits = 0; bits < 8; ++bits)
        {
            ssperson::Facts g = stranger();
            g.list      = l;
            g.canFriend = !(bits & 1);
            g.hidden    = l != List::Contacts && (bits & 1);
            g.friendOf  = bits & 2;
            g.blocked   = bits & 4;
            const ssperson::Card gc = ssperson::card(g);
            for (const std::vector<Item>* list : { &gc.face, &gc.more })
                for (const Item& i : *list)
                    if (i.on)
                        CHECK(ssperson::allowed(l, ssperson::actionId(i.act), g.canFriend && !g.hidden));
            for (const Item& i : ssperson::menu(g))
                if (i.on && i.act != Act::More && i.act != Act::CopyLine)
                    CHECK(ssperson::allowed(l, ssperson::actionId(i.act), g.canFriend && !g.hidden));
            if (gc.addFriend && gc.addFriendOn)
                CHECK(ssperson::allowed(l, "friend", g.canFriend && !g.hidden));
        }
    CHECK(ssperson::runsHidden("unblock"));
}

static void mapUnderWindow()
{
    // a classic map counts only where its window draws it: not minimised, not folded to its edge tab
    CHECK(ssperson::mapDrawn(false, false, false, false));
    CHECK(!ssperson::mapDrawn(true, false, false, false));
    CHECK(!ssperson::mapDrawn(false, true, true, false)); // docked and collapsed: a tab
    CHECK(ssperson::mapDrawn(false, true, true, true));   // out beside its pin for a while
    CHECK(ssperson::mapDrawn(false, false, true, false)); // floating: collapse means nothing
}

// A friend's three permissions from the right-click menu too (owner, 2026-11-29): Permissions › where a
// stranger has Add friend; the card's three switches as check rows (ticked: granted), then what they allow
// you as a muted line that runs nothing. Not for a stranger, yourself, or a name RLVa hides.
static void permissionsSubmenu()
{
    ssperson::Facts f = stranger();
    f.friendOf        = true;
    f.grantOnline     = true;
    f.grantEdit       = true;
    const std::vector<Item> m = ssperson::menu(f);
    const Item* perms = find(m, Act::Permissions);
    CHECK(perms && perms->on && !perms->bad && !perms->groupStart);
    CHECK(m.size() > 2 && m[2].act == Act::Permissions); // (Add friend's place)
    const std::vector<Item> sub = ssperson::permsMenu(f);
    CHECK((acts(sub) == std::vector<Act>{ Act::PermOnline, Act::PermMap, Act::PermEdit, Act::PermNote }));
    if (sub.size() == 4)
    {
        CHECK(sub[0].check && sub[0].checked && sub[0].on);
        CHECK(sub[1].check && !sub[1].checked && sub[1].on);
        CHECK(sub[2].check && sub[2].checked && sub[2].on);
        CHECK(sub[3].note && !sub[3].on && !sub[3].check && sub[3].groupStart);
        for (const Item& i : sub)
            CHECK(!i.bad && !ssperson::harmful(i.act));
    }
    CHECK(std::string(ssperson::actionId(Act::PermOnline)) == "perm_online");
    CHECK(std::string(ssperson::actionId(Act::PermMap)) == "perm_map");
    CHECK(std::string(ssperson::actionId(Act::PermEdit)) == "perm_edit");
    CHECK(std::string(ssperson::actionId(Act::PermNote)).empty() && std::string(ssperson::actionId(Act::Permissions)).empty());
    // the note's two lines in the menu's height
    CHECK(ssperson::menuHeight(sub) == 2.f + 2.f * ssperson::kMenuPadDp + 3.f * ssperson::kRowDp + ssperson::kSepDp + ssperson::kNoteDp);
    // a stranger, yourself, a name RLVa hides (in any list), a friend whose name RLVa hides in Contacts
    CHECK(!find(ssperson::menu(stranger()), Act::Permissions) && ssperson::permsMenu(stranger()).empty());
    ssperson::Facts self;
    self.self = self.friendOf = true;
    CHECK(!find(ssperson::menu(self), Act::Permissions) && ssperson::permsMenu(self).empty());
    ssperson::Facts hidden = f;
    hidden.hidden          = true;
    CHECK(!find(ssperson::menu(hidden), Act::Permissions) && ssperson::permsMenu(hidden).empty());
    ssperson::Facts unnamed = f;
    unnamed.list            = ssperson::List::Contacts;
    unnamed.canFriend       = false;
    CHECK(!find(ssperson::menu(unnamed), Act::Permissions) && ssperson::permsMenu(unnamed).empty());
    // run() refuses them where the name is hidden, as friendship
    for (const char* id : { "perm_online", "perm_map", "perm_edit" })
    {
        CHECK(ssperson::allowed(ssperson::List::Contacts, id, true));
        CHECK(!ssperson::allowed(ssperson::List::Contacts, id, false));
        CHECK(!ssperson::allowed(ssperson::List::Chat, id, false));
    }
}

int main()
{
    cardFace();
    destroysIsBad();
    nothingHarmfulOnTheFace();
    cardMoreOrder();
    blockedShowsUnblock();
    absentOrGreyed();
    rightClickMenu();
    moreSubmenu();
    namesHidden();
    presentation();
    yourself();
    sizes();
    placement();
    initials();
    frozenRows();
    overlap();
    allowWords();
    distance();
    presence();
    hiddenRuns();
    permRepeat();
    allowedPerList();
    mapUnderWindow();
    permissionsSubmenu();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("person card tests pass\n");
    return 0;
}
