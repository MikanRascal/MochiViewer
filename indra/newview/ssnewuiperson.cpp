// #703 The person card and the person menu behind a name (task 20; see ssnewuiperson.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuiperson.h"

#include "fsfloateravataralign.h"
#include "fsradar.h"
#include "fsradarmenu.h"
#include "llagent.h"
#include "llavataractions.h"
#include "llavatarnamecache.h"
#include "llcallingcard.h"
#include "llclipboard.h"
#include "lllogchat.h"
#include "ssnewui.h"
#include "ssnewuiavatar.h"
#include "ssnewuiavatarnames.h"
#include "ssnewuinotices.h"
#include "llnotifications.h"
#include "ssnewuiimagegeometry.h"
#include "ssnewuipersoncard.h"
#include "ssnewuipersondocs.h"
#include "ssnewuitools.h"
#include "ssrmluiatlas.h"
#include "llstartup.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llworld.h"
#include "rlvactions.h"
#include "rlvcommon.h"
#include "rlvhandler.h"
#include "slavataractions.h"
#include "sscameramode.h"
#include "slvideostudio.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <algorithm>
#include <cmath>
#include <new>
#include <string>
#include <vector>

namespace
{
constexpr F64   kRefreshPeriod = 0.25; // name, picture, presence, permissions: 4x a second while open
constexpr float kTopBarDp      = 36.f; // the top bar (28 dp) and its 8 dp: the card keeps clear of it

using ssperson::Act;

// The document's rows.
struct ActRow
{
    std::string label;
    bool        on = true, accent = false;
    bool operator==(const ActRow& o) const { return label == o.label && on == o.on && accent == o.accent; }
};
struct MenuRow
{
    std::string label;
    bool        on = true, sep = false, sub = false, bad = false;
    bool        check = false, checked = false, note = false, open = false; // a permission's tick; the note; the open submenu's row
    bool operator==(const MenuRow& o) const
    {
        return label == o.label && on == o.on && sep == o.sep && sub == o.sub && bad == o.bad && check == o.check && checked == o.checked &&
               note == o.note && open == o.open;
    }
};
struct PermRow
{
    std::string label;
    bool        on = false;
    bool operator==(const PermRow& o) const { return label == o.label && on == o.on; }
};

enum class Open
{
    None,
    Card, // the card (its more menu may be open under its more button)
    Menu  // the right-click menu (its More may be open beside it)
};
enum class Where
{
    Beside,  // beside a panel or a card (People, a notification card)
    Under,   // under (or above) a name
    Pointer  // at the pointer (a menu)
};

const S32 kRights[3] = { LLRelationship::GRANT_ONLINE_STATUS, LLRelationship::GRANT_MAP_LOCATION, LLRelationship::GRANT_MODIFY_OBJECTS };

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    // who and from where
    Open           open = Open::None;
    LLUUID         who;
    std::string    line; // the chat line the menu opened on ("" from a name)
    bool           hidden = false;
    Where          where  = Where::Pointer;
    ssperson::Rect anchor; // the panel, the name, or the pointer (w = h = 0)
    float          besideTop = ssperson::kBesideTopDp; // the card's top under the panel's (beside)
    Rml::ObserverPtr<Rml::Element> anchorEl; // the panel or name it opened by (followed; gone: closed)
    bool           anchorOpened = false; // it opened by an element (anchorEl's going closes it)
    ssperson::List list = ssperson::List::Chat; // the kind of list it opened from (RLVa's @shownames there)
    Rml::Vector2i  dims{ 0, 0 };     // the window's size it was placed for
    ssperson::PermGuard permGuard;   // a friend's switches: one toggle per click, none while asking
    // what is offered
    ssperson::Card              card;
    std::vector<ssperson::Item> items, subItems;
    Act                         subOf = Act::More; // the row whose submenu shows (More, Permissions)
    // the model
    bool                 cardOn = false, menuOn = false, subOn = false, hiddenFlag = false, hasMore = false, picOn = false,
                         friendMark = false, perms = false, wideOn = true;
    int                  dot = 0; // a friend's presence: 0 none, 1 online, 2 offline
    // (pic is bound as a decorator: never empty, or every load logs 'decorator: ;')
    std::string          name, cap, initials, pic = "none", picSource, wide, moreTip, friendTip, friendship, allow;
    std::vector<ActRow>  face;
    std::vector<MenuRow> rows, subRows;
    std::vector<PermRow> permRows;
    // placement (dp)
    ssperson::Rect button;           // the card's more button (its menu goes under it)
    ssperson::Rect menuRect;         // where the menu was placed (its submenu goes beside it)
    float          subRowY = 0.f;    // the More row's top
    bool           placed  = false;  // placed at the current sizes
    float          cardH = 0.f, cardCalc = 0.f, menuH = 0.f, ratio = 0.f; // cardH: as placed; cardCalc: ssperson's
    bool           changed = true, raise = false;
    F64            nextRefresh = 0;
    bool           hasHistory  = false; // a chat history with `who` (checked once when it opens: disk I/O)
};
State* gState = nullptr;

template <typename T> void set(State* s, T& field, const T& value, const char* variable)
{
    if (field == value)
        return;
    field = value;
    s->model.DirtyVariable(variable);
    s->changed = true;
}

bool inWorld() { return LLStartUp::getStartupState() >= STATE_STARTED; }

std::string tr(const char* name) { return LLTrans::getString(name); }

float ratioOf(const State* s)
{
    const float r = s && s->context ? s->context->GetDensityIndependentPixelRatio() : 1.f;
    return r > 0.f ? r : 1.f;
}

