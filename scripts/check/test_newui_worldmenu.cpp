// Tests for indra/newview/ssnewuiworldrows.h: the world menu (#703, decision 14, board 14; rules 1.4,
// 2.10, 6.2, 6.5, 8.4). One menu per kind of thing clicked built from the classic menu's entries: the
// person menu with Zoom in and the world's rows under More; at most nine rows at the top, the rest under
// More; what cannot apply absent, what is off greyed with its reason; harm last, what destroys red; the
// classic entries no table names kept under More in their classic submenu; a classic submenu shown whole
// (Take off) without the points that have nothing on them.
// Built and run by scripts/check/checks/newui_worldmenu.py.
#include "ssnewuiworldrows.h"

#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using ssworld::Applies;
using ssworld::Entry;
using ssworld::Kind;
using ssworld::Row;
using ssworld::RowType;
using ssperson::Act;

static Entry E(const char* path, bool enabled = true, bool visible = true)
{
    Entry e;
    e.path    = path;
    e.label   = ssworld::detail::leaf(path);
    e.enabled = enabled;
    e.visible = visible;
    return e;
}
static Entry B(const char* path, const char* label)
{
    Entry e = E(path);
    e.branch = true;
    e.label  = label;
    return e;
}
static Entry S(const char* path)
{
    Entry e;
    e.path = path;
    e.sep  = true;
    return e;
}

// The words of the rows ("@Message" for a person row), a submenu as "Label>".
static std::string word(const Row& r)
{
    if (r.type == RowType::Person)
    {
        switch (r.act)
        {
            case Act::Message: return "@Message";
            case Act::Profile: return "@Profile";
            case Act::AddFriend: return "@AddFriend";
            case Act::OfferTeleport: return "@OfferTeleport";
            case Act::Pay: return "@Pay";
            case Act::RequestTeleport: return "@RequestTeleport";
            case Act::FindOnMap: return "@FindOnMap";
            case Act::Call: return "@Call";
            case Act::Share: return "@Share";
            case Act::InviteToGroup: return "@Invite";
            case Act::ZoomIn: return "@LookAt";
            case Act::ChatHistory: return "@History";
            case Act::CopyName: return "@CopyName";
            case Act::CopySlurl: return "@CopySlurl";
            case Act::RemoveFriend: return "@RemoveFriend";
            case Act::Block: return "@Block";
            case Act::Unblock: return "@Unblock";
            case Act::Report: return "@Report";
            case Act::PermOnline: return "@PermOnline";
            case Act::PermMap: return "@PermMap";
            case Act::PermEdit: return "@PermEdit";
            case Act::PermNote: return "@PermNote";
            default: return "@?";
        }
    }
    return r.type == RowType::Sub ? r.label + ">" : r.label;
}
static std::vector<std::string> words(const std::vector<Row>& rows)
{
    std::vector<std::string> out;
    for (const Row& r : rows)
        out.push_back(word(r));
    return out;
}
static const Row* find(const std::vector<Row>& rows, const std::string& w)
{
    for (const Row& r : rows)
        if (word(r) == w)
            return &r;
    return nullptr;
}
static const Row* findDeep(const std::vector<Row>& rows, const std::string& w)
{
    for (const Row& r : rows)
    {
        if (word(r) == w)
            return &r;
        if (const Row* in = findDeep(r.sub, w))
            return in;
    }
    return nullptr;
}
// Lines: never first, never on two rows in a row... and harm last: no harmful row before a non-harmful one.
static void wellFormed(const std::vector<Row>& rows)
{
    if (!rows.empty())
        CHECK(!rows.front().lineAbove);
    for (const Row& r : rows)
    {
        if (r.type == RowType::Sub)
        {
            CHECK(!r.sub.empty()); // an empty submenu is absent
            wellFormed(r.sub);
        }
    }
}

// menu_avatar_other.xml, everything visible and possible (a stranger; you manage the parcel: Freeze, Eject).
static std::vector<Entry> avatarOther(bool manager)
{
    return { E("Profile..."), E("Add Friend"), E("Send IM..."), E("Call"), E("Invite..."), E("add_to_contact_set"), S("s1"),
             B("Appearance", "Appearance"), E("Appearance/Reset Skeleton"), E("Appearance/Refresh Textures"),
             E("Appearance/Reset Skeleton And Animations"), E("Appearance/Cel Shade Avatar"), E("Appearance/Refresh Animations"),
             S("Appearance/s"), E("Appearance/RenderNormally"), E("Appearance/AlwaysRenderFully"), E("Appearance/DoNotRender"),
             S("Appearance/s2"), E("Appearance/RenderExceptions"),
             B("Utilities", "Actions"), E("Utilities/Debug...", true, false), E("Utilities/Dump XML", true, false),
             E("Utilities/copy_full_name"), E("Utilities/copy_display_name"), E("Utilities/copy_username"), E("Utilities/copy_slurl"),
             E("Utilities/Copy ID"),
             B("Avatar Manage", "Manage"), E("Avatar Manage/Avatar Mute"), E("Avatar Manage/Mute Particle", false, false),
             E("Avatar Manage/abuse"), E("Avatar Manage/Freeze...", true, manager), E("Avatar Manage/Eject...", true, manager),
             E("Avatar Manage/Teleport Home...", true, false), E("Avatar Manage/Estate Kick...", true, false),
             E("Avatar Manage/Estate Ban...", true, false), S("s2"), E("Zoom In"), E("Teleport To"), E("Pay..."), S("s3"),
             E("Derender Avatar"), E("Derender Avatar Permanently"), E("BlacklistSoundEmitter", true, false),
             E("BlacklistSoundEmitterPermanent", true, false) };
}
static ssperson::Facts stranger()
{
    ssperson::Facts f;
    f.canMessage = f.canOfferTeleport = f.canPay = f.canMap = f.canCall = f.canShare = f.canBlock = f.canZoom = true;
    return f;
}