std::string labelOf(Act a)
{
    switch (a)
    {
        case Act::Message: return tr("NewUIPersonMessage");
        case Act::Profile: return tr("NewUIPersonProfile");
        case Act::EditProfile: return tr("NewUIPersonEditProfile");
        case Act::OfferTeleport: return tr("NewUIPersonOfferTeleport");
        case Act::Pay: return tr("NewUIPersonPay");
        case Act::AddFriend: return tr("NewUIPersonAddFriend");
        case Act::RequestTeleport: return tr("NewUIPersonRequestTeleport");
        case Act::FindOnMap: return tr("NewUIPersonFindOnMap");
        case Act::Call: return tr("NewUIPersonCall");
        case Act::Share: return tr("NewUIPersonShare");
        case Act::InviteToGroup: return tr("NewUIPersonInvite");
        case Act::ZoomIn: return tr("NewUIPersonLookAt");
        case Act::ChatHistory: return tr("NewUIPersonHistory");
        case Act::CopyName: return tr("NewUIPersonCopyName");
        case Act::CopySlurl: return tr("NewUIPersonCopyLink");
        case Act::CopyLine: return tr("NewUIPersonCopyLine");
        case Act::More: return tr("NewUIPersonMore");
        case Act::RemoveFriend: return tr("NewUIPersonRemoveFriend");
        case Act::Block: return tr("NewUIPersonBlock");
        case Act::Unblock: return tr("NewUIPersonUnblock");
        case Act::Report: return tr("NewUIPersonReport");
        case Act::Permissions: return tr("NewUIPersonPermissions");
        case Act::PermOnline: return tr("NewUIPersonSeeOnline");
        case Act::PermMap: return tr("NewUIPersonFindMe");
        case Act::PermEdit: return tr("NewUIPersonEditMine");
        case Act::PermNote: return std::string(); // (what they allow you: allowLine, the card's line)
    }
    return std::string();
}


// RLVa: under @showloc a teleport offer goes only to a @tplure exception or a friend who may map you
// (the classic contacts menu's rule; llviewermessage.cpp says so when it refuses).
bool rlvCanOfferTeleport(const LLUUID& who)
{
    if (!RlvActions::isRlvEnabled() || !gRlvHandler.hasBehaviour(RLV_BHVR_SHOWLOC))
        return true;
    const LLRelationship* buddy = LLAvatarTracker::instance().getBuddyInfo(who);
    return gRlvHandler.isException(RLV_BHVR_TPLURE, who, ERlvExceptionCheck::Permissive) ||
           (buddy && buddy->isRightGrantedTo(LLRelationship::GRANT_MAP_LOCATION));
}

// What the viewer knows about `who` now (`hasHistory`: checked when it opened, show()). The rows'
// greying follows the classic contact menus' enable rules and RLVa's.
ssperson::Facts factsOf(const LLUUID& who, bool line, bool hasHistory, ssperson::List list)
{
    ssperson::Facts f;
    f.self             = who == gAgentID;
    const bool named   = f.self || RlvActions::canShowName(RlvActions::SNC_DEFAULT, who);
    f.list             = list;
    f.hidden           = list != ssperson::List::Contacts && !named; // (classic checks names in nearby and chat lists only)
    f.canFriend        = named; // (every list: classic can_add / can_delete)
    f.friendOf         = LLAvatarActions::isFriend(who);
    f.blocked          = LLAvatarActions::isBlocked(who);
    f.line             = line;
    f.canMessage       = RlvActions::canStartIM(who);
    f.canOfferTeleport = LLAvatarActions::canOfferTeleport(who) && rlvCanOfferTeleport(who);
    f.canPay           = RlvActions::canPayAvatar(who);
    f.canMap           = LLAvatarActions::isAgentMappable(who) && !gRlvHandler.hasBehaviour(RLV_BHVR_SHOWWORLDMAP);
    f.canCall          = LLAvatarActions::canCall();
    f.canShare         = RlvActions::canGiveInventory(who) && !gRlvHandler.hasBehaviour(RLV_BHVR_SHOWINV); // (the picker is inventory)
    f.canBlock         = LLAvatarActions::canBlock(who);
    f.canZoom          = SLAvatarActions::canZoomIn(who);
    f.hasHistory       = hasHistory;
    if (const LLRelationship* buddy = f.friendOf ? LLAvatarTracker::instance().getBuddyInfo(who) : nullptr)
    {
        f.grantOnline = buddy->isRightGrantedTo(kRights[0]);
        f.grantMap    = buddy->isRightGrantedTo(kRights[1]);
        f.grantEdit   = buddy->isRightGrantedTo(kRights[2]);
    }
    return f;
}

std::string allowLine(const LLRelationship* r);

// The rows as the document shows them; `open` the row whose submenu shows; a note says what `who` allows you.
std::vector<MenuRow> rowsOf(const std::vector<ssperson::Item>& items, Act open = Act::Message, const LLUUID& who = LLUUID::null)
{
    std::vector<MenuRow> out;
    for (const ssperson::Item& i : items)
    {
        MenuRow r{ labelOf(i.act), i.on, i.groupStart, i.act == Act::More || i.act == Act::Permissions, i.bad };
        r.check   = i.check;
        r.checked = i.checked;
        r.note    = i.note;
        r.open    = r.sub && i.act == open;
        if (i.note)
            if (const LLRelationship* buddy = LLAvatarTracker::instance().getBuddyInfo(who))
                r.label = allowLine(buddy);
        out.push_back(std::move(r));
    }
    return out;
}

// The submenu of row `a` (More, a friend's Permissions).
std::vector<ssperson::Item> subFor(Act a, const ssperson::Facts& f) { return a == Act::Permissions ? ssperson::permsMenu(f) : ssperson::moreMenu(f); }