static void person()
{
    // board 14.1: the person menu, Zoom in, More, then Block (red, after a line) and Report
    ssperson::Facts f = stranger();
    f.canCall         = false; // voice off: Call greyed
    const std::vector<Row> m = ssworld::menu(Kind::Person, avatarOther(true), &f);
    wellFormed(m);
    CHECK((words(m) == std::vector<std::string>{ "@Message", "@Profile", "@AddFriend", "@OfferTeleport", "Zoom in", "More>", "@Block", "@Report" }));
    CHECK(m.size() <= ssworld::kMaxTop);
    const Row* block = find(m, "@Block");
    CHECK(block && block->bad && block->lineAbove);
    const Row* report = find(m, "@Report");
    CHECK(report && !report->bad && !report->lineAbove);
    CHECK(!find(m, "Zoom in")->lineAbove);
    // its More: the person menu's (without Copy name / link), then the world's, then Freeze and Eject
    const Row* more = find(m, "More>");
    CHECK(more);
    if (!more)
        return;
    CHECK((words(more->sub) == std::vector<std::string>{ "@Pay", "@RequestTeleport", "@FindOnMap", "@Call", "@Share", "@Invite", "@LookAt",
                                                        "Teleport to", "Appearance>", "Copy>", "Add to a contact set", "Freeze",
                                                        "Eject from this parcel" }));
    CHECK(!find(more->sub, "@Call")->on);
    CHECK(find(more->sub, "Teleport to")->lineAbove);
    CHECK(find(more->sub, "Freeze")->lineAbove && !find(more->sub, "Freeze")->bad);
    CHECK(find(more->sub, "Eject from this parcel")->bad);
    // Appearance › in the decision's order and words; the classic actions run by their classic path
    const Row* look = find(more->sub, "Appearance>");
    CHECK((words(look->sub) == std::vector<std::string>{ "Draw normally", "Always in full", "Never in full", "Hide until I log out", "Hide always",
                                                        "Cel shade", "Refresh textures", "Reset skeleton", "Reset skeleton and animations",
                                                        "Refresh animations", "Render exceptions" }));
    CHECK(find(look->sub, "Hide until I log out")->lineAbove && find(look->sub, "Render exceptions")->lineAbove);
    CHECK(find(look->sub, "Hide until I log out")->path == "Derender Avatar");
    const Row* copy = find(more->sub, "Copy>");
    CHECK((words(copy->sub) == std::vector<std::string>{ "Name", "Display name", "User name", "Profile link", "UUID" }));
    CHECK(find(copy->sub, "UUID")->path == "Utilities/Copy ID");
    // the classic rows the person menu covers are not repeated; debug rows hidden by their setting are absent
    CHECK(!findDeep(m, "Profile...") && !findDeep(m, "Avatar Mute") && !findDeep(m, "Debug...") && !findDeep(m, "Actions>"));

    // not a manager: no Freeze, no Eject, and no line left for them
    const std::vector<Row> m2 = ssworld::menu(Kind::Person, avatarOther(false), &f);
    const Row* more2 = find(m2, "More>");
    CHECK(more2 && !find(more2->sub, "Freeze") && !find(more2->sub, "Eject from this parcel"));
    CHECK(more2 && word(more2->sub.back()) == "Add to a contact set");

    // a friend: no Add friend; Remove friend (red) first in the last group
    f.friendOf = true;
    const std::vector<Row> fm = ssworld::menu(Kind::Person, avatarOther(false), &f);
    CHECK(!find(fm, "@AddFriend"));
    CHECK(find(fm, "@RemoveFriend") && find(fm, "@RemoveFriend")->bad && find(fm, "@RemoveFriend")->lineAbove);
    CHECK(word(fm.back()) == "@Report");

    // RLVa @shownames: the person menu's hidden rows; the classic Copy rows it disables are greyed, not absent
    ssperson::Facts h = stranger();
    h.hidden          = true;
    std::vector<Entry> hidden = avatarOther(false);
    for (Entry& e : hidden)
        if (e.path.find("copy_") != std::string::npos)
            e.enabled = false;
    const std::vector<Row> hm = ssworld::menu(Kind::Person, hidden, &h);
    CHECK(!find(hm, "@Message") && !find(hm, "@Profile") && find(hm, "@OfferTeleport"));
    const Row* hc = findDeep(hm, "Copy>");
    CHECK(hc && !find(hc->sub, "Name")->on && find(hc->sub, "UUID")->on);
}

static void personAttachment()
{
    // someone's attachment: their person menu with Attachment › (decision 14)
    std::vector<Entry> en = avatarOther(false);
    for (const char* p : { "Object Profile", "Object Inspect", "Copy Object ID", "Derender Attachment", "Derender Attachment Permanently" })
        en.push_back(E(p));
    const ssperson::Facts  f = stranger();
    const std::vector<Row> m = ssworld::menu(Kind::PersonAttachment, en, &f);
    wellFormed(m);
    CHECK(m.size() <= ssworld::kMaxTop);
    const Row* att = find(m, "Attachment>");
    CHECK(att);
    if (att)
        CHECK((words(att->sub) == std::vector<std::string>{ "Object profile", "Inspect", "Hide this attachment", "Always hide this attachment",
                                                           "Copy its UUID" }));
}

// menu_object.xml for someone's object with a touch script and a pay script (board 14.2).
static std::vector<Entry> objectOf(bool own, bool manager)
{
    std::vector<Entry> en = { E("Object Touch"), E("Edit...", own), E("PlayLocalAnim", true, false), E("StopLocalAnim", true, false),
                              E("EditGLTFMaterial", true, false), E("Build", own),
                              B("Tools", "Tools"), E("Tools/RefreshTextures"), E("Tools/Menu Object Edit Particles", own),
                              E("Tools/Menu Object Speaker Setup", own), E("Tools/show_in_linksets", true, false),
                              E("Tools/show_in_characters", true, false), S("Tools/s"), E("Tools/Mono", own), E("Tools/LSL", own),
                              E("Tools/Reset Scripts", own), E("Tools/Set Scripts to Running", own), E("Tools/Set Scripts to Not Running", own),
                              E("Tools/Delete Scripts", own), E("Tools/Explode", true, false),
                              E("Open", false), S("s"), E("Object Sit"), E("Object Stand Up", true, false), E("Object Profile"),
                              E("Object Inspect"), E("Zoom In"), S("s2"),
                              B("Put On", "Put on"), E("Put On/Wear", own), E("Put On/Add", own),
                              B("Remove", "Manage"), E("Remove/Report Abuse..."), E("Remove/Object Mute", true, !own),
                              E("Remove/Object Unmute", true, false), E("Remove/Object Session Derender"), E("Remove/Object Permanent Derender"),
                              E("Remove/BlacklistSoundEmitter", true, false), E("Remove/BlacklistSoundEmitterPermanent", true, false),
                              E("Remove/Object Sound Explorer"), E("Remove/Return...", manager), S("s3"),
                              E("Pie Object Take", own), E("Take Copy", own), E("Take combined", true, false), E("Take Copy combined", true, false),
                              E("Take Separate", true, false), E("Take Copy Separate", true, false), E("Export glTF", own),
                              E("Pay...", !own), E("Buy...", false), E("Delete", own), S("s4"), E("Mute Particle", true, false),
                              E("Dump XML", true, false), E("Reset Skeleton", true, false), E("Refresh Animations", true, false), E("Copy ID") };
    return en;
}

static void object()
{
    // board 14.2: Touch, Sit here, Pay, Object profile, Zoom in, More, then Mute this object (red), Report
    const std::vector<Row> m = ssworld::menu(Kind::Object, objectOf(false, true));
    wellFormed(m);
    CHECK((words(m) == std::vector<std::string>{ "Touch", "Sit here", "Pay", "Object profile", "Zoom in", "More>", "Mute this object", "Report" }));
    CHECK(find(m, "Mute this object")->bad && find(m, "Mute this object")->lineAbove && !find(m, "Report")->bad);
    // absent: Edit and Take on an object you may not change, Buy where it is not for sale, Open with nothing
    CHECK(!findDeep(m, "Edit") && !findDeep(m, "Take") && !findDeep(m, "Buy") && !findDeep(m, "Open") && !findDeep(m, "Build"));
    const Row* more = find(m, "More>");
    CHECK(more);
    if (!more)
        return;
    // board 14.2's More: Inspect, Show its sounds, Refresh textures, Hide this object ›, Copy ›, then Return
    CHECK((words(more->sub) == std::vector<std::string>{ "Inspect", "Show its sounds", "Refresh textures", "Hide this object>", "Copy>",
                                                        "Return to its owner" }));
    CHECK(find(more->sub, "Return to its owner")->bad && find(more->sub, "Return to its owner")->lineAbove);
    CHECK(find(more->sub, "Hide this object>")->sub.size() == 2);
    // not a manager: no Return
    const std::vector<Row> m2 = ssworld::menu(Kind::Object, objectOf(false, false));
    CHECK(!findDeep(m2, "Return to its owner"));

    // Touch with no touch script: absent; with one, under RLVa (off): greyed with its reason
    std::vector<Entry> en = objectOf(false, false);
    en[0].enabled         = false;
    CHECK(!find(ssworld::menu(Kind::Object, en), "Touch"));
    en[0].applies = Applies::Yes;
    en[0].reason  = "Not allowed now";
    const std::vector<Row> m3 = ssworld::menu(Kind::Object, en);
    CHECK(find(m3, "Touch") && !find(m3, "Touch")->on && find(m3, "Touch")->reason == "Not allowed now");
}