// The screen the card keeps inside (dp): the window less the top bar and the bottom pin bar's strip.
ssperson::Screen screenOf(State* s)
{
    const float r = ratioOf(s);
    const float w = float(s->context->GetDimensions().x) / r, h = float(s->context->GetDimensions().y) / r;
    const bool  atBottom = gSavedSettings.getBOOL("UINewBarAtBottom");
    float       bottom   = h - (SSNewUITools::instance().active() ? float(SSNewUITools::instance().bottomStripDp()) : 0.f);
    if (atBottom)
        bottom -= kTopBarDp;
    return { 0.f, atBottom ? 0.f : kTopBarDp, w, std::max(bottom, kTopBarDp + 100.f) };
}

ssperson::Rect rectOf(State* s, Rml::Element* e)
{
    const float         r    = ratioOf(s);
    const Rml::Vector2f at   = e->GetAbsoluteOffset(Rml::BoxArea::Border);
    const Rml::Vector2f size = e->GetBox().GetSize(Rml::BoxArea::Border);
    return { at.x / r, at.y / r, size.x / r, size.y / r };
}

void moveTo(State* s, const char* id, const ssperson::Pos& p)
{
    if (Rml::Element* e = s->doc ? s->doc->GetElementById(id) : nullptr)
    {
        e->SetProperty("left", std::to_string(int(std::lround(p.x))) + "dp");
        e->SetProperty("top", std::to_string(int(std::lround(p.y))) + "dp");
    }
    s->changed = true;
}

// The card, the menu and the submenu where they go at their current sizes.
void place(State* s)
{
    const ssperson::Screen screen = screenOf(s);
    if (s->cardOn)
        moveTo(s, "pcard", s->where == Where::Beside ? ssperson::placeBeside(s->anchor, ssperson::kCardW, s->cardH, screen, s->besideTop)
                                                     : ssperson::placeCard(s->anchor, ssperson::kCardW, s->cardH, screen));
    if (s->menuOn)
    {
        ssperson::Pos p;
        if (s->open == Open::Card) // under (or above) the more button, its right edge at the button's
            p = ssperson::placeCard({ s->button.x + s->button.w - ssperson::kMenuW, s->button.y, ssperson::kMenuW, s->button.h },
                                    ssperson::kMenuW, s->menuH, screen);
        else
            p = ssperson::placeMenu(s->anchor.x, s->anchor.y, ssperson::kMenuW, s->menuH, screen);
        s->menuRect = { p.x, p.y, ssperson::kMenuW, s->menuH };
        moveTo(s, "pmenu", p);
    }
    if (s->subOn)
        moveTo(s, "psub", ssperson::placeSub(s->menuRect, s->subRowY, ssperson::kMenuW, ssperson::menuHeight(s->subItems), screen));
    s->placed = true;
}

// What a friend lets you see, in words ("They let you see them online and on the map").
std::string allowLine(const LLRelationship* r)
{
    const ssperson::AllowWords words{ tr("NewUIPersonAllowOnline"), tr("NewUIPersonAllowMap"), tr("NewUIPersonAllowMapAlone"),
                                      tr("NewUIPersonAllowEdit"), tr("NewUIPersonAnd") };
    const std::string what = ssperson::allowText(r->isRightGrantedFrom(LLRelationship::GRANT_ONLINE_STATUS),
                                                 r->isRightGrantedFrom(LLRelationship::GRANT_MAP_LOCATION),
                                                 r->isRightGrantedFrom(LLRelationship::GRANT_MODIFY_OBJECTS), words);
    if (what.empty())
        return tr("NewUIPersonAllowsNothing");
    LLStringUtil::format_map_t args;
    args["[WHAT]"] = what;
    return LLTrans::getString("NewUIPersonAllows", args);
}