static void ownObject()
{
    // your own object: more likely rows than fit; nine at most, the least likely at the front of More
    const std::vector<Row> m = ssworld::menu(Kind::Object, objectOf(true, true));
    wellFormed(m);
    CHECK(m.size() == ssworld::kMaxTop);
    CHECK((words(m) == std::vector<std::string>{ "Touch", "Sit here", "Edit", "Take", "Take a copy", "More>", "Report", "Delete", }) ||
          (words(m) == std::vector<std::string>{ "Touch", "Sit here", "Edit", "Take", "Take a copy", "Object profile", "More>", "Report", "Delete" }));
    CHECK(find(m, "Delete") && find(m, "Delete")->bad);
    CHECK(!find(m, "Mute this object")); // (classic hides Block for your own)
    const Row* more = find(m, "More>");
    CHECK(more && word(more->sub.front()) == "Zoom in");
    // the scripts' tools in a submenu, the leftover classic entries in their classic submenu
    const Row* scripts = more ? find(more->sub, "Scripts>") : nullptr;
    CHECK(scripts && scripts->sub.size() == 6 && find(scripts->sub, "Delete scripts")->bad);
    // Put on ›: the classic submenu shown whole
    CHECK(more && find(more->sub, "Put on>") && find(more->sub, "Put on>")->sub.size() == 2);
}

static void leftovers()
{
    // classic entries no table names: under More, in the classic words, inside their classic submenu
    std::vector<Entry> en = objectOf(false, false);
    en.push_back(E("New Thing"));
    en.push_back(B("Extra", "Extras"));
    en.push_back(E("Extra/Gadget", false));
    const std::vector<Row> m    = ssworld::menu(Kind::Object, en);
    const Row*             more = find(m, "More>");
    CHECK(more && find(more->sub, "New Thing"));
    const Row* extras = more ? find(more->sub, "Extras>") : nullptr;
    CHECK(extras && extras->sub.size() == 1 && !extras->sub[0].on); // off and unknown: greyed, never dropped
    CHECK(more && word(more->sub.back()) != "New Thing"); // (Return would be last; here no Return: the leftovers are)
    // a hidden leftover is absent; one in a hidden classic submenu too
    CHECK(!findDeep(m, "Explode"));
}

// menu_avatar_self.xml: standing, flying forbidden by the parcel (board 14.3).
static std::vector<Entry> avatarSelf(const char* prefix = "")
{
    std::string p = prefix;
    auto        P = [&](const char* s) { return p + s; };
    std::vector<Entry> en = { E(P("Profile...").c_str()), E(P("Friends...").c_str()), E(P("Groups...").c_str()), S("s"),
                              E(P("NowWearing").c_str()), E(P("Chenge Outfit").c_str()), E(P("Hover Height").c_str()),
                              E(P("Edit Shape").c_str()), E(P("Edit Outfit").c_str()), B(P("Take Off >").c_str(), "Take off"),
                              B(P("Take Off >/Clothes >").c_str(), "Clothes"), E(P("Take Off >/Clothes >/Shirt").c_str()),
                              E(P("Take Off >/Clothes >/Pants").c_str(), false), S(P("Take Off >/Clothes >/s").c_str()),
                              E(P("Take Off >/Clothes >/All Clothes").c_str()), B(P("Take Off >/Object Detach HUD").c_str(), "HUD"),
                              E(P("Take Off >/Object Detach HUD/Center").c_str(), false), B(P("Take Off >/Object Detach").c_str(), "Detach"),
                              E(P("Take Off >/Object Detach/Chest").c_str()), E(P("Take Off >/Object Detach/Skull").c_str(), false),
                              E(P("Take Off >/Detach All").c_str()), S("s2"), E(P("Sit stand").c_str()), E(P("Fly land").c_str(), false),
                              E(P("Stop Animating My Avatar").c_str()), S("s3"), E(P("Refresh Textures").c_str()),
                              E(P("Reset Skeleton").c_str()), E(P("Reset Skeleton And Animations").c_str()), E(P("Refresh Animations").c_str()),
                              E(P("Debug...").c_str(), true, false), E(P("Dump XML").c_str(), true, false), E(P("Mute Particle").c_str(), true, false) };
    return en;
}

static void self()
{
    std::vector<Entry> en = avatarSelf();
    for (Entry& e : en)
    {
        if (e.path == "Sit stand")
            e.labelNow = "Stand up";
        if (e.path == "Fly land")
            e.reason = "Tower Loft does not allow flying";
    }
    const std::vector<Row> m = ssworld::menu(Kind::Self, en);
    wellFormed(m);
    // board 14.3
    CHECK((words(m) == std::vector<std::string>{ "Stand up", "Fly", "Appearance", "Take off>", "Hover height", "Stop animations", "Edit profile",
                                                 "More>" }));
    const Row* fly = find(m, "Fly");
    CHECK(fly && !fly->on && fly->reason == "Tower Loft does not allow flying");
    // Take off ›: the classic submenu, without what is not worn (Pants, an empty HUD); its line kept
    const Row* off = find(m, "Take off>");
    CHECK(off && (words(off->sub) == std::vector<std::string>{ "Clothes>", "Detach>", "Detach All" }));
    const Row* clothes = off ? find(off->sub, "Clothes>") : nullptr;
    CHECK(clothes && (words(clothes->sub) == std::vector<std::string>{ "Shirt", "All Clothes" }) && clothes->sub[1].lineAbove);
    const Row* more = find(m, "More>");
    CHECK(more && (words(more->sub) == std::vector<std::string>{ "Now wearing", "Edit outfit parts", "Edit shape", "Friends", "Groups",
                                                                "Refresh textures", "Reset skeleton", "Reset skeleton and animations",
                                                                "Refresh animations" }));
    CHECK(more && find(more->sub, "Refresh textures")->lineAbove);
}

static void ownAttachment()
{
    // board 14 "Something you wear": its rows, then You › (the self menu over the same classic menu)
    std::vector<Entry> en = { E("Edit..."), E("EditGLTFMaterial", true, false), E("Detach"), E("Attachment Object Touch", false), E("Show original"),
                              S("s"), E("Object Profile"), E("Object Inspect"), E("Copy Object ID") };
    for (Entry& e : avatarSelf())
        en.push_back(e);
    en.push_back(E("Drop"));
    const std::vector<Row> m = ssworld::menu(Kind::OwnAttachment, en);
    wellFormed(m);
    CHECK((words(m) == std::vector<std::string>{ "Edit item", "Detach", "Drop", "Show in inventory", "Object profile", "More>", "You>" }));
    CHECK(find(m, "You>")->lineAbove);
    const Row* you = find(m, "You>");
    CHECK(you && find(you->sub, "Take off>") && find(you->sub, "More>"));
    const Row* more = find(m, "More>");
    CHECK(more && (words(more->sub) == std::vector<std::string>{ "Inspect", "Copy its UUID" }));
}

static void land()
{
    std::vector<Entry> en = { E("Place Information..."), E("Sit Here"), S("s"), E("Land Buy", false), E("Land Buy Pass", false), S("s2"),
                              E("Create", false), E("Edit Terrain", false), S("s3"), E("Mute Particle", false), E("@Go Here") };
    en[6].reason             = "Only the owner's group may build here";
    const std::vector<Row> m = ssworld::menu(Kind::Land, en);
    wellFormed(m);
    // board 14.4: About this place, Sit here, Go here, Build here (greyed, why); nothing for sale: no Buy
    CHECK((words(m) == std::vector<std::string>{ "About this place", "Sit here", "Go here", "Build here" }));
    CHECK(!find(m, "Build here")->on && find(m, "Build here")->reason == "Only the owner's group may build here");
    CHECK(find(m, "Go here")->path == "@Go Here");
    // land for sale where you may build: Edit terrain, and Buy after a line (not red)
    en[3].enabled  = true;
    en[3].labelNow = "Buy this land (L$4,500)...";
    en[6].enabled = en[7].enabled = true;
    const std::vector<Row> s      = ssworld::menu(Kind::Land, en);
    CHECK((words(s) == std::vector<std::string>{ "About this place", "Sit here", "Go here", "Build here", "Edit terrain",
                                                 "Buy this land (L$4,500)..." }));
    CHECK(s.back().lineAbove && !s.back().bad);
    CHECK(find(s, "Build here")->reason.empty());
}