// The person and their actions, again (names and pictures arrive, a friendship or a block changes).
void refreshRows(State* s);
void refresh(State* s)
{
    try
    {
        refreshRows(s);
    }
    catch (const std::bad_alloc&) // out of memory: the last good card stays
    {
    }
}
void refreshRows(State* s)
{
    if (s->open == Open::None)
        return;
    const ssperson::Facts f = factsOf(s->who, !s->line.empty(), s->hasHistory, s->list);
    s->hidden               = f.hidden;
    LLAvatarName av;
    const bool   known = LLAvatarNameCache::get(s->who, &av);
    const ssperson::Shown shown =
        // (the shared resident-name policy: the display name, the username on its own line under it)
        ssperson::shown(f.hidden, known, f.friendOf, known ? ssnewui::newuiAvatarName(av, false) : std::string(),
                        known ? ssnewui::newuiAvatarUserName(av) : std::string(),
                        known && f.hidden ? RlvStrings::getAnonym(av) : std::string(), tr("NewUIPersonLoading"));

    // the caption: the user name, how far they are when nearby, else a friend's presence
    std::string where;
    LLVector3d  at;
    const bool  here = !f.self && LLWorld::getInstance()->getAvatar(s->who, at);
    if (here)
    {
        // (the radar's rule: an unknown altitude, z == AVATAR_UNKNOWN_Z_OFFSET, is "over" the draw distance)
        const ssperson::Away a = ssperson::away(dist_vec(at, gAgent.getPositionGlobal()), at.mdV[VZ], gSavedSettings.getF32("RenderFarClip"));
        if (a.metres >= 0)
        {
            LLStringUtil::format_map_t args;
            args["[DISTANCE]"] = std::to_string(a.metres);
            where              = LLTrans::getString(a.beyond ? "NewUIPersonAwayBeyond" : "NewUIPersonAway", args);
        }
    }
    const LLRelationship* buddy  = f.friendOf && !f.hidden ? LLAvatarTracker::instance().getBuddyInfo(s->who) : nullptr;
    const bool            online = buddy && buddy->isOnline();
    if (where.empty() && buddy)
        where = tr(online || here ? "NewUIPersonOnline" : "NewUIPersonOffline");
    set(s, s->name, shown.name, "name");
    set(s, s->cap, ssperson::dotJoin({ shown.user, where }), "cap");
    set(s, s->initials, ssperson::initials(shown.name), "initials");
    set(s, s->hiddenFlag, f.hidden, "hidden");
    set(s, s->friendMark, shown.friendMark, "friendMark");
    set(s, s->dot, ssperson::presenceDot(buddy != nullptr, online, here), "dot");

    // the picture: the shared bounded request path (no disk here); kept while the atlas still has it
    const float area   = ssperson::kPictureDp * ssperson::kPictureDp * ratioOf(s) * ratioOf(s);
    std::string source = shown.picture ? ssnewui::avatarPictureSource(s->who, area) : std::string();
    if (source.empty() && shown.picture && !s->picSource.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(s->picSource, area))
        source = s->picSource;
    s->picSource = source;
    set(s, s->picOn, !source.empty(), "picOn");
    set(s, s->pic, source.empty() ? std::string("none") : "llavatar('" + source + "')", "pic");

    float cardH = 0.f, menuH = 0.f;
    if (s->open == Open::Card)
    {
        s->card = ssperson::card(f);
        std::vector<ActRow> face;
        for (const ssperson::Item& i : s->card.face)
            face.push_back({ labelOf(i.act), i.on, i.accent });
        set(s, s->face, face, "face");
        set(s, s->hasMore, !s->card.more.empty(), "hasMore");
        set(s, s->wide, s->card.addFriend ? labelOf(Act::AddFriend) : std::string(), "wide");
        set(s, s->wideOn, s->card.addFriendOn, "wideOn"); // (greyed where RLVa hides the name)
        set(s, s->perms, s->card.perms && buddy != nullptr, "perms");
        std::vector<PermRow> perms;
        if (s->perms)
        {
            const char* const labels[3] = { "NewUIPersonSeeOnline", "NewUIPersonFindMe", "NewUIPersonEditMine" };
            for (int i = 0; i < 3; ++i)
                perms.push_back({ tr(labels[i]), buddy->isRightGrantedTo(kRights[i]) });
            set(s, s->allow, allowLine(buddy), "allow");
        }
        set(s, s->permRows, perms, "permRows");
        ssperson::Card measured = s->card;
        measured.perms          = s->perms;
        cardH                   = ssperson::cardHeight(measured);
        if (s->menuOn)
            s->items = ssperson::freeze(s->items, s->card.more); // (an open menu keeps its rows)
    }
    else
    {
        s->items    = ssperson::freeze(s->items, ssperson::menu(f));
        s->subItems = ssperson::freeze(s->subItems, subFor(s->subOf, f));
    }
    set(s, s->rows, rowsOf(s->items, s->subOn ? s->subOf : Act::Message), "items");
    set(s, s->subRows, rowsOf(s->subItems, Act::Message, s->who), "subItems");
    if (s->menuOn)
        menuH = ssperson::menuHeight(s->items);
    if (cardH != s->cardCalc || menuH != s->menuH)
    {
        s->cardCalc = cardH;
        s->cardH    = cardH;
        s->menuH    = menuH;
        s->placed   = false;
    }
}

void closeSub(State* s)
{
    set(s, s->subOn, false, "subOn");
    set(s, s->rows, rowsOf(s->items), "items");
}

void closeAll(State* s)
{
    s->open = Open::None;
    s->who.setNull();
    s->line.clear();
    s->items.clear();
    s->subItems.clear();
    s->subOf = Act::More;
    s->picSource.clear();
    s->anchorEl.reset();
    s->anchorOpened = false;
    s->cardCalc = s->cardH = 0.f;
    set(s, s->cardOn, false, "cardOn");
    set(s, s->menuOn, false, "menuOn");
    closeSub(s);
}

// Runs `item` for the person shown, then closes. Under @shownames only the rows the card offered
// there run (ssperson keeps the rest off it). `item` by value: closeAll clears the rows it came from.
void perform(State* s, ssperson::Item item)
{
    if (!item.on || item.act == Act::More || item.act == Act::Permissions || item.note)
        return;
    const LLUUID      who      = s->who;
    const std::string line     = s->line;
    const ssperson::List list = s->list;
    closeAll(s);
    if (item.act == Act::CopyLine)
    {
        const LLWString text = utf8str_to_wstring(line);
        LLClipboard::instance().copyToClipboard(text, 0, narrow(text.length()));
        return;
    }
    SSNewUIPerson::run(ssperson::actionId(item.act), who, list);
}

void act(int i)
{
    State* s = gState;
    if (s && s->open == Open::Card && i >= 0 && i < int(s->card.face.size()))
        perform(s, s->card.face[size_t(i)]);
}

void widen()
{
    State* s = gState;
    if (s && s->open == Open::Card && s->card.addFriend && s->card.addFriendOn)
        perform(s, ssperson::Item{ Act::AddFriend });
}

// The name on the card: their profile (not for a hidden name).
void nameClick()
{
    State* s = gState;
    if (s && s->open == Open::Card && !s->hidden)
        perform(s, ssperson::Item{ Act::Profile });
}

// The question modify rights ask (GrantModifyRights / RevokeModifyRights) is still open.
bool askingModify()
{
    bool asking = false;
    if (LLNotificationChannelPtr modal = LLNotifications::instance().getChannel("AlertModal"))
        modal->forEachNotification([&asking](LLNotificationPtr n)
                                   {
                                       if (n && n->isActive() && (n->getName() == "GrantModifyRights" || n->getName() == "RevokeModifyRights"))
                                           asking = true;
                                   });
    return asking;
}

// A friend's permission switched (the classic friends list's: LLAvatarActions::toggleFriendPermission; editing
// your objects asks first, GrantModifyRights / RevokeModifyRights). The card's switches, the menu's
// Permissions › rows and the world menu's (SSNewUIPerson::run "perm_*") all switch it here.
bool togglePerm(const LLUUID& who, int i)
{
    if (i < 0 || i >= 3 || !LLAvatarActions::isFriend(who) || (i == 2 && askingModify()))
        return false; // (not a friend, or its question still open)
    LLAvatarActions::toggleFriendPermission(who, kRights[i]);
    return true;
}

void perm(int i)
{
    State* s = gState;
    if (!s || s->open != Open::Card || !s->perms || i < 0 || i >= 3 || !LLAvatarActions::isFriend(s->who))
        return;
    if (!s->permGuard.allow(i, i == 2 && askingModify(), LLTimer::getTotalSeconds()))
        return; // the second click of a double click, or its question still open
    togglePerm(s->who, i);
    s->nextRefresh = 0;
}

// The card's more button: its menu under the button (again: closed).
void more(Rml::Event& ev)
{
    State* s = gState;
    if (!s || s->open != Open::Card)
        return;
    if (s->menuOn)
    {
        set(s, s->menuOn, false, "menuOn");
        return;
    }
    if (Rml::Element* button = ev.GetCurrentElement())
        s->button = rectOf(s, button);
    s->items = s->card.more;
    set(s, s->rows, rowsOf(s->items), "items");
    set(s, s->menuOn, true, "menuOn");
    s->menuH  = ssperson::menuHeight(s->items);
    s->placed = false;
}

void openSub(State* s, int i)
{
    if (i < 0 || i >= int(s->items.size()))
        return;
    const Act of = s->items[size_t(i)].act;
    std::vector<ssperson::Item> sub = subFor(of, factsOf(s->who, !s->line.empty(), s->hasHistory, s->list));
    if (sub.empty())
        return;
    s->subOf    = of;
    s->subItems = std::move(sub);
    set(s, s->rows, rowsOf(s->items, of), "items");
    set(s, s->subRows, rowsOf(s->subItems, Act::Message, s->who), "subItems");
    // the row's top: the menu's border and padding, the rows and separators above it
    float y = s->menuRect.y + 1.f + ssperson::kMenuPadDp;
    for (int r = 0; r <= i && r < int(s->items.size()); ++r)
        y += (s->items[size_t(r)].groupStart ? ssperson::kSepDp : 0.f) + (r < i ? ssperson::kRowDp : 0.f);
    s->subRowY = y;
    set(s, s->subOn, true, "subOn");
    s->placed = false;
}

void pick(int i)
{
    State* s = gState;
    if (!s || i < 0 || i >= int(s->items.size()))
        return;
    const ssperson::Item item = s->items[size_t(i)];
    if (item.act == Act::More || item.act == Act::Permissions)
    {
        if (s->subOn && s->subOf == item.act)
            closeSub(s);
        else
            openSub(s, i);
        return;
    }
    perform(s, item);
}

void point(int i)
{
    State* s = gState;
    if (!s || s->open != Open::Menu || i < 0 || i >= int(s->items.size()))
        return;
    const Act a = s->items[size_t(i)].act;
    if (a == Act::More || a == Act::Permissions)
    {
        if (!s->subOn || s->subOf != a)
            openSub(s, i);
    }
    else if (s->subOn)
        closeSub(s);
}

void subPick(int i)
{
    State* s = gState;
    if (!s || i < 0 || i >= int(s->subItems.size()))
        return;
    const ssperson::Item item = s->subItems[size_t(i)];
    if (item.check) // a friend's permission: switched in place, the menu stays (its tick follows the grant)
    {
        if (item.on && togglePerm(s->who, item.act == Act::PermOnline ? 0 : item.act == Act::PermMap ? 1 : 2))
            s->nextRefresh = 0;
        return;
    }
    perform(s, item);
}

// The card or menu for `who` opened (or another person's): the chat history checked here, once (it
// waits on the log writer and reads the disk; the refresh runs 4 times a second).
void show(State* s)
{
    s->hasHistory  = LLLogChat::isTranscriptExist(s->who);
    s->nextRefresh = LLTimer::getTotalSeconds() + kRefreshPeriod;
    s->placed      = false;
    s->raise       = true;
    s->changed     = true;
    refresh(s);
}

// (The RmlUi host failed: its context is gone, nothing of it is touched again.)
bool alive(const State* s) { return s && s->doc && !SSNewUI::abandoned(); }

// Decision 7: "After Block or Remove friend, a note top-centre says what happened and offers Undo." The
// name as the card showed it (the anonym under @shownames); Undo unblocks.
void noteBlocked(const LLUUID& who, bool named)
{
    LLAvatarName av;
    const bool   known = LLAvatarNameCache::get(who, &av);
    LLStringUtil::format_map_t args;
    args["[NAME]"] = !known ? tr("NewUIPersonLoading") : named ? ssnewui::newuiAvatarName(av, false) : RlvStrings::getAnonym(av);
    SSNewUINotices::instance().note("person-blocked-" + who.asString(), LLTrans::getString("NewUIPersonBlockedNote", args),
                                    tr("NewUIPersonUndo"), [who]()
                                    {
                                        if (LLAvatarActions::isBlocked(who))
                                            LLAvatarActions::toggleBlock(who);
                                    });
}

bool canOpen(State* s, const LLUUID& who)
{
    return alive(s) && who.notNull() && inWorld() && !SSCameraMode::active() && !SLVideoStudio::active();
}
} // namespace

SSNewUIPerson& SSNewUIPerson::instance()
{
    static SSNewUIPerson person;
    return person;
}