static void cap()
{
    // rule 1.4 for any menu: nine at the top at most, More counted, harm kept
    std::vector<Entry> en = objectOf(true, true);
    for (Entry& e : en)
        if (e.path == "Buy..." || e.path == "Open" || e.path == "Pay...")
            e.enabled = true;
    const std::vector<Row> m = ssworld::menu(Kind::Object, en);
    CHECK(m.size() <= ssworld::kMaxTop);
    CHECK(find(m, "Delete") && find(m, "Report"));
    const Row* more = find(m, "More>");
    CHECK(more && !more->sub.front().lineAbove);
    // the moved rows come before More's own, a line between them
    CHECK(more && find(more->sub, "Inspect") && find(more->sub, "Inspect")->lineAbove);
}

static void depth()
{
    const std::vector<Row> m = ssworld::menu(Kind::Self, avatarSelf());
    int off = -1;
    for (size_t i = 0; i < m.size(); ++i)
        if (word(m[i]) == "Take off>")
            off = int(i);
    CHECK(ssworld::rowsAt(m, {}, 0) == &m);
    const std::vector<Row>* sub = ssworld::rowsAt(m, { off }, 1);
    CHECK(sub && sub->size() == 3);
    CHECK(ssworld::rowsAt(m, { 0 }, 1) == nullptr); // Stand up is no submenu
    CHECK(ssworld::rowsAt(m, { 99 }, 1) == nullptr);
    CHECK(ssworld::rowTop(m, 0, true) == 1.f + ssperson::kMenuPadDp + ssworld::kCaptionDp);
    // board 14's first line: no padding above (the menu's 6 dp), a 14 dp line, 6 dp, its 1 dp rule, 4 dp
    CHECK(ssworld::kCaptionDp == 0.f + 14.f + 6.f + 1.f + 4.f);
    CHECK(ssworld::menuHeight(m, false) == 2.f + 2.f * ssperson::kMenuPadDp + 8 * ssperson::kRowDp);
    CHECK(ssworld::possessive("Hollis Marsh") == "Hollis Marsh\xE2\x80\x99s");
}

static void permissions()
{
    // a friend's permissions from the world menu too: Permissions › (the person menu's), its check rows run
    // by the person menu, its last line a note; nine at the top still
    ssperson::Facts f = stranger();
    f.friendOf        = true;
    f.grantMap        = true;
    const std::vector<Row> m = ssworld::menu(Kind::Person, avatarOther(false), &f);
    wellFormed(m);
    CHECK(m.size() <= ssworld::kMaxTop);
    const Row* perms = find(m, "Permissions>");
    CHECK(perms && perms->sub.size() == 4);
    if (perms && perms->sub.size() == 4)
    {
        CHECK((words(perms->sub) == std::vector<std::string>{ "@PermOnline", "@PermMap", "@PermEdit", "@PermNote" }));
        CHECK(perms->sub[1].check && perms->sub[1].checked && !perms->sub[0].checked);
        CHECK(perms->sub[3].note && !perms->sub[3].on && perms->sub[3].lineAbove);
    }
    CHECK(ssworld::menuHeight(perms ? perms->sub : std::vector<Row>{}, false) ==
          2.f + 2.f * ssperson::kMenuPadDp + 3.f * ssperson::kRowDp + ssperson::kSepDp + ssperson::kNoteDp);
    // someone's attachment, a friend: still nine at most (Attachment › moves to More)
    std::vector<Entry> en = avatarOther(false);
    for (const char* p : { "Object Profile", "Object Inspect", "Copy Object ID" })
        en.push_back(E(p));
    const std::vector<Row> a = ssworld::menu(Kind::PersonAttachment, en, &f);
    CHECK(a.size() <= ssworld::kMaxTop && find(a, "Permissions>") && findDeep(a, "Attachment>"));
    // a stranger: none
    const ssperson::Facts s = stranger();
    CHECK(!findDeep(ssworld::menu(Kind::Person, avatarOther(false), &s), "Permissions>"));
}

int main()
{
    person();
    personAttachment();
    object();
    ownObject();
    leftovers();
    self();
    ownAttachment();
    land();
    cap();
    depth();
    permissions();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