bool SSNewUIPerson::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context    = context;
        s->moreTip    = tr("NewUIPersonMoreTip");
        s->friendTip  = tr("NewUIPersonFriendTip");
        s->friendship = tr("NewUIPersonFriendship");
        Rml::DataModelConstructor m = context->CreateDataModel("person");
        if (!m)
            throw std::bad_alloc();
        if (auto a = m.RegisterStruct<ActRow>())
        {
            a.RegisterMember("label", &ActRow::label);
            a.RegisterMember("on", &ActRow::on);
            a.RegisterMember("accent", &ActRow::accent);
        }
        m.RegisterArray<std::vector<ActRow>>();
        if (auto r = m.RegisterStruct<MenuRow>())
        {
            r.RegisterMember("label", &MenuRow::label);
            r.RegisterMember("on", &MenuRow::on);
            r.RegisterMember("sep", &MenuRow::sep);
            r.RegisterMember("sub", &MenuRow::sub);
            r.RegisterMember("bad", &MenuRow::bad);
            r.RegisterMember("check", &MenuRow::check);
            r.RegisterMember("checked", &MenuRow::checked);
            r.RegisterMember("note", &MenuRow::note);
            r.RegisterMember("open", &MenuRow::open);
        }
        m.RegisterArray<std::vector<MenuRow>>();
        if (auto p = m.RegisterStruct<PermRow>())
        {
            p.RegisterMember("label", &PermRow::label);
            p.RegisterMember("on", &PermRow::on);
        }
        m.RegisterArray<std::vector<PermRow>>();
        m.Bind("cardOn", &s->cardOn);
        m.Bind("menuOn", &s->menuOn);
        m.Bind("subOn", &s->subOn);
        m.Bind("hidden", &s->hiddenFlag);
        m.Bind("hasMore", &s->hasMore);
        m.Bind("picOn", &s->picOn);
        m.Bind("friendMark", &s->friendMark);
        m.Bind("perms", &s->perms);
        m.Bind("dot", &s->dot);
        m.Bind("name", &s->name);
        m.Bind("cap", &s->cap);
        m.Bind("initials", &s->initials);
        m.Bind("pic", &s->pic);
        m.Bind("wide", &s->wide);
        m.Bind("wideOn", &s->wideOn);
        m.Bind("moreTip", &s->moreTip);
        m.Bind("friendTip", &s->friendTip);
        m.Bind("friendship", &s->friendship);
        m.Bind("allow", &s->allow);
        m.Bind("face", &s->face);
        m.Bind("items", &s->rows);
        m.Bind("subItems", &s->subRows);
        m.Bind("permRows", &s->permRows);
        m.BindEventCallback("act", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) act(a[0].Get<int>()); });
        m.BindEventCallback("widen", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { widen(); });
        m.BindEventCallback("nameClick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { nameClick(); });
        // (a switch's dblclick: the click after it is the same double click, not a second toggle)
        m.BindEventCallback("permDouble", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (gState && !a.empty()) gState->permGuard.doubled(a[0].Get<int>(), LLTimer::getTotalSeconds()); });
        m.BindEventCallback("perm", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) perm(a[0].Get<int>()); });
        m.BindEventCallback("more", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList&) { more(ev); });
        m.BindEventCallback("pick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) pick(a[0].Get<int>()); });
        m.BindEventCallback("point", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) point(a[0].Get<int>()); });
        m.BindEventCallback("subPick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) subPick(a[0].Get<int>()); });
        s->model = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        if (s->model)
            context->RemoveDataModel("person");
        delete s;
        return false;
    }
    gState = s;
    ssnewui::registerNativeImageDecorators(); // llavatar(): the round picture (idempotent per session)
    s->doc = load(SSNewUIPersonDocs::kPersonRml, "newui-person.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    // Always shown (the card and menus show only while open); never focused.
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    return true;
}

bool SSNewUIPerson::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    Rml::ElementDocument* fresh = load(SSNewUIPersonDocs::kPersonRml, "newui-person.rml");
    if (!fresh)
        return false; // keep the old look rather than lose the card
    const bool shown = s->doc && s->doc->IsVisible();
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    if (shown)
        s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    closeAll(s);
    s->model.DirtyAllVariables();
    s->changed = true;
    return true;
}

void SSNewUIPerson::stop()
{
    State* s = gState;
    if (!s)
        return;
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("person");
    delete s;
    gState = nullptr;
}

bool SSNewUIPerson::active() const { return gState != nullptr; }

bool SSNewUIPerson::ownsDocument(const Rml::ElementDocument* doc) const { return gState && doc && doc == gState->doc; }

bool SSNewUIPerson::sync()
{
    State* s = gState;
    if (!alive(s))
        return false;
    const float ratio = ratioOf(s);
    if (ratio != s->ratio)
    {
        s->ratio  = ratio;
        s->placed = false;
    }
    if (s->open != Open::None && (!inWorld() || SSCameraMode::active() || SLVideoStudio::active()))
        closeAll(s);
    // The window resized or the UI scale changed: placed again.
    if (const Rml::Vector2i dims = s->context->GetDimensions(); dims != s->dims)
    {
        s->dims   = dims;
        s->placed = false;
    }
    // The panel or name it opened by: followed while it moves, and the card closes when it goes.
    if (s->open == Open::Card && s->where != Where::Pointer && s->anchorOpened)
    {
        Rml::Element* anchor = s->anchorEl.get();
        if (!anchor || !anchor->IsVisible(true))
            closeAll(s);
        else
        {
            const ssperson::Rect r = rectOf(s, anchor);
            if (std::fabs(r.x - s->anchor.x) > 0.5f || std::fabs(r.y - s->anchor.y) > 0.5f || std::fabs(r.w - s->anchor.w) > 0.5f ||
                std::fabs(r.h - s->anchor.h) > 0.5f)
            {
                s->anchor = r;
                s->placed = false;
            }
        }
    }
    if (s->open != Open::None)
    {
        const F64 now = LLTimer::getTotalSeconds();
        if (now >= s->nextRefresh)
        {
            s->nextRefresh = now + kRefreshPeriod;
            refresh(s);
        }
        // The card as tall as laid out (a long name, a font): placed again when ssperson's height was off.
        if (s->cardOn && s->placed)
            if (Rml::Element* card = s->doc->GetElementById("pcard"))
            {
                const float laid = card->GetOffsetHeight() / ratioOf(s);
                if (laid > 1.f && std::fabs(laid - s->cardH) > 1.f)
                {
                    s->cardH  = laid;
                    s->placed = false;
                }
            }
        if (!s->placed)
            place(s);
        if (s->raise)
        {
            s->raise = false;
            s->doc->PullToFront(); // over the windows and the cards; never focused
        }
    }
    const bool changed = s->changed;
    s->changed         = false;
    return changed;
}

bool SSNewUIPerson::openCard(const LLUUID& who, Rml::Element* anchor, bool beside, float topOffsetDp, ssperson::List list)
{
    State* s = gState;
    if (!canOpen(s, who))
        return false;
    closeAll(s);
    s->open         = Open::Card;
    s->who          = who;
    s->list         = list;
    s->where        = beside ? Where::Beside : Where::Under;
    s->besideTop    = topOffsetDp;
    s->anchor       = anchor ? rectOf(s, anchor) : ssperson::Rect{ 120.f, 120.f, 0.f, 0.f };
    s->anchorEl     = anchor ? anchor->GetObserverPtr() : Rml::ObserverPtr<Rml::Element>();
    s->anchorOpened = anchor != nullptr;
    set(s, s->cardOn, true, "cardOn");
    show(s);
    return true;
}

bool SSNewUIPerson::openMenu(const LLUUID& who, float xDp, float yDp, ssperson::List list, const std::string& line)
{
    State* s = gState;
    if (!canOpen(s, who))
        return false;
    closeAll(s);
    s->open     = Open::Menu;
    s->who      = who;
    s->line     = line;
    s->list     = list;
    s->where    = Where::Pointer;
    s->anchor   = { xDp, yDp, 0.f, 0.f };
    set(s, s->menuOn, true, "menuOn");
    show(s);
    if (s->items.empty()) // (nothing to offer: never an empty menu)
    {
        closeAll(s);
        return false;
    }
    return true;
}

bool SSNewUIPerson::openMenu(const LLUUID& who, const Rml::Event& ev, ssperson::List list, const std::string& line)
{
    const float r = ratioOf(gState);
    return openMenu(who, ev.GetParameter<float>("mouse_x", 0.f) / r, ev.GetParameter<float>("mouse_y", 0.f) / r, list, line);
}

bool SSNewUIPerson::overlaps(const Rml::Element* e) const
{
    State* s = gState;
    if (!alive(s) || s->open == Open::None || !e)
        return false;
    const ssperson::Rect r = rectOf(s, const_cast<Rml::Element*>(e));
    for (const char* id : { "pcard", "pmenu", "psub" })
        if (Rml::Element* mine = s->doc->GetElementById(id); mine && mine->IsVisible(true) && ssperson::overlaps(rectOf(s, mine), r))
            return true;
    return false;
}

bool SSNewUIPerson::isOpen() const { return alive(gState) && gState->open != Open::None; }

bool SSNewUIPerson::cardFrom(const Rml::Element* anchor) const
{
    const State* s = gState;
    return alive(gState) && anchor && s->open == Open::Card && s->anchorOpened && s->anchorEl.get() == anchor;
}

bool SSNewUIPerson::reanchor(const Rml::Element* from, Rml::Element* to)
{
    State* s = gState;
    if (!to || !cardFrom(from))
        return false;
    s->anchorEl = to->GetObserverPtr();
    s->anchor   = rectOf(s, to);
    s->placed   = false;
    return true;
}

void SSNewUIPerson::close()
{
    if (alive(gState) && gState->open != Open::None)
        closeAll(gState);
}

bool SSNewUIPerson::handleKey(KEY key, MASK mask)
{
    State* s = gState;
    if (!alive(s) || s->open == Open::None || key != KEY_ESCAPE || mask != MASK_NONE)
        return false;
    if (s->subOn)
        closeSub(s); // the submenu first, then the card's menu, then the rest
    else if (s->open == Open::Card && s->menuOn)
        set(s, s->menuOn, false, "menuOn");
    else
        closeAll(s);
    return true;
}

std::string SSNewUIPerson::anonym(const LLUUID& who)
{
    LLAvatarName av;
    if (who.notNull() && LLAvatarNameCache::get(who, &av))
        return RlvStrings::getAnonym(av);
    return tr("NewUIPersonLoading");
}

ssperson::Facts SSNewUIPerson::facts(const LLUUID& who, ssperson::List list, bool hasHistory)
{
    return factsOf(who, false, hasHistory, list);
}

std::string SSNewUIPerson::label(ssperson::Act a) { return labelOf(a); }

bool SSNewUIPerson::togglePermission(const LLUUID& who, int right) { return togglePerm(who, right); }

std::string SSNewUIPerson::allows(const LLUUID& who)
{
    const LLRelationship* buddy = LLAvatarTracker::instance().getBuddyInfo(who);
    return buddy ? allowLine(buddy) : std::string();
}

std::string SSNewUIPerson::shownName(const LLUUID& who)
{
    if (who != gAgentID && !RlvActions::canShowName(RlvActions::SNC_DEFAULT, who))
        return anonym(who);
    LLAvatarName av;
    return LLAvatarNameCache::get(who, &av) ? ssnewui::newuiAvatarName(av, false) : tr("NewUIPersonLoading");
}

bool SSNewUIPerson::allowed(const std::string& id, const LLUUID& who, ssperson::List list)
{
    return ssperson::allowed(list, id, who == gAgentID || RlvActions::canShowName(RlvActions::SNC_DEFAULT, who));
}

bool SSNewUIPerson::run(const std::string& id, const LLUUID& who, ssperson::List list)
{
    if (who.isNull())
        return false;
    // Under @shownames only what classic offers in that kind of list runs (ssperson::allowed); every row
    // offering an action greys by the same rule, so this refuses nothing a person could pick. A teleport
    // from a chat name goes out naming nobody (NearbyPeopleContextMenu); a contacts list names them.
    const bool named = who == gAgentID || RlvActions::canShowName(RlvActions::SNC_DEFAULT, who);
    if (!ssperson::allowed(list, id, named))
        return true; // refused: classic does not offer it there
    const bool showName = named || list == ssperson::List::Contacts;
    if (id == "im")
        LLAvatarActions::startIM(who); // RLVa @startim / @sendim: refused there, with the classic notice
    else if (id == "profile")
        LLAvatarActions::showProfile(who);
    else if (id == "offer_tp")
    {
        RlvActions::setShowName(RlvActions::SNC_TELEPORTOFFER, showName);
        LLAvatarActions::offerTeleport(who); // RLVa @showloc / @tplure: refused there, with the classic notice
        RlvActions::setShowName(RlvActions::SNC_TELEPORTOFFER, true);
    }
    else if (id == "request_tp")
    {
        RlvActions::setShowName(RlvActions::SNC_TELEPORTREQUEST, showName);
        LLAvatarActions::teleportRequest(who);
        RlvActions::setShowName(RlvActions::SNC_TELEPORTREQUEST, true);
    }
    else if (id == "call")
        LLAvatarActions::startCall(who);
    else if (id == "pay")
    {
        if (RlvActions::canPayAvatar(who))
            LLAvatarActions::pay(who);
    }
    else if (id == "map")
        LLAvatarActions::showOnMap(who);
    else if (id == "share")
        LLAvatarActions::share(who);
    else if (id == "invite")
        LLAvatarActions::inviteToGroup(who);
    else if (id == "friend")
        LLAvatarActions::requestFriendshipDialog(who);
    else if (id == "unfriend")
        LLAvatarActions::removeFriendDialog(who); // asks first, as classic
    else if (id == "block")
    {
        // as classic: at once; then a note top centre says so and offers Undo (decision 7). Only when not
        // blocked already (the row said Block: never an unblock on a changed state).
        if (!LLAvatarActions::isBlocked(who) && LLAvatarActions::toggleBlock(who))
            noteBlocked(who, showName);
    }
    else if (id == "unblock")
    {
        if (LLAvatarActions::isBlocked(who))
            LLAvatarActions::toggleBlock(who);
    }
    else if (id == "report")
        SLAvatarActions::reportAbuse(who);
    else if (id == "perm_online" || id == "perm_map" || id == "perm_edit")
        togglePerm(who, id == "perm_online" ? 0 : id == "perm_map" ? 1 : 2); // (as the card's switch: editing asks first)
    else if (id == "zoom")
    {
        if (SLAvatarActions::canZoomIn(who))
            SLAvatarActions::zoomIn(who);
    }
    else if (id == "track")
        FSRadar::getInstance()->startTracking(who);
    else if (id == "face")
    {
        if (FSAvatarAlignBase::canFaceAvatarID(who))
            FSAvatarAlignBase::faceAvatarID(who);
    }
    else if (id == "teleport_to")
    {
        if (SLAvatarActions::canTeleportTo(who))
            SLAvatarActions::teleportTo(who);
    }
    else if (id == "history")
    {
        if (LLLogChat::isTranscriptExist(who))
            LLAvatarActions::viewChatHistory(who);
    }
    else if (id == "contact_set")
    {
        if (named)
            LLAvatarActions::addToContactSet(who);
    }
    else if (id == "copy_full" || id == "copy_display" || id == "copy_username")
    {
        if (named)
            SLAvatarActions::copyData(who, id == "copy_full"      ? SLAvatarActions::E_DATA_COMPLETE_NAME
                                           : id == "copy_display" ? SLAvatarActions::E_DATA_DISPLAY_NAME
                                                                  : SLAvatarActions::E_DATA_ACCOUNT_NAME);
    }
    else if (id == "copy_slurl")
        SLAvatarActions::copyData(who, SLAvatarActions::E_DATA_SLURL);
    else if (id == "copy_id")
        SLAvatarActions::copyData(who, SLAvatarActions::E_DATA_UUID);
    else if (id == "render_normal" || id == "render_never" || id == "render_always")
        FSFloaterRadarMenu::FSRadarMenu::setRenderMode({ who }, id == "render_normal" ? 0 : id == "render_never" ? 1 : 2);
    else if (id == "freeze" || id == "eject")
    {
        if (SLAvatarActions::canFreezeEject(who))
        {
            if (id == "freeze")
                SLAvatarActions::parcelFreeze(who);
            else
                SLAvatarActions::parcelEject(who);
        }
    }
    else if (id == "estate_home" || id == "estate_kick" || id == "estate_ban")
    {
        if (SLAvatarActions::canManageAvatarsEstate(who))
        {
            if (id == "estate_home")
                SLAvatarActions::estateTeleportHome(who);
            else if (id == "estate_kick")
                SLAvatarActions::estateKick(who);
            else
                SLAvatarActions::estateBan(who);
        }
    }
    else
        return false;
    return true;
}
