// #703 The new interface's notes top centre and cards top right, and the bell's list (see ssnewuinotices.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuinotices.h"
#include "ssnewui.h"

#include "llagent.h"
#include "llavataractions.h"
#include "llavatarnamecache.h"
#include "llchannelmanager.h"
#include "llfloater.h"
#include "llfloaterreg.h"
#include "llfloaterreporter.h"
#include "llgroupactions.h"
#include "llinspect.h"
#include "ssnewuiavatar.h"
#include "ssnewuiavatarnames.h"
#include "ssnewuicolumn.h"
#include "ssnewuidocs.h"
#include "ssnewuichatmarkup.h" // (an opened group notice's text: its links)
#include "ssnewuimenus.h" // (B-M3: an arrival waits while the Menu is open)
#include "ssnewuinoticequeue.h"
#include "ssnewuiperson.h" // #703 task 20: a sender's card
#include "ssnewuiplace.h"  // (B-M3: the place list open)
#include "ssnewuitools.h"  // (B-M6: the bottom bar's strip)
#include "llnotificationhandler.h"
#include "llnotifications.h"
#include "llscreenchannel.h"
#include "llscriptfloater.h"
#include "lltoast.h"
#include "lltoastgroupnotifypanel.h"
#include "llstartup.h"
#include "lltrans.h"
#include "llui.h"
#include "llurlaction.h"
#include "llurlregistry.h"
#include "llviewercontrol.h"
#include "llviewermessage.h" // (LLOfferInfo: a notice's attachment kept)
#include "llviewerwindow.h"
#include "rlvactions.h"
#include "sscameramode.h"
#include "slvideostudio.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Event.h>
#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <new>
#include <set>
#include <string>
#include <vector>

namespace
{
constexpr F64 kRefreshPeriod = 0.25; // answered or gone notifications, names: 4x a second

// The notes' rows.
struct NoteRow
{
    std::string key, text, link, alpha = "1.00"; // alpha: its opacity (a style: never empty)
    bool operator==(const NoteRow& o) const { return key == o.key && text == o.text && link == o.link && alpha == o.alpha; }
};

struct Line
{
    std::string           text, link;
    std::function<void()> onLink;
};

// What a card's button does.
struct Action
{
    enum Type
    {
        Respond, // the notification's own button (`name`)
        Inspect, // a group notice: Open, the card shows the whole notice in place
        Dismiss, // a group notice, or a card with nothing else: as the well's close
        Group,   // an opened group notice: the group's profile (the card stays)
        Done,    // an opened group notice: as Dismiss, filled (the likeliest once it is read)
        // a script dialog card's more menu (task 14b)
        MuteObject, // the form's Block: the object muted, as the classic Block
        BlockOwner, // the object's owner blocked; the dialog ignored
        Report      // the object reported; the dialog stays
    };
    Type        type = Respond;
    std::string name, label;
    bool        bad = false; // Block or Mute: the bad colour (Report stays in the text colour)
};

// A card as it shows, from its newest notification.
struct Described
{
    std::string         name, rest, cap;
    LLUUID              avatar, group;
    std::vector<Action> face, more;
    // a group notice opened in place: its subject, sender and date, its text (rich markup: links), its
    // attachment's name, and its actions then (Group, Done)
    std::string         subj, meta, body, att;
    std::vector<Action> openFace;
};

// A card's description, kept per notification until what it is drawn from changes (its message, its
// buttons, a name arriving, RLVa's names): describing parses links and looks names up.
struct Cached
{
    std::string sig;
    Described   d;
};

// The model's rows.
struct ActRow
{
    std::string label;
    bool        accent = false;
    bool operator==(const ActRow& o) const { return label == o.label && accent == o.accent; }
};
// A script dialog card's button grid (task 14b): rows of three cells, -1 an empty cell.
struct GridCell
{
    std::string label;
    int         i    = -1;   // the script's button (an index into its buttons)
    bool        none = true; // an empty cell (it keeps the grid's columns)
    bool operator==(const GridCell& o) const { return label == o.label && i == o.i && none == o.none; }
};
struct GridRow
{
    std::vector<GridCell> cells;
    bool operator==(const GridRow& o) const { return cells == o.cells; }
};
// An item of the column, in order: a card, a script dialog card, a classic dialog's place, or the gap a
// closed one left; then the dialog cards the person put elsewhere (floating, placed by left / top).
struct ColRow
{
    std::string         key, eid, kind, h = "auto"; // kind: card / sd / dlg / gap; eid: its element's id; h: its height (a style)
    std::string         name, rest, cap, count;
    bool                link = false, hasMore = false;
    std::vector<ActRow> acts;
    std::string         pid; // #703 task 20: the sender when a person (their menu on a right-click, ssnewui.cpp)
    std::string         nid; // the notification a card row shows (not bound: a press acts on it, B-M7)
    // a group notice opened in place: its subject, sender and date, text, attachment (Keep while it can be)
    bool                opened = false, attOn = false, attKept = false;
    std::string         subj, meta, body, att;
    // a script dialog card (sd): `name` the object, `owner` + `rest` its owner's line, `msg` the script's
    // message, `grid` its buttons, or `box` a text field with `text` typed; `floating` out of the column
    std::string          owner, msg, text, left = "auto", top = "auto", z = "0";
    bool                 box = false, floating = false;
    std::vector<GridRow> grid;
    bool operator==(const ColRow& o) const
    {
        return key == o.key && eid == o.eid && kind == o.kind && h == o.h && name == o.name && rest == o.rest && cap == o.cap && count == o.count &&
               link == o.link && hasMore == o.hasMore && acts == o.acts && owner == o.owner && msg == o.msg && text == o.text &&
               left == o.left && top == o.top && z == o.z && box == o.box && floating == o.floating && grid == o.grid && pid == o.pid &&
               nid == o.nid && opened == o.opened && attOn == o.attOn && attKept == o.attKept && subj == o.subj && meta == o.meta &&
               body == o.body && att == o.att;
    }
};
// A card waiting in the list; the open one shows its caption and actions in place. A script dialog
// waiting for room (sd) opens in place too: its message, its buttons or its text box, Ignore and more.
// `hole`: one that left while a dialog's text box has the keyboard (its place held: RmlUi keeps a
// data-for's elements by index).
struct ListRow
{
    std::string          key, eid, name, rest, cap, count;
    bool                 group = false, open = false, hasMore = false, sd = false, hole = false, box = false;
    std::vector<ActRow>  acts;
    std::string          msg, text;
    std::vector<GridRow> grid;
    std::string          nid; // the notification a card row shows (not bound: a press acts on it, B-M7)
    bool                 opened = false, attOn = false, attKept = false; // (as ColRow's)
    std::string          subj, meta, body, att;
    bool operator==(const ListRow& o) const
    {
        return key == o.key && eid == o.eid && name == o.name && rest == o.rest && cap == o.cap && count == o.count && group == o.group &&
               open == o.open && hasMore == o.hasMore && sd == o.sd && hole == o.hole && box == o.box && acts == o.acts && msg == o.msg &&
               text == o.text && grid == o.grid && nid == o.nid && opened == o.opened && attOn == o.attOn && attKept == o.attKept &&
               subj == o.subj && meta == o.meta && body == o.body && att == o.att;
    }
};
struct MenuRow
{
    std::string label;
    bool        bad = false;
    bool operator==(const MenuRow& o) const { return label == o.label && bad == o.bad; }
};

// A script dialog standing in the column: the classic floater and where it was last put (LLView's
// origin, y up). `armed`: it was put there on a frame it showed (an open may move it once).
struct Dialog
{
    LLHandle<LLFloater> floater;
    S32                 x = 0, y = 0;
    bool                armed = false;
};

// A script dialog shown as a card (task 14b): its notification, its object, where it is (in the column;
// floating: where the person put it, dp from the window's top left; waiting: in the list until the
// column has room), what is typed in its text box, its height before it is laid out.
struct DlgCard
{
    std::string id;
    LLUUID      object;
    bool        floating = false, waiting = false, measured = false;
    float       x = 0.f, y = 0.f, h = 0.f;
    unsigned    z = 0;
    std::string text;
};
struct Pos
{
    float x = 0.f, y = 0.f;
};
constexpr size_t kObjectsKept = 256; // objects whose last dialog place or drop place is remembered

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    // notes
    ssnote::Notes               notes;
    std::map<std::string, Line> lines; // a note's line, kept as it came (its notification may go at once)
    std::vector<NoteRow>        noteRows;
    // cards and the column
    ssnote::Cards                 cards;
    sscol::Column                 col;
    std::map<std::string, Dialog> dialogs; // classic dialogs, by the column's key
    unsigned                      dialogSerial = 0;
    std::map<std::string, DlgCard> sd;      // script dialog cards, by the column's key ("s" + notification id)
    std::map<LLUUID, std::string>  lastKey; // an object -> its last dialog card's key (the next takes its gap)
    std::map<LLUUID, Pos>          floatAt; // an object -> where the person put its dialog card
    std::string                    dragKey; // the dialog card whose grip is held
    ssnote::DialogDrag             drag;
    unsigned                       zSerial = 0; // the floating dialog cards' stacking (the last moved on top)
    // RmlUi keeps a data-for's elements by index and points them at whatever row is there now: rows keep
    // their places (floats, the list) while a dialog's text box has the keyboard (focusKey), and a click
    // acts only on the card its press went down on (pressKey).
    std::vector<std::string>       floatOrder; // the floating dialog cards, in the order they left the column
    std::vector<std::string>       listOrder;  // the list's rows, in the order they came to it
    std::vector<std::string>       waiting;    // dialog cards waiting for room, oldest first
    std::string                    focusKey, pressKey;
    // the notification the pressed card row showed at the press, and when (a click answers that one; a
    // double click answers once: final review B-M7); the more menu's, as it opened
    std::string                    pressId, menuId;
    F64                            pressAt = -1.0;
    ssnote::DoubleGuard            dbl;
    std::string                    notePress; // the note a press went down on (its link acts only on it, B-M5)
    // the person card opened from a card's sender: that card's key and the element it stands beside (it
    // follows the card by key and closes when the card leaves the column, B-M4)
    std::string                    personKey;
    const Rml::Element*            personAnchor = nullptr;
    ssnote::SweepGate              sweep; // the channel's kept toasts adopted when ready (B-I2, B-I3)
    std::set<std::string>          ownGone; // cards the person answered or dismissed: their places close at once
    std::vector<ColRow>            floatRows;
    std::vector<Action>            menuActs;   // the more menu's actions as it opened
    std::string                    gripTip, closeTip, submit, owned, ignore, keep, kept;
    std::set<std::string>          openNotice; // group notices opened in place (by notification)
    std::set<std::string>          keptAtt;    // their attachments kept here (no classic panel to ask)
    std::map<std::string, Cached> described; // by notification id (cards only; forgotten with them)
    std::vector<ColRow>           colRows;
    std::vector<ListRow>          listRows;
    std::vector<MenuRow>          menuRows;
    std::string                   more, moreTip, openKey, menuKey, dismissAllLabel;
    bool                          listOn = false, menuOn = false, canSweep = false;
    // placement
    int   topDp   = -1;
    float rightDp = -1.f, windowW = -1.f, windowH = -1.f, leftDp = 0.f;
    float bottomDp = 0.f, placedBottom = -1.f; // the bottom bar's strip (and the top bar at the bottom edge): the column keeps clear (B-M6)
    float density = 1.f;
    bool  queued = true;   // the notes or the cards changed: rows again
    bool  arrived = false; // a note or a card came: over the windows
    bool  changed = true;
    bool  wasHeld = false;
    F64   nextRefresh = 0, nextPrune = 0;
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
bool heldNow() { return SSCameraMode::active() || SLVideoStudio::active(); }

LLNotificationPtr find(const std::string& id) { return LLNotifications::instance().find(LLUUID(id)); }

std::vector<ssnote::Button> formButtons(const LLNotificationPtr& n)
{
    std::vector<ssnote::Button> out;
    LLNotificationFormPtr form = n ? n->getForm() : LLNotificationFormPtr();
    if (!form)
        return out;
    for (S32 i = 0, count = std::min(form->getNumElements(), 64); i < count; ++i)
    {
        const LLSD e = form->getElement(i);
        if (e["type"].asString() == "button" && e["name"].asString() != "!!llTextBox!!")
            out.push_back({ e["name"].asString(), e["text"].asString(), e["default"].asBoolean(), !e.has("enabled") || e["enabled"].asBoolean() });
    }
    return out;
}

// SLURLs and the registry's other links as their labels (names, places, items), one plain line.
std::string readable(const std::string& text)
{
    const size_t     scan = LLUrlRegistry::getUrlScanLength(text);
    std::string      rest = text.substr(0, scan), out;
    LLUrlSearchState state;
    LLUrlMatch       match;
    unsigned         count = 0;
    while (count++ < 100 && LLUrlRegistry::instance().findUrl(rest, match, &LLUrlRegistryNullCallback, false, false, &state))
    {
        const size_t first = match.getStart(), end = size_t(match.getEnd()) + 1;
        if (first > rest.size() || end <= first || end > rest.size())
            break;
        out += rest.substr(0, first) + match.getLabel();
        rest.erase(0, end);
        state.advance(end);
    }
    return ssnote::plain(out + rest + text.substr(scan));
}

LLUUID fromId(const LLNotificationPtr& n)
{
    const LLSD& p  = n->getPayload();
    LLUUID      id = p["from_id"].asUUID();
    return id.notNull() ? id : p["FROM_ID"].asUUID();
}

// A name as the native kit shows it (the shared display-name policy, ssnewui::newuiAvatarName; RLVa's
// @shownames: the anonym, as People does). `also`: the forms the message may carry it in, to cut it there.
std::string avatarName(const LLUUID& id, std::vector<std::string>* also = nullptr)
{
    LLAvatarName av;
    if (!LLAvatarNameCache::get(id, &av))
        return std::string();
    if (!RlvActions::canShowName(RlvActions::SNC_DEFAULT, id))
        return SSNewUIPerson::anonym(id); // (one anonym per person on every surface, final review B-M2)
    if (also)
        *also = ssnewui::newuiAvatarMessageForms(av);
    return ssnewui::newuiAvatarName(id);
}

// A person's name as shown: RLVa's @shownames gives the anonym, even for a name the message carries,
// resolved by id like every other surface's (final review B-M2: never a hash of the legacy name here).
std::string filtered(const std::string& name, const LLUUID& who)
{
    if (name.empty() || RlvActions::canShowName(RlvActions::SNC_DEFAULT, who))
        return name;
    return SSNewUIPerson::anonym(who);
}

Described describe(const LLNotificationPtr& n)
{
    Described   d;
    const LLSD& p = n->getPayload();
    if (n->getType() == "groupnotify")
    {
        // board 2: "<group> sent a notice", its subject on the caption line; Open first, then Dismiss
        d.group = p["group_id"].asUUID();
        LLGroupData data;
        d.name = gAgent.getGroupData(d.group, data) ? data.mName : filtered(p["sender_name"].asString(), p["sender_id"].asUUID());
        d.rest = LLTrans::getString("NewUINoticeSentNotice");
        d.cap  = ssnote::plain(p["subject"].asString());
        d.face = { { Action::Inspect, "", LLTrans::getString("NewUINoticeOpen") }, { Action::Dismiss, "", LLTrans::getString("NewUINoticeDismiss") } };
        // opened in place: what the classic notice shows (its subject, who sent it and when, as classic
        // writes the date, its text with its links, its attachment), then Group and Done
        d.subj = ssnote::plain(p["subject"].asString());
        std::string when = "[" + LLTrans::getString("TimeWeek") + "], [" + LLTrans::getString("TimeMonth") + "]/[" +
                           LLTrans::getString("TimeDay") + "]/[" + LLTrans::getString("TimeYear") + "] [" + LLTrans::getString("TimeHour") +
                           "]:[" + LLTrans::getString("TimeMin") + "] [" + LLTrans::getString("TimeTimezone") + "]";
        const LLDate date = n->getDate().notNull() ? n->getDate() : p["received_time"].asDate();
        LLSD         at;
        at["datetime"] = (S32)date.secondsSinceEpoch();
        LLStringUtil::format(when, at);
        const std::string from = filtered(LLCacheName::buildUsername(p["sender_name"].asString()), p["sender_id"].asUUID());
        d.meta = from.empty() ? when : from + " \u00b7 " + when;
        d.body = ssnewui::chatMarkup(p["message"].asString());
        if (p["inventory_offer"].isDefined())
            d.att = p["inventory_name"].asString();
        d.openFace = { { Action::Group, "", LLTrans::getString("NewUINoticeGroup") }, { Action::Done, "", LLTrans::getString("NewUINoticeDone") } };
        return d;
    }
    d.avatar = fromId(n);
    std::vector<std::string> names;
    if (d.avatar.notNull())
        d.name = avatarName(d.avatar, &names);
    if (d.name.empty() && d.avatar.notNull())
        d.name = filtered(readable(LLNotificationsUI::LLHandlerUtil::getSubstitutionName(n)), d.avatar);
    names.insert(names.begin(), d.name);
    d.rest = readable(n->getMessage());
    for (const std::string& name : names)
    {
        const std::string rest = ssnote::afterName(d.rest, name);
        if (rest != d.rest)
        {
            d.rest = rest;
            break;
        }
    }
    if (d.rest.find(d.name) == 0 && !d.name.empty())
        d.name.clear(); // (the message names it its own way: shown once, as written)
    // At most two of the form's buttons on the face, the form's default (or the likeliest) filled; a
    // Dismiss (as the notification well's close) when none lets it go; the rest behind the more button.
    const std::vector<ssnote::Button> buttons = formButtons(n);
    const ssnote::CardActions         acts    = ssnote::cardActions(buttons);
    for (int i : acts.face)
        d.face.push_back({ Action::Respond, buttons[size_t(i)].name, buttons[size_t(i)].text });
    if (acts.dismiss)
        d.face.push_back({ Action::Dismiss, "", LLTrans::getString("NewUINoticeDismiss") });
    for (int i : acts.more)
    {
        const std::string w = ssnote::lower(buttons[size_t(i)].name + " " + buttons[size_t(i)].text);
        d.more.push_back({ Action::Respond, buttons[size_t(i)].name, buttons[size_t(i)].text,
                           w.find("mute") != std::string::npos || w.find("block") != std::string::npos });
    }
    return d;
}

// What a card is drawn from, as one string: its message, its buttons' state, the sender's name as it
// resolves now (and RLVa's), the group's data.
std::string signature(const LLNotificationPtr& n)
{
    std::string sig = n->getMessage();
    sig += '\x1f';
    for (const ssnote::Button& b : formButtons(n))
        sig += b.enabled ? '1' : '0';
    const LLSD& p = n->getPayload();
    if (n->getType() == "groupnotify")
    {
        LLGroupData data;
        sig += gAgent.getGroupData(p["group_id"].asUUID(), data) ? 'g' : '-';
        sig += RlvActions::canShowName(RlvActions::SNC_DEFAULT, p["sender_id"].asUUID()) ? 'n' : 'a';
        LLAvatarName sender;
        sig += LLAvatarNameCache::get(p["sender_id"].asUUID(), &sender) ? 'r' : '-'; // (its anonym once the name is known)
        return sig;
    }
    const LLUUID who = fromId(n);
    LLAvatarName av;
    sig += who.notNull() && LLAvatarNameCache::get(who, &av) ? 'r' : '-';
    sig += who.notNull() && RlvActions::canShowName(RlvActions::SNC_DEFAULT, who) ? 'n' : 'a';
    return sig;
}

// describe(), from the cache while nothing it is drawn from changed.
const Described& described(State* s, const LLNotificationPtr& n)
{
    Cached&           c   = s->described[n->getID().asString()];
    const std::string sig = signature(n);
    if (c.sig != sig || c.sig.empty())
    {
        c.d   = describe(n);
        c.sig = sig;
    }
    return c.d;
}

// The actions a card shows now: an opened group notice's, else its face's.
const std::vector<Action>& faceOf(const State* s, const LLNotificationPtr& n, const Described& d)
{
    return !d.openFace.empty() && n && s->openNotice.count(n->getID().asString()) ? d.openFace : d.face;
}

std::vector<ActRow> actRows(const std::vector<Action>& face)
{
    std::vector<ActRow> out;
    for (size_t a = 0; a < face.size(); ++a) // (Dismiss is never filled; Done is, after Group)
        out.push_back({ face[a].label, face[a].type == Action::Done ||
                                           (a == 0 && face[a].type != Action::Dismiss && face[a].type != Action::Group) });
    return out;
}

// An opened group notice's attachment: Keep while it can be taken (the classic notice's panel asked, or
// here once), Kept once taken.
void attachmentState(const State* s, const std::string& id, bool& on, bool& kept)
{
    const auto live = LLToastGroupNotifyPanel::inlineState(LLUUID(id));
    if (live)
    {
        on   = live->attachment && !live->received && !live->closed;
        kept = live->received;
    }
    else
    {
        kept = s->keptAtt.count(id) > 0;
        on   = !kept;
    }
}

template <typename Row> void fillOpened(const State* s, const LLNotificationPtr& n, const Described& d, Row& r)
{
    r.opened = !d.openFace.empty() && s->openNotice.count(n->getID().asString()) > 0;
    if (!r.opened)
        return;
    r.subj = d.subj;
    r.meta = d.meta;
    r.body = d.body;
    r.att  = d.att;
    if (!d.att.empty())
        attachmentState(s, n->getID().asString(), r.attOn, r.attKept);
}

std::string countText(int count) { return count > 1 ? std::to_string(count) : std::string(); }

std::string dpText(float v)
{
    char b[32];
    std::snprintf(b, sizeof b, "%.1fdp", double(sscol::sane(v)));
    return b;
}

using LLNotificationsUI::LLScreenChannel;

LLScreenChannel* notificationChannel()
{
    return dynamic_cast<LLScreenChannel*>(
        LLNotificationsUI::LLChannelManager::getInstance()->findChannelByID(LLNotificationsUI::NOTIFICATION_CHANNEL_UUID));
}

// Where `n` goes (ssnote::routeOf): its type, name, buttons and an "always choose" switch.
ssnote::Route routeFor(const LLNotificationPtr& n)
{
    const std::vector<ssnote::Button> buttons = formButtons(n);
    LLNotificationFormPtr             form    = n->getForm();
    const bool                        ignore  = form && form->getIgnoreType() != LLNotificationForm::IGNORE_NO;
    return ssnote::routeOf(n->getType(), n->getName(), !buttons.empty(), ignore);
}

// `n` (a card-route notification) on a card: folded into its sender's waiting card or a new one; held in
// camera mode (rule 9.5). `backlog`: a stored one adopted at login, Do Not Disturb off or a host restart:
// it waits in the list, never on the face (in-game round 2).
void addCard(State* s, const LLNotificationPtr& n, bool backlog = false)
{
    s->cards.setHeld(heldNow());
    const bool   group = n->getType() == "groupnotify";
    const LLUUID from  = group ? n->getPayload()["group_id"].asUUID() : fromId(n);
    s->cards.add(n->getID().asString(), ssnote::foldSender(n->getType(), from.notNull() ? from.asString() : std::string()), n->getName(), group, backlog);
    s->queued = s->arrived = true;
}

// The cards can take the channel's kept toasts: in world, login complete (the startup toast gone, which
// the channel waits for before it shows or hands over a toast), Do Not Disturb off (the channel keeps
// every toast meanwhile, take() is not asked), the RmlUi host alive.
bool readyForCards()
{
    return inWorld() && !gAgent.isDoNotDisturb() && LLNotificationsUI::LLScreenChannel::getStartUpToastShown() && !SSNewUI::abandoned();
}

struct AnyToast : public LLNotificationsUI::LLScreenChannel::Matcher
{
    bool matches(const LLNotificationPtr) const override { return true; }
};

// The notification channel's kept toasts that are cards and on none yet (final review B-I2, B-I3): those
// stored while the new interface was away (stopped after a renderer failure, a GPU loss, UIRenderer off),
// under Do Not Disturb or before login completed. Oldest first; a classic toast showing for one hides
// (kept in the well, as one the cards take). Notes are stale by then and stay in the well.
bool adopt(State* s)
{
    auto* channel = dynamic_cast<LLNotificationsUI::LLScreenChannel*>(
        LLNotificationsUI::LLChannelManager::getInstance()->findChannelByID(LLNotificationsUI::NOTIFICATION_CHANNEL_UUID));
    if (!channel)
        return false;
    const std::list<const LLNotificationsUI::LLToast*> toasts = channel->findToasts(AnyToast());
    std::set<std::string>           seen;
    std::vector<LLUUID>             showing;
    bool                            any = false;
    for (const LLNotificationsUI::LLToast* t : toasts)
    {
        LLNotificationPtr n = t ? t->getNotification() : LLNotificationPtr();
        if (!n || !seen.insert(n->getID().asString()).second)
            continue;
        const std::string id = n->getID().asString();
        if (!ssnote::adoptable(routeFor(n), n->isActive(), ssnote::answered(formButtons(n)), s->cards.find(id) >= 0, s->cards.wasAnswered(id)))
            continue;
        addCard(s, n, true);
        any = true;
        if (t->getVisible())
            showing.push_back(n->getID());
    }
    for (const LLUUID& id : showing)
        channel->hideToast(id);
    return any;
}

// A popover of the new interface is open (the place list, the Menu or a classic menu in the kit, the person
// card): an arrival does not pull the notices over it (final review B-M3); they come to the front once it
// closes.
bool popoverOpen()
{
    return SSNewUIPlace::instance().isOpen() || SSNewUIMenus::instance().openPage() != SSNewUIMenus::Page::None ||
           SSNewUIPerson::instance().isOpen();
}

// The open place list's box (dp from the window's top left), or an empty one: the notes keep off it.
sscol::Box placeList(State* s)
{
    sscol::Box b;
    if (!s->context || s->density <= 0.f || !SSNewUIPlace::instance().isOpen())
        return b;
    for (int i = 0, n = s->context->GetNumDocuments(); i < n; ++i)
        if (Rml::ElementDocument* doc = s->context->GetDocument(i))
            if (Rml::Element* list = doc->GetElementById("placepop"); list && list->IsVisible(true))
            {
                b.x = list->GetAbsoluteLeft() / s->density;
                b.y = list->GetAbsoluteTop() / s->density;
                b.w = list->GetOffsetWidth() / s->density;
                b.h = list->GetOffsetHeight() / s->density;
                break;
            }
    return b;
}

// The bottom bar's strip, and the top bar's when it is at the bottom edge (as the person card keeps clear
// of them): the column's items clip above it (final review B-M6).
float bottomInsetDp()
{
    static LLCachedControl<bool> atBottom(gSavedSettings, "UINewBarAtBottom", false);
    constexpr float              kTopBarDp = 36.f; // the top bar (28 dp) and its 8 dp
    return float(SSNewUITools::instance().active() ? SSNewUITools::instance().bottomStripDp() : 0) + (atBottom() ? kTopBarDp : 0.f);
}

// The notification a card row showed when it was published (what the person saw at the press), "" none.
std::string shownId(const State* s, const std::string& key)
{
    for (const ColRow& r : s->colRows)
        if (r.key == key && r.kind == "card")
            return r.nid;
    for (const ListRow& r : s->listRows)
        if (r.key == key && !r.sd && !r.hole)
            return r.nid;
    return std::string();
}

// The person card opened from a card's sender follows that card by its key (RmlUi keeps a data-for's
// elements by index: after a gap above closes, its element shows another card) and closes when the card
// leaves the column (final review B-M4).
void followPerson(State* s)
{
    if (s->personKey.empty())
        return;
    SSNewUIPerson& person = SSNewUIPerson::instance();
    if (!person.cardFrom(s->personAnchor))
    {
        s->personKey.clear(); // closed, or opened elsewhere since
        s->personAnchor = nullptr;
        return;
    }
    if (!s->col.live(s->personKey))
    {
        person.close();
        s->personKey.clear();
        s->personAnchor = nullptr;
        return;
    }
    if (Rml::Element* now = s->doc ? s->doc->GetElementById("c-" + s->personKey) : nullptr; now && now != s->personAnchor)
    {
        person.reanchor(s->personAnchor, now);
        s->personAnchor = now;
    }
}

// A dialog card goes (answered, cancelled, replaced): its place in the column a gap that closes after
// the pause (rule 9.8); answered by the person (`own`) its place closes at once (in-game round 2); out of
// the column nothing stays.
void dropDialog(State* s, const std::string& key, bool own = false)
{
    const auto it = s->sd.find(key);
    if (it == s->sd.end())
        return;
    if (it->second.waiting)
        s->waiting.erase(std::remove(s->waiting.begin(), s->waiting.end(), key), s->waiting.end());
    else if (!it->second.floating)
        s->col.close(key, LLTimer::getTotalSeconds(), own);
    if (s->dragKey == key)
        s->dragKey.clear();
    // (a typing key stays: ssnewui.cpp finds its text box gone and gives the keyboard back)
    s->sd.erase(it);
    s->queued = true;
}

// The list's rows: the cards past three and the dialogs waiting for room.
int listCount(const State* s) { return s->cards.more() + int(s->waiting.size()); }
constexpr float kCardEstimate = 90.f; // a card's height until it is laid out (dp)

// A dialog's text box has the keyboard: the rows keep their places (RmlUi's elements are by index).
bool dialogTyping(const State* s) { return !s->focusKey.empty() && s->sd.count(s->focusKey); }

// A click acts only on the card its press went down on (a row's element may show another card by now).
bool pressedOn(const State* s, const std::string& key) { return !key.empty() && s->pressKey == key; }

// Dialog card `d` on top of the floats; they stay under the more menu and its scrim (ssnote::kMenuZ).
void bumpZ(State* s, DlgCard& d)
{
    d.z = ++s->zSerial;
    std::vector<DlgCard*> cards;
    std::vector<unsigned> z;
    for (auto& [key, c] : s->sd)
        if (c.floating || &c == &d)
        {
            cards.push_back(&c);
            z.push_back(c.z);
        }
    ssnote::restack(z, s->zSerial, ssnote::kFloatZMax);
    for (size_t i = 0; i < cards.size(); ++i)
        cards[i]->z = z[i];
}

// The cards whose notifications were answered, cancelled or expired elsewhere (the well, a re-posted
// offer with its buttons disabled): off, and never back as live cards. The dialog cards whose
// notifications went (answered on the card, cancelled, replaced by the object's newer one): gone.
bool prune(State* s)
{
    std::vector<std::string> gone;
    for (const ssnote::Card& c : s->cards.cards())
        for (const std::string& id : c.ids)
            if (LLNotificationPtr n = find(id); !n || !n->isActive() || ssnote::answered(formButtons(n)))
                gone.push_back(id);
    for (const std::string& id : gone)
        s->cards.answer(id);
    // the descriptions of notifications no longer on a card
    for (auto it = s->described.begin(); it != s->described.end();)
        it = s->cards.find(it->first) >= 0 ? std::next(it) : s->described.erase(it);
    std::vector<std::string> dialogs;
    for (const auto& [key, d] : s->sd)
        if (LLNotificationPtr n = find(d.id); !n || !n->isActive())
            dialogs.push_back(key);
    for (const std::string& key : dialogs)
        dropDialog(s, key);
    return !gone.empty() || !dialogs.empty();
}

// ---- script dialog cards (task 14b) ----

bool isScriptDialog(const LLNotificationPtr& n) { return n && (n->getName() == "ScriptDialog" || n->getName() == "ScriptDialogGroup"); }

// The form as it came: the notification's Block and Ignore, then the script's buttons (or llTextBox's).
std::vector<ssnote::FormElement> formElements(const LLNotificationPtr& n)
{
    std::vector<ssnote::FormElement> out;
    LLNotificationFormPtr form = n ? n->getForm() : LLNotificationFormPtr();
    if (!form)
        return out;
    for (S32 i = 0, count = std::min(form->getNumElements(), 64); i < count; ++i)
    {
        const LLSD e = form->getElement(i);
        out.push_back({ e["type"].asString(), e["name"].asString(), e["text"].asString(), e["index"].asInteger() });
    }
    return out;
}

// The pointer in dp from the window's top left.
bool pointerDp(State* s, float& x, float& y)
{
    if (!s->context || s->density <= 0.f)
        return false;
    S32 px = 0, py = 0;
    LLUI::getInstance()->getMousePositionScreen(&px, &py);
    x = float(px);
    y = float(s->context->GetDimensions().y) / s->density - float(py);
    return true;
}
float windowWDp(State* s) { return s->context && s->density > 0.f ? float(s->context->GetDimensions().x) / s->density : 0.f; }
float windowHDp(State* s) { return s->context && s->density > 0.f ? float(s->context->GetDimensions().y) / s->density : 0.f; }

// A dialog card as it shows (board 2): the object's name, its owner's line (RLVa's names), the
// script's message, its buttons three to a row from the bottom left (llDialog), or a text field.
ColRow dialogRow(State* s, const std::string& key, const DlgCard& c, const LLNotificationPtr& n)
{
    ColRow      r;
    const LLSD& p   = n->getPayload();
    const LLSD  sub = n->getSubstitutions();
    r.key     = key;
    r.eid     = (c.floating ? "f-" : "c-") + key;
    r.kind    = "sd";
    r.hasMore = true;
    r.name    = p["object_name"].asString();
    r.owner   = n->getName() == "ScriptDialogGroup" ? sub["GROUPNAME"].asString() : filtered(sub["NAME"].asString(), p["owner_id"].asUUID());
    r.rest    = r.owner.empty() ? std::string() : s->owned;
    r.msg     = ssnote::dialogText(sub["MESSAGE"].asString());
    const std::vector<ssnote::FormElement> el = formElements(n);
    const ssnote::DialogForm               f  = ssnote::dialogForm(el);
    r.box  = f.textBox;
    r.text = c.text;
    for (const std::array<int, 3>& row : ssnote::dialogGrid(f.buttons.size()))
    {
        GridRow g;
        for (int i : row)
            g.cells.push_back({ i >= 0 ? el[size_t(f.buttons[size_t(i)])].text : std::string(), i, i < 0 });
        r.grid.push_back(g);
    }
    return r;
}

// Its height before it is laid out (whether it fits the column).
float dialogEstimate(State* s, const LLNotificationPtr& n)
{
    const ColRow       r = dialogRow(s, std::string(), DlgCard(), n);
    ssnote::DialogShape d;
    d.owner   = !r.owner.empty();
    d.box     = r.box;
    d.message = r.msg;
    d.buttons = ssnote::dialogForm(formElements(n)).buttons.size();
    return ssnote::dialogHeight(d);
}

// A dialog waiting for room, as the list shows it: the object's icon and name, its owner's line; open,
// its message, its buttons or its text box, Ignore and more.
ListRow dialogListRow(State* s, const std::string& key, const DlgCard& c, const LLNotificationPtr& n)
{
    const ColRow r = dialogRow(s, key, c, n);
    ListRow      l;
    l.key     = key;
    l.eid     = "l-" + key;
    l.sd      = true;
    l.name    = r.name;
    l.rest    = r.owner.empty() ? std::string() : r.owner + r.rest;
    l.hasMore = true;
    l.msg     = r.msg;
    l.box     = r.box;
    l.text    = r.text;
    l.grid    = r.grid;
    return l;
}

bool onePerObject()
{
    static LLCachedControl<U32> limit(gSavedSettings, "ScriptDialogLimitations", 0);
    return U32(limit) == U32(LLScriptFloaterManager::SCRIPT_UNCONSTRAINED);
}

// The waiting dialogs come in while there is room, oldest first (nothing shown moves: each goes at the
// column's end, or into the gap its object's last dialog left, or where the person put that object's
// dialog). With one card per object (unconstrained dialogs), an object's next comes when its last goes.
void admitDialogs(State* s)
{
    for (int guard = 0; guard < 64 && !s->waiting.empty(); ++guard)
    {
        std::vector<std::string> shown;
        for (const auto& [key, d] : s->sd)
            if (!d.waiting)
                shown.push_back(d.object.asString());
        const bool one = onePerObject();
        // its object's own place first: the gap its last dialog left, or where the person put it
        bool placed = false;
        for (const std::string& key : s->waiting)
        {
            DlgCard& d = s->sd[key];
            if (one && std::find(shown.begin(), shown.end(), d.object.asString()) != shown.end())
                continue;
            if (const auto at = s->floatAt.find(d.object); at != s->floatAt.end())
            {
                d.floating = true;
                d.x        = at->second.x;
                d.y        = at->second.y;
                bumpZ(s, d);
                s->floatOrder.push_back(key);
                placed = true;
            }
            else if (const auto last = s->lastKey.find(d.object); last != s->lastKey.end() && last->second != key &&
                     s->col.refill(last->second, key, d.h))
                placed = true;
            if (placed)
            {
                d.waiting = false;
                s->lastKey[d.object] = key;
                s->waiting.erase(std::find(s->waiting.begin(), s->waiting.end(), key));
                break;
            }
        }
        if (placed)
            continue;
        // else the oldest that fits, at the column's end (the list row stays on the window)
        std::vector<ssnote::Pending> pending;
        for (const std::string& key : s->waiting)
            pending.push_back({ key, s->sd[key].object.asString(), s->sd[key].h });
        const float top       = float(std::max(0, s->topDp));
        const float bottom    = top + s->col.extent();
        const float emptyRoom = sscol::room(top, windowHDp(s), s->bottomDp); // (taller than this: it stays in the list)
        const int   next      = ssnote::nextDialog(pending, shown, one, sscol::room(bottom, windowHDp(s), s->bottomDp), emptyRoom);
        if (next < 0 || !sscol::fits(bottom, pending[size_t(next)].h, windowHDp(s), s->bottomDp))
            break;
        const std::string key = pending[size_t(next)].key;
        DlgCard&          d   = s->sd[key];
        s->col.add(key, sscol::Kind::Dialog, d.h);
        d.waiting            = false;
        s->lastKey[d.object] = key;
        s->waiting.erase(s->waiting.begin() + next);
    }
}

// Answers dialog card `key` once: the card goes first (gone whatever the answer sets off), then the
// notification answers as the classic panels do (callback_script_dialog: the reply on the script's
// channel, the object muted for Block, nothing for Ignore).
void answerDialog(State* s, const std::string& key, const ssnote::Reply& r)
{
    const auto it = s->sd.find(key);
    if (it == s->sd.end())
        return;
    const std::string id = it->second.id;
    dropDialog(s, key, true); // the person's own answer: its place closes at once
    LLNotificationPtr n = find(id);
    if (!n || !n->isActive())
        return;
    LLSD response = n->getResponseTemplate();
    if (!r.key.empty())
        response[r.key] = r.hasText ? LLSD(r.text) : LLSD(true);
    n->respond(response);
}

// What the dialog card's more button holds: Mute this object (the form's Block), Block owner (a person's
// object, not yet blocked), Report.
std::vector<Action> dialogMenu(State* s, const std::string& key)
{
    std::vector<Action> out;
    const auto          it = s->sd.find(key);
    LLNotificationPtr   n  = it != s->sd.end() ? find(it->second.id) : LLNotificationPtr();
    if (!n)
        return out;
    if (!ssnote::dialogForm(formElements(n)).mute.empty())
        out.push_back({ Action::MuteObject, "", LLTrans::getString("NewUIDialogMute"), true });
    const LLUUID owner = n->getPayload()["owner_id"].asUUID();
    if (n->getName() == "ScriptDialog" && owner.notNull() && owner != gAgent.getID() && !LLAvatarActions::isBlocked(owner) &&
        LLAvatarActions::canBlock(owner))
        out.push_back({ Action::BlockOwner, "", LLTrans::getString("NewUIDialogBlockOwner"), true });
    out.push_back({ Action::Report, "", LLTrans::getString("NewUIDialogReport") });
    return out;
}

void performDialog(State* s, const std::string& key, const Action& action)
{
    const auto it = s->sd.find(key);
    if (it == s->sd.end())
        return;
    LLNotificationPtr n = find(it->second.id);
    if (!n)
        return;
    const ssnote::DialogForm f = ssnote::dialogForm(formElements(n));
    switch (action.type)
    {
        case Action::MuteObject:
            answerDialog(s, key, ssnote::muteReply(f));
            break;
        case Action::BlockOwner:
        {
            const LLUUID owner = n->getPayload()["owner_id"].asUUID();
            if (owner.notNull() && !LLAvatarActions::isBlocked(owner))
                LLAvatarActions::toggleBlock(owner);
            answerDialog(s, key, ssnote::closeReply(f)); // (its owner blocked: the dialog ignored)
            break;
        }
        case Action::Report:
            LLFloaterReporter::showFromObject(it->second.object); // the dialog stays
            break;
        default:
            break;
    }
    s->queued = true;
}

// A button of a dialog card's grid (`i` the script's button), its close, its text box's Submit.
void dialogButton(const std::string& key, int i)
{
    State* s = gState;
    if (!s || !pressedOn(s, key))
        return;
    const auto it = s->sd.find(key);
    if (it == s->sd.end())
        return;
    if (LLNotificationPtr n = find(it->second.id))
    {
        const std::vector<ssnote::FormElement> el = formElements(n);
        const ssnote::Reply                    r  = ssnote::buttonReply(el, ssnote::dialogForm(el), i);
        if (!r.key.empty())
            answerDialog(s, key, r);
    }
    s->changed = true;
}
void dialogClose(const std::string& key)
{
    State* s = gState;
    if (!s || !pressedOn(s, key))
        return;
    const auto it = s->sd.find(key);
    if (it == s->sd.end())
        return;
    LLNotificationPtr n = find(it->second.id);
    answerDialog(s, key, ssnote::closeReply(ssnote::dialogForm(formElements(n))));
    s->changed = true;
}
void submitDialog(State* s, const std::string& key)
{
    const auto it = s->sd.find(key);
    if (it == s->sd.end())
        return;
    answerDialog(s, key, ssnote::textReply(it->second.text));
    s->changed = true;
}
void dialogSubmit(const std::string& key) // (Submit clicked; Enter: SSNewUINotices::submitField)
{
    State* s = gState;
    if (!s || !pressedOn(s, key))
        return;
    submitDialog(s, key);
}

// A press on a dialog card's grip: a drag may start (followDrag).
void grip(const std::string& key, Rml::Event& ev)
{
    State* s = gState;
    if (!s || !s->doc || ev.GetParameter<int>("button", 0) != 0)
        return;
    const auto it = s->sd.find(key);
    if (it == s->sd.end())
        return;
    Rml::Element* card = s->doc->GetElementById((it->second.floating ? "f-" : "c-") + key);
    float         x = 0.f, y = 0.f;
    if (!card || s->density <= 0.f || !pointerDp(s, x, y))
        return;
    s->drag.press(x, y, card->GetAbsoluteLeft() / s->density, card->GetAbsoluteTop() / s->density);
    s->dragKey   = key;
    bumpZ(s, it->second);
    s->queued    = true;
}

// Each frame while a grip is held: past the threshold the card leaves the column (a gap stays) and
// follows the pointer; let go, it stays where it was put, and the object's next dialog opens there.
void followDrag(State* s, F64 now)
{
    if (s->dragKey.empty())
        return;
    const auto it   = s->sd.find(s->dragKey);
    const bool down = gViewerWindow && gViewerWindow->getLeftMouseDown();
    float      x = 0.f, y = 0.f;
    // (let go, or the viewer lost the focus: alt-tab never leaves a card stuck to the pointer)
    if (it == s->sd.end() || it->second.waiting || !down || !gFocusMgr.getAppHasFocus() || !pointerDp(s, x, y))
    {
        s->dragKey.clear();
        return;
    }
    if (s->drag.move(x, y) && !it->second.floating)
    {
        it->second.x        = s->drag.cx;
        it->second.y        = s->drag.cy;
        it->second.floating = true;
        s->floatOrder.push_back(it->first);
        s->col.close(it->first, now); // its gap holds, then closes (rule 9.8)
        s->queued = true;
    }
    if (!s->drag.dragging)
        return;
    const ssnote::DialogDrag::Pos p = s->drag.at(windowWDp(s), windowHDp(s), sscol::kWidth, 0.f);
    if (std::fabs(p.x - it->second.x) > 0.01f || std::fabs(p.y - it->second.y) > 0.01f)
    {
        it->second.x = p.x;
        it->second.y = p.y;
        s->queued    = true;
    }
    if (s->floatAt.size() >= kObjectsKept && !s->floatAt.count(it->second.object))
        s->floatAt.erase(s->floatAt.begin());
    s->floatAt[it->second.object] = { p.x, p.y };
}

// The notes, with their opacity at `now` (each frame while one fades).
void publishNotes(State* s, F64 now)
{
    std::vector<NoteRow> rows;
    for (const ssnote::Note& n : s->notes.notes())
    {
        const auto it = s->lines.find(n.id);
        if (it == s->lines.end())
            continue;
        rows.push_back({ n.id, it->second.text, it->second.link, ssnote::alphaText(ssnote::Notes::alpha(n, now)) });
    }
    set(s, s->noteRows, rows, "notes");
}

void closeMenu(State* s)
{
    set(s, s->menuOn, false, "menuOn");
    s->menuKey.clear();
    s->menuActs.clear();
}

// The column in step with the cards that show (a newcomer at the end, a card gone a gap), then its
// rows, the list and "N more waiting".
void publishCards(State* s, F64 now)
{
    // What went meanwhile (cancelled, expired, answered elsewhere) leaves first: its card's place is a
    // gap, so nothing below moves (rule 9.8).
    prune(s);
    if (!s->cards.held()) // (held: the document is hidden; the column stays as it was)
    {
        std::set<std::string> want;
        for (int i : s->cards.shown())
            want.insert(s->cards.cards()[size_t(i)].key);
        std::vector<std::string> closing;
        for (const sscol::Item& it : s->col.items())
            if (!it.gap && it.kind == sscol::Kind::Card && !want.count(it.key))
                closing.push_back(it.key);
        for (const std::string& key : closing)
            s->col.close(key, now, s->ownGone.count(key) > 0); // the person's own: at once (in-game round 2)
        s->ownGone.clear();
        for (int i : s->cards.shown())
            s->col.add(s->cards.cards()[size_t(i)].key, sscol::Kind::Card, kCardEstimate); // (no-op when it stands there)
    }
    // The dialogs waiting for room come in while it lasts (the column's end, their object's place).
    admitDialogs(s);

    std::vector<ColRow> rows;
    for (const sscol::Item& it : s->col.items())
    {
        ColRow r;
        r.key = it.key;
        r.eid = "c-" + it.key;
        const auto sd = s->sd.find(it.key);
        if (it.gap)
        {
            r.kind = "gap";
            r.h    = dpText(sscol::Column::gapHeight(it));
        }
        else if (sd != s->sd.end())
        {
            if (LLNotificationPtr n = find(sd->second.id))
                r = dialogRow(s, it.key, sd->second, n);
            else
            {
                r.kind = "gap"; // (gone between prune and here: its place held, as a card's)
                r.h    = dpText(it.h + sscol::kGap);
            }
        }
        else if (it.kind == sscol::Kind::Dialog)
        {
            r.kind = "dlg";
            r.h    = dpText(it.h);
        }
        else
        {
            const int at = s->cards.byKey(it.key);
            LLNotificationPtr n = at >= 0 ? find(s->cards.cards()[size_t(at)].ids.back()) : LLNotificationPtr();
            if (!n)
            {
                // (gone between prune and here: its place held as a gap, never closed up at once)
                r.kind = "gap";
                r.h    = dpText(it.h + sscol::kGap);
                rows.push_back(r);
                continue;
            }
            const Described d = described(s, n);
            r.kind    = "card";
            r.name    = d.name;
            r.rest    = d.rest;
            r.cap     = d.cap;
            r.count   = countText(s->cards.cards()[size_t(at)].count());
            r.link    = d.avatar.notNull() || d.group.notNull();
            r.pid     = d.group.isNull() && d.avatar.notNull() ? d.avatar.asString() : std::string(); // (task 20)
            r.nid     = n->getID().asString();
            r.hasMore = !d.more.empty();
            r.acts    = actRows(faceOf(s, n, d));
            fillOpened(s, n, d, r);
        }
        rows.push_back(r);
    }
    set(s, s->colRows, rows, "col");

    // The dialog cards the person put elsewhere (#floats, over the column and its list), in the order
    // they left the column, stacked by z-index (the last moved on top), placed from the column's top
    // right, kept on the window. One that went keeps its row hidden while a text box has the keyboard.
    {
        const bool  hold = dialogTyping(s);
        const float w = windowWDp(s), h = windowHDp(s);
        const float colLeft = w - (s->rightDp >= 0.f ? s->rightDp : sscol::kRight) - sscol::kWidth;
        const float colTop  = float(std::max(0, s->topDp));
        std::vector<ColRow> floats;
        for (auto at = s->floatOrder.begin(); at != s->floatOrder.end();)
        {
            const auto        d = s->sd.find(*at);
            LLNotificationPtr n = d != s->sd.end() && d->second.floating ? find(d->second.id) : LLNotificationPtr();
            if (!n)
            {
                if (!hold)
                {
                    at = s->floatOrder.erase(at);
                    continue;
                }
                ColRow r;
                r.key  = *at;
                r.eid  = "h-" + *at;
                r.kind = "hole";
                floats.push_back(r);
                ++at;
                continue;
            }
            DlgCard& c = d->second;
            c.x        = std::max(0.f, std::min(c.x, w - sscol::kWidth));
            c.y        = std::max(0.f, std::min(c.y, h - ssnote::kDragKeep));
            ColRow r   = dialogRow(s, *at, c, n);
            r.floating = true;
            r.left     = dpText(c.x - colLeft);
            r.top      = dpText(c.y - colTop);
            r.z        = std::to_string(c.z);
            floats.push_back(r);
            ++at;
        }
        set(s, s->floatRows, floats, "floats");
    }

    // The list: the cards past three and the dialogs waiting for room, in the order they came to it;
    // one that left keeps its row hidden while a text box has the keyboard. (Rows are built while the
    // list is open only.)
    {
        const bool               hold = dialogTyping(s);
        std::vector<std::string> now;
        for (int i : s->cards.listed())
            now.push_back(s->cards.cards()[size_t(i)].key);
        now.insert(now.end(), s->waiting.begin(), s->waiting.end());
        for (const std::string& key : now)
            if (std::find(s->listOrder.begin(), s->listOrder.end(), key) == s->listOrder.end())
                s->listOrder.push_back(key);
        if (!hold)
            s->listOrder.erase(std::remove_if(s->listOrder.begin(), s->listOrder.end(),
                                              [&](const std::string& k) { return std::find(now.begin(), now.end(), k) == now.end(); }),
                               s->listOrder.end());
    }
    std::vector<ListRow>   list;
    bool                   openFound = false;
    const std::vector<int> listed    = s->cards.listed();
    for (const std::string& key : s->listOn ? s->listOrder : std::vector<std::string>())
    {
        ListRow r;
        if (const auto d = s->sd.find(key); d != s->sd.end() && d->second.waiting)
        {
            if (LLNotificationPtr n = find(d->second.id))
                r = dialogListRow(s, key, d->second, n);
        }
        else if (const int at = s->cards.byKey(key); at >= 0 && std::find(listed.begin(), listed.end(), at) != listed.end())
        {
            const ssnote::Card& c = s->cards.cards()[size_t(at)];
            if (LLNotificationPtr n = find(c.ids.back()))
            {
                const Described d = described(s, n);
                r.key     = c.key;
                r.eid     = "l-" + c.key;
                r.name    = d.name;
                r.rest    = d.rest;
                r.cap     = d.cap;
                r.count   = countText(c.count());
                r.group   = d.group.notNull();
                r.hasMore = !d.more.empty();
                r.acts    = actRows(faceOf(s, n, d));
                r.nid     = n->getID().asString();
                fillOpened(s, n, d, r);
            }
        }
        if (r.key.empty())
        {
            r.key  = key; // (left the list while a text box has the keyboard: its place held, hidden)
            r.eid  = "h-" + key;
            r.hole = true;
        }
        r.open = !r.hole && key == s->openKey;
        openFound |= r.open;
        list.push_back(r);
    }
    if (!openFound && s->listOn)
        s->openKey.clear();
    set(s, s->listRows, list, "rows");
    // the open list's last row, "Dismiss all", while a listed card has something it lets go
    bool sweep = false;
    for (int i : s->listOn ? listed : std::vector<int>())
    {
        for (const std::string& id : s->cards.cards()[size_t(i)].ids)
            if (LLNotificationPtr n = find(id); n && ssnote::sweepable(n->getType() == "groupnotify", formButtons(n)))
            {
                sweep = true;
                break;
            }
        if (sweep)
            break;
    }
    set(s, s->canSweep, sweep, "canSweep");
    std::string more;
    if (const int m = listCount(s); m > 0)
    {
        LLStringUtil::format_map_t args;
        args["[COUNT]"] = std::to_string(m);
        more            = LLTrans::getString("NewUINoticeMore", args);
    }
    set(s, s->more, more, "more");
    if (more.empty())
        set(s, s->listOn, false, "listOn");
    if (s->menuOn && s->cards.byKey(s->menuKey) < 0 && !s->sd.count(s->menuKey))
        closeMenu(s);
}

// Notification `id` let go as the card's Dismiss (as the notification well's close), off its card for good.
void dismissNote(State* s, const std::string& id, const LLNotificationPtr& note)
{
    if (note && note->isActive() && note->getType() == "groupnotify")
    {
        // as the notice's close: OK, and an attachment not taken is declined
        if (!LLToastGroupNotifyPanel::respondInline(LLUUID(id), false) && note->isActive())
            note->respond(note->getResponseTemplate());
    }
    LLScreenChannel* channel = notificationChannel();
    if (channel && channel->getToastByNotificationID(LLUUID(id)))
        channel->killToastByNotificationID(LLUUID(id)); // as the well's close
    // never left pending: what the well's close leaves open (a form logged to a conversation,
    // or one not kept in the well) is cancelled, as its toast ending
    if (note && note->isActive())
        LLNotifications::instance().cancel(note);
    s->cards.answer(id);
}

// Answers the card named `key` with `action`: the newest notification on it, the one it shows. What it
// answered leaves the card at once and is never taken back as live.
// `id`: the notification the card showed when it was pressed (B-M7); it must still be on the card.
void perform(State* s, const std::string& key, const Action& action, const std::string& id)
{
    const int at = s->cards.byKey(key);
    if (at < 0 || id.empty() || s->cards.find(id) != at)
        return;
    LLNotificationPtr note = find(id);
    switch (action.type)
    {
        case Action::Respond:
            if (note && note->isActive())
            {
                LLSD response         = note->getResponseTemplate();
                response[action.name] = true;
                note->respond(response); // as the classic toast's button (LLToastNotifyPanel::onClickButton)
            }
            s->cards.answer(id); // the card closes on any response (its handler may post it again)
            break;
        case Action::Inspect:
            // Open: the card shows the whole notice in place (it stays until Done or Dismiss)
            s->openNotice.insert(id);
            s->changed = true;
            return;
        case Action::Group:
            if (note)
                LLGroupActions::show(note->getPayload()["group_id"].asUUID());
            return; // (the card stays)
        case Action::Done:
        case Action::Dismiss:
            dismissNote(s, id, note);
            s->openNotice.erase(id);
            s->keptAtt.erase(id);
            break;
        case Action::MuteObject:
        case Action::BlockOwner:
        case Action::Report:
            break; // script dialogs' own actions: performed by the dialog path (performDialog), never on a card
    }
    if (s->cards.byKey(key) < 0)
        s->ownGone.insert(key); // the person's own: its place closes at once (in-game round 2)
    prune(s);
    s->queued = true;
}

// The list's "Dismiss all" (in-game round 2): every listed card's notifications that a plain Dismiss lets
// go (ssnote::sweepable: group notices, cards that ask no question) go as the card's Dismiss; anything
// with another answer, and the dialogs waiting for room, stay. No confirmation: nothing answered.
void dismissAll()
{
    State* s = gState;
    if (!s)
        return;
    closeMenu(s);
    std::vector<std::string> ids;
    for (int i : s->cards.listed())
        for (const std::string& id : s->cards.cards()[size_t(i)].ids)
            ids.push_back(id);
    for (const std::string& id : ids)
        if (LLNotificationPtr n = find(id); n && ssnote::sweepable(n->getType() == "groupnotify", formButtons(n)))
            dismissNote(s, id, n);
    prune(s);
    s->queued = true;
}

// A card's button: it answers the notification the card showed at the press (a folded card may show the
// next one by the click), once per double click (final review B-M7).
void act(const std::string& key, int i)
{
    State* s = gState;
    if (!s || !pressedOn(s, key))
        return;
    closeMenu(s);
    const int         at = s->cards.byKey(key);
    const std::string id = s->pressId;
    s->pressId.clear();
    if (at < 0 || id.empty() || s->cards.find(id) != at || !s->dbl.allow(key, s->pressAt))
        return;
    if (LLNotificationPtr n = find(id))
    {
        const Described            d    = described(s, n);
        const std::vector<Action>& face = faceOf(s, n, d);
        if (i >= 0 && i < int(face.size()))
        {
            const Action chosen = face[size_t(i)];
            s->dbl.acted(key, s->pressAt);
            perform(s, key, chosen, id);
        }
    }
    s->changed = true;
}

// An opened group notice's Keep: its attachment taken, as the classic notice's attachment link (the
// classic panel's when it lives, so its close no longer declines it; else the offer answered here).
void keepAttachment(const std::string& key)
{
    State* s = gState;
    if (!s || !pressedOn(s, key))
        return;
    const int at = s->cards.byKey(key);
    const std::string id = s->pressId;
    if (at < 0 || id.empty() || s->cards.find(id) != at)
        return;
    LLNotificationPtr n = find(id);
    if (!n || !n->isActive() || !n->getPayload()["inventory_offer"].isDefined())
        return;
    if (!LLToastGroupNotifyPanel::inlineState(LLUUID(id)))
    {
        if (s->keptAtt.insert(id).second)
            (new LLOfferInfo(n->getPayload()["inventory_offer"]))->forceResponse(IOR_SHOW); // (it deletes itself)
    }
    else
        LLToastGroupNotifyPanel::respondInline(LLUUID(id), true);
    s->changed = true;
}

// A link in an opened notice's text: the classic link action (SLurls, the web).
void noticeLink(Rml::Event& ev)
{
    for (Rml::Element* t = ev.GetTargetElement(); t; t = t->GetParentNode())
    {
        const Rml::String url = t->GetAttribute<Rml::String>("chat-url", "");
        if (!url.empty())
        {
            LLUrlAction::clickAction(url, false);
            return;
        }
    }
}

// The sender's name clicked: a group's profile, a person's card beside this card (task 20, rule 7.9).
void sender(const std::string& key, Rml::Event& ev)
{
    State* s = gState;
    if (!s || !pressedOn(s, key)) // (the card the press went down on: its element may show another by now)
        return;
    const int         at = s->cards.byKey(key);
    const std::string id = s->cards.find(s->pressId) == at && at >= 0 ? s->pressId : std::string();
    if (at < 0)
        return;
    if (LLNotificationPtr n = find(id.empty() ? s->cards.cards()[size_t(at)].ids.back() : id))
    {
        const Described d = described(s, n);
        if (d.group.notNull())
            LLGroupActions::show(d.group);
        else if (d.avatar.notNull())
        {
            Rml::Element* card = ev.GetCurrentElement();
            while (card && !card->IsClassSet("ncard"))
                card = card->GetParentNode();
            // level with it (RLVa: the card's own rules); where it cannot open, the classic profile
            if (!SSNewUIPerson::instance().openCard(d.avatar, card, card != nullptr, 0.f))
            {
                if (RlvActions::canShowName(RlvActions::SNC_DEFAULT, d.avatar))
                    LLAvatarActions::showProfile(d.avatar);
            }
            else
            {
                s->personKey    = card ? key : std::string(); // (followed by key, closed when the card goes: B-M4)
                s->personAnchor = card;
            }
        }
    }
}

// A card's more button: Mute, Block and Report in a menu under it.
void more(const std::string& key, Rml::Event& ev)
{
    State* s = gState;
    if (!s || !pressedOn(s, key))
        return;
    if (s->menuOn && s->menuKey == key)
    {
        closeMenu(s);
        return;
    }
    // The menu's actions as it opens: a pick acts on these (a list built again could have shifted).
    std::vector<Action> acts;
    if (s->sd.count(key))
        acts = dialogMenu(s, key); // a script dialog card: Mute this object, Block owner, Report
    else
    {
        const int         at = s->cards.byKey(key);
        LLNotificationPtr n  = at >= 0 ? find(s->cards.cards()[size_t(at)].ids.back()) : LLNotificationPtr();
        if (!n)
            return;
        acts = described(s, n).more;
    }
    if (acts.empty())
        return;
    std::vector<MenuRow> rows;
    for (const Action& a : acts)
        rows.push_back({ a.label, a.bad });
    s->menuActs = acts;
    s->menuId   = s->sd.count(key) ? std::string() : s->pressId; // (the notification the card showed at the press)
    set(s, s->menuRows, rows, "menu");
    set(s, s->menuOn, true, "menuOn");
    s->menuKey = key;
    Rml::Element* button = ev.GetCurrentElement();
    Rml::Element* menu   = s->doc ? s->doc->GetElementById("cmenu") : nullptr;
    if (button && menu && s->density > 0.f)
    {
        const float rootW = float(s->context->GetDimensions().x) / s->density;
        const float right = rootW - (button->GetAbsoluteLeft() + button->GetOffsetWidth()) / s->density;
        menu->SetProperty("right", dpText(std::max(4.f, right)));
        menu->SetProperty("top", dpText((button->GetAbsoluteTop() + button->GetOffsetHeight()) / s->density + 4.f));
    }
    s->doc->PullToFront();
    s->changed = true;
}

void menuPick(int i)
{
    State* s = gState;
    if (!s)
        return;
    const std::string         key  = s->menuKey;
    const std::vector<Action> acts = s->menuActs; // (as the menu opened)
    closeMenu(s);
    if (i < 0 || i >= int(acts.size()))
        return;
    if (s->sd.count(key))
        performDialog(s, key, acts[size_t(i)]);
    else if (s->cards.byKey(key) >= 0)
        perform(s, key, acts[size_t(i)], s->menuId);
    s->changed = true;
}

// A row of the list clicked: it opens in place (its caption and actions), or closes.
void pick(const std::string& key)
{
    State* s = gState;
    if (!s)
        return;
    closeMenu(s);
    s->openKey = s->openKey == key ? std::string() : key;
    s->queued  = true;
    s->changed = true;
}

// The script dialogs in the column: each follows its place; one closed or hidden leaves a gap, one the
// person dragged leaves the column and stays where it was put (rules 8.8, 9.7).
void followDialogs(State* s, F64 now)
{
    LLView* root = LLUI::getInstance()->getRootView();
    if (!root || s->density <= 0.f)
        return;
    const S32  rootW = root->getRect().getWidth(), rootH = root->getRect().getHeight();
    const bool down  = gViewerWindow && gViewerWindow->getLeftMouseDown();
    for (auto it = s->dialogs.begin(); it != s->dialogs.end();)
    {
        Dialog&    d = it->second;
        LLFloater* f = d.floater.get();
        if (!f || !f->getVisible() || f->isMinimized())
        {
            s->col.close(it->first, now);
            s->queued = true;
            it        = s->dialogs.erase(it);
            continue;
        }
        const LLRect r = f->getRect();
        if (d.armed && (r.mLeft != d.x || r.mBottom != d.y) && down)
        {
            s->col.close(it->first, now); // dragged away: it stays where it was put
            s->queued = true;
            it        = s->dialogs.erase(it);
            continue;
        }
        if (s->col.setHeight(it->first, float(r.getHeight())))
            s->queued = true;
        // its place as laid out last frame (none yet: where placeDialog put it)
        S32 top = rootH - r.mTop;
        if (Rml::Element* slot = s->doc->GetElementById("c-" + it->first))
            if (slot->GetOffsetHeight() > 0.f || r.getHeight() == 0)
                top = S32(slot->GetAbsoluteTop() / s->density + 0.5f);
        const S32 x = std::max(0, rootW - S32(s->rightDp + 0.5f) - r.getWidth());
        const S32 y = std::max(0, rootH - top - r.getHeight());
        if (r.mLeft != x || r.mBottom != y)
            f->setOrigin(x, y);
        d.x     = x;
        d.y     = y;
        d.armed = true;
        ++it;
    }
}

// The pointer over the column (its cards, the dialogs' places, the gaps, the list): nothing there moves.
bool pointerOverColumn(State* s)
{
    Rml::Element* col = s->doc ? s->doc->GetElementById("col") : nullptr;
    if (!col || s->density <= 0.f)
        return false;
    S32 x = 0, y = 0;
    LLUI::getInstance()->getMousePositionScreen(&x, &y);
    const float rootH = float(s->context->GetDimensions().y) / s->density;
    const float px = float(x), py = rootH - float(y);
    const float l = col->GetAbsoluteLeft() / s->density, t = col->GetAbsoluteTop() / s->density;
    const float w = col->GetOffsetWidth() / s->density, h = col->GetOffsetHeight() / s->density;
    return px >= l && px < l + w && py >= t && py < t + h;
}
} // namespace

SSNewUINotices& SSNewUINotices::instance()
{
    static SSNewUINotices sInstance;
    return sInstance;
}

bool SSNewUINotices::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context                  = context;
        s->moreTip                  = LLTrans::getString("NewUINoticeMoreTip");
        s->gripTip                  = LLTrans::getString("NewUIDialogGripTip");
        s->closeTip                 = LLTrans::getString("NewUIDialogCloseTip");
        s->submit                   = LLTrans::getString("NewUIDialogSubmit");
        s->owned                    = LLTrans::getString("NewUIDialogOwned");
        s->ignore                   = LLTrans::getString("NewUIDialogIgnore");
        s->keep                     = LLTrans::getString("NewUINoticeKeep");
        s->kept                     = LLTrans::getString("NewUINoticeKept");
        s->dismissAllLabel          = LLTrans::getString("NewUINoticeDismissAll");
        Rml::DataModelConstructor m = context->CreateDataModel("notices");
        if (!m)
            throw std::bad_alloc();
        if (auto r = m.RegisterStruct<NoteRow>())
        {
            r.RegisterMember("key", &NoteRow::key);
            r.RegisterMember("text", &NoteRow::text);
            r.RegisterMember("link", &NoteRow::link);
            r.RegisterMember("alpha", &NoteRow::alpha);
        }
        m.RegisterArray<std::vector<NoteRow>>();
        if (auto a = m.RegisterStruct<ActRow>())
        {
            a.RegisterMember("label", &ActRow::label);
            a.RegisterMember("accent", &ActRow::accent);
        }
        m.RegisterArray<std::vector<ActRow>>();
        if (auto g = m.RegisterStruct<GridCell>())
        {
            g.RegisterMember("label", &GridCell::label);
            g.RegisterMember("i", &GridCell::i);
            g.RegisterMember("none", &GridCell::none);
        }
        m.RegisterArray<std::vector<GridCell>>();
        if (auto g = m.RegisterStruct<GridRow>())
            g.RegisterMember("cells", &GridRow::cells);
        m.RegisterArray<std::vector<GridRow>>();
        if (auto c = m.RegisterStruct<ColRow>())
        {
            c.RegisterMember("key", &ColRow::key);
            c.RegisterMember("eid", &ColRow::eid);
            c.RegisterMember("owner", &ColRow::owner);
            c.RegisterMember("msg", &ColRow::msg);
            c.RegisterMember("text", &ColRow::text);
            c.RegisterMember("left", &ColRow::left);
            c.RegisterMember("top", &ColRow::top);
            c.RegisterMember("z", &ColRow::z);
            c.RegisterMember("box", &ColRow::box);
            c.RegisterMember("floating", &ColRow::floating);
            c.RegisterMember("grid", &ColRow::grid);
            c.RegisterMember("kind", &ColRow::kind);
            c.RegisterMember("h", &ColRow::h);
            c.RegisterMember("name", &ColRow::name);
            c.RegisterMember("rest", &ColRow::rest);
            c.RegisterMember("cap", &ColRow::cap);
            c.RegisterMember("opened", &ColRow::opened);
            c.RegisterMember("attOn", &ColRow::attOn);
            c.RegisterMember("attKept", &ColRow::attKept);
            c.RegisterMember("subj", &ColRow::subj);
            c.RegisterMember("meta", &ColRow::meta);
            c.RegisterMember("body", &ColRow::body);
            c.RegisterMember("att", &ColRow::att);
            c.RegisterMember("count", &ColRow::count);
            c.RegisterMember("link", &ColRow::link);
            c.RegisterMember("pid", &ColRow::pid);
            c.RegisterMember("hasMore", &ColRow::hasMore);
            c.RegisterMember("acts", &ColRow::acts);
        }
        m.RegisterArray<std::vector<ColRow>>();
        if (auto r = m.RegisterStruct<ListRow>())
        {
            r.RegisterMember("key", &ListRow::key);
            r.RegisterMember("name", &ListRow::name);
            r.RegisterMember("rest", &ListRow::rest);
            r.RegisterMember("cap", &ListRow::cap);
            r.RegisterMember("opened", &ListRow::opened);
            r.RegisterMember("attOn", &ListRow::attOn);
            r.RegisterMember("attKept", &ListRow::attKept);
            r.RegisterMember("subj", &ListRow::subj);
            r.RegisterMember("meta", &ListRow::meta);
            r.RegisterMember("body", &ListRow::body);
            r.RegisterMember("att", &ListRow::att);
            r.RegisterMember("count", &ListRow::count);
            r.RegisterMember("group", &ListRow::group);
            r.RegisterMember("open", &ListRow::open);
            r.RegisterMember("hasMore", &ListRow::hasMore);
            r.RegisterMember("acts", &ListRow::acts);
            r.RegisterMember("eid", &ListRow::eid);
            r.RegisterMember("sd", &ListRow::sd);
            r.RegisterMember("hole", &ListRow::hole);
            r.RegisterMember("box", &ListRow::box);
            r.RegisterMember("msg", &ListRow::msg);
            r.RegisterMember("text", &ListRow::text);
            r.RegisterMember("grid", &ListRow::grid);
        }
        m.RegisterArray<std::vector<ListRow>>();
        if (auto r = m.RegisterStruct<MenuRow>())
        {
            r.RegisterMember("label", &MenuRow::label);
            r.RegisterMember("bad", &MenuRow::bad);
        }
        m.RegisterArray<std::vector<MenuRow>>();
        m.Bind("notes", &s->noteRows);
        m.Bind("col", &s->colRows);
        m.Bind("floats", &s->floatRows);
        m.Bind("rows", &s->listRows);
        m.Bind("menu", &s->menuRows);
        m.Bind("more", &s->more);
        m.Bind("moreTip", &s->moreTip);
        m.Bind("gripTip", &s->gripTip);
        m.Bind("closeTip", &s->closeTip);
        m.Bind("submitLabel", &s->submit);
        m.Bind("keepLabel", &s->keep);
        m.Bind("keptLabel", &s->kept);
        m.Bind("ignoreLabel", &s->ignore);
        m.Bind("listOn", &s->listOn);
        m.Bind("canSweep", &s->canSweep);
        m.Bind("dismissAllLabel", &s->dismissAllLabel);
        m.Bind("menuOn", &s->menuOn);
        m.BindEventCallback("link", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                State* st = gState;
                                if (!st || a.empty() || st->notePress != a[0].Get<std::string>())
                                    return; // (only the note the press went down on: B-M5)
                                st->notePress.clear();
                                const auto it = st->lines.find(a[0].Get<std::string>());
                                if (it != st->lines.end() && it->second.onLink)
                                {
                                    const std::function<void()> run = it->second.onLink; // (it may end the note's line)
                                    run();
                                }
                            });
        m.BindEventCallback("act", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (a.size() >= 2) act(a[0].Get<std::string>(), a[1].Get<int>()); });
        m.BindEventCallback("sender", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& a)
                            { if (!a.empty()) sender(a[0].Get<std::string>(), ev); });
        m.BindEventCallback("keep", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) keepAttachment(a[0].Get<std::string>()); });
        m.BindEventCallback("noticeLink", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList&) { noticeLink(ev); });
        m.BindEventCallback("cardMore", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& a)
                            { if (!a.empty()) more(a[0].Get<std::string>(), ev); });
        m.BindEventCallback("menuPick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) menuPick(a[0].Get<int>()); });
        m.BindEventCallback("closeMenu", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState) closeMenu(gState); });
        m.BindEventCallback("pick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) pick(a[0].Get<std::string>()); });
        m.BindEventCallback("list", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { SSNewUINotices::instance().toggleList(); });
        m.BindEventCallback("dismissAll", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { dismissAll(); });
        // a script dialog card (task 14b)
        m.BindEventCallback("grip", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& a)
                            { if (!a.empty()) grip(a[0].Get<std::string>(), ev); });
        m.BindEventCallback("dlgAct", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (a.size() >= 2) dialogButton(a[0].Get<std::string>(), a[1].Get<int>()); });
        m.BindEventCallback("dlgClose", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) dialogClose(a[0].Get<std::string>()); });
        m.BindEventCallback("dlgSubmit", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) dialogSubmit(a[0].Get<std::string>()); });
        m.BindEventCallback("typed", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& a)
                            {
                                State* st = gState;
                                if (!st || a.empty())
                                    return;
                                const auto it = st->sd.find(a[0].Get<std::string>());
                                if (it == st->sd.end())
                                    return;
                                // held to what the reply carries while typing (what shows is what goes)
                                const std::string typed = ev.GetParameter<Rml::String>("value", "");
                                it->second.text         = ssnote::capText(typed);
                                if (it->second.text != typed)
                                    if (auto* field = dynamic_cast<Rml::ElementFormControl*>(ev.GetTargetElement()))
                                        field->SetValue(it->second.text);
                            });
        // the card a press went down on (a click acts only on it); a dialog's text box with the keyboard
        m.BindEventCallback("down", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (!gState || a.empty())
                                    return;
                                gState->pressKey = a[0].Get<std::string>();
                                gState->pressId  = shownId(gState, gState->pressKey); // (what the row showed: B-M7)
                                gState->pressAt  = LLTimer::getTotalSeconds();
                            });
        m.BindEventCallback("noteDown", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (gState && !a.empty()) gState->notePress = a[0].Get<std::string>(); });
        m.BindEventCallback("fieldFocus", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (gState && !a.empty()) gState->focusKey = a[0].Get<std::string>(); });
        m.BindEventCallback("fieldBlur", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (gState && !a.empty() && gState->focusKey == a[0].Get<std::string>())
                                {
                                    gState->focusKey.clear();
                                    gState->queued = true; // (the rows held for it may close up now)
                                }
                            });
        s->model = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        delete s;
        return false;
    }
    gState = s;
    s->doc = load(SSNewUIDocs::kNoticesRml, "newui-notices.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    // Always shown (its parts show only while something is there); camera mode hides it with the
    // rest of the interface (ssrmluihost.cpp suspend).
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    LL_INFOS("RmlUi") << "New interface: notes and cards ready" << LL_ENDL;
    return true;
}

bool SSNewUINotices::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    Rml::ElementDocument* fresh = load(SSNewUIDocs::kNoticesRml, "newui-notices.rml");
    if (!fresh)
        return false; // keep the old look rather than lose the notes and cards
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    if (!heldNow())
        s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    s->topDp   = -1; // placed again
    s->rightDp = -1.f;
    closeMenu(s);
    s->model.DirtyAllVariables();
    s->changed = true;
    return true;
}

void SSNewUINotices::stop()
{
    State* s = gState;
    if (!s)
        return;
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("notices");
    delete s;
    gState = nullptr; // the classic toasts show again (take() says no); the dialogs stay where they are
}

bool SSNewUINotices::active() const { return gState != nullptr; }

bool SSNewUINotices::ownsDocument(const Rml::ElementDocument* doc) const { return gState && doc && doc == gState->doc; }

bool SSNewUINotices::take(const LLNotificationPtr& notification)
{
    State* s = gState;
    if (!s || !notification || !inWorld() || SSNewUI::abandoned()) // (the RmlUi host failed: classic toasts)
        return false;
    const std::vector<ssnote::Button> buttons = formButtons(notification);
    const ssnote::Route               route   = routeFor(notification);
    if (route != ssnote::Route::Note && route != ssnote::Route::Card)
        return false; // requests (the maintainer's Conversations), alerts, hints, the stream: classic
    const std::string id = notification->getID().asString();
    // Answered or gone already (a changed notification put back by its handler, a re-posted offer with
    // its buttons disabled, one answered on its card): ours, nothing to show.
    if (!notification->isActive() || ssnote::answered(buttons) || s->cards.wasAnswered(id))
        return true;
    const bool held = heldNow();
    if (route == ssnote::Route::Card)
    {
        addCard(s, notification); // camera mode: held, counted there, shown after it (rule 9.5)
        return true;
    }
    s->notes.setHeld(held); // camera mode: held, kept in the well (what it says is stale after it)
    if (s->notes.add(id, LLTimer::getTotalSeconds()))
    {
        s->lines[id] = { readable(notification->getMessage()), std::string(), nullptr };
        s->queued = s->arrived = true;
    }
    return true;
}

void SSNewUINotices::note(const std::string& key, const std::string& text, const std::string& link, const std::function<void()>& onLink)
{
    State* s = gState;
    if (!s || text.empty() || !inWorld())
        return;
    s->notes.setHeld(heldNow());
    if (s->notes.add(key, LLTimer::getTotalSeconds()))
    {
        s->lines[key] = { text, onLink ? link : std::string(), onLink }; // (a link with nothing to do is no link)
        s->queued = s->arrived = true;
    }
}

int SSNewUINotices::bellCount()
{
    State* s = gState;
    if (!s)
        return 0;
    // (camera mode does not sync the interface: what was answered meanwhile leaves the count here)
    const F64 now = LLTimer::getTotalSeconds();
    if (now >= s->nextPrune)
    {
        s->nextPrune = now + kRefreshPeriod;
        if (prune(s))
            s->queued = true;
    }
    return ssnote::bellCount(s->cards);
}

void SSNewUINotices::toggleList()
{
    State* s = gState;
    if (!s)
        return;
    closeMenu(s);
    // With three or fewer every card shows and there is no list: the click brings the cards over the
    // windows (the tip says so, SSNewUIStatus).
    const bool on = !s->listOn && listCount(s) > 0;
    set(s, s->listOn, on, "listOn");
    if (!on)
        s->openKey.clear();
    s->queued = true;
    if (s->doc)
        s->doc->PullToFront();
    s->changed = true;
}

bool SSNewUINotices::listOpen() const { return gState && gState->listOn; }

bool SSNewUINotices::hasList() const { return gState && listCount(gState) > 0; }

void SSNewUINotices::closeMenus()
{
    State* s = gState;
    if (!s)
        return;
    closeMenu(s);
    set(s, s->listOn, false, "listOn");
    s->openKey.clear();
    s->queued = true;
}

bool SSNewUINotices::placeDialog(LLFloater* floater, int rootW, int rootH)
{
    State* s = gState;
    if (!s || !s->doc || !floater || heldNow() || s->density <= 0.f)
        return false;
    for (const auto& d : s->dialogs)
        if (d.second.floater.get() == floater)
            return true; // stands there already
    // The column's end as laid out last frame: below its last item, above the list (always its last row).
    float top = float(std::max(0, s->topDp));
    if (Rml::Element* end = s->doc->GetElementById("colend"); end && s->doc->IsVisible())
        if (const float at = end->GetAbsoluteTop() / s->density; at > top)
            top = at;
    const S32 w = floater->getRect().getWidth(), h = floater->getRect().getHeight();
    if (top + float(h) > float(rootH) - s->bottomDp - sscol::kEdge)
        return false; // no room below (the bottom bar's strip kept clear): cascaded by the caller
    const std::string key = "dlg" + std::to_string(++s->dialogSerial);
    if (!s->col.add(key, sscol::Kind::Dialog, float(h)))
        return false;
    const float right = s->rightDp >= 0.f ? s->rightDp : sscol::kRight;
    Dialog      d;
    d.floater = floater->getHandle();
    d.x       = std::max(0, rootW - S32(right + 0.5f) - w);
    d.y       = std::max(0, rootH - S32(top + 0.5f) - h);
    floater->setOrigin(d.x, d.y);
    s->dialogs[key] = d;
    s->queued = true;
    return true;
}

bool SSNewUINotices::holdsDialog(const LLFloater* floater) const
{
    if (!gState || !floater)
        return false;
    for (const auto& d : gState->dialogs)
        if (d.second.floater.get() == floater)
            return true;
    return false;
}

bool SSNewUINotices::takeRequest(const LLUUID& notificationId)
{
    State* s = gState;
    if (!s || !inWorld() || SSNewUI::abandoned()) // (the RmlUi host failed: the classic floater)
        return false;
    LLNotificationPtr n = LLNotifications::instance().find(notificationId);
    if (!n || isScriptDialog(n) || routeFor(n) != ssnote::Route::Card)
        return false;
    const std::string id = notificationId.asString();
    // answered or gone already (or answered on its card, posted again): nothing to show, and no floater
    if (!n->isActive() || ssnote::answered(formButtons(n)) || s->cards.wasAnswered(id))
        return true;
    addCard(s, n); // camera mode: held, counted there, shown after it (rule 9.5)
    return true;
}

bool SSNewUINotices::takesRequest(const LLNotificationPtr& notification) const
{
    return gState && notification && routeFor(notification) == ssnote::Route::Card;
}

bool SSNewUINotices::takeDialog(const LLUUID& notificationId)
{
    State* s = gState;
    if (!s || !s->doc || !inWorld() || SSNewUI::abandoned()) // (the RmlUi host failed: the classic floater)
        return false;
    LLNotificationPtr n = LLNotifications::instance().find(notificationId);
    if (!isScriptDialog(n) || !n->isActive())
        return false;
    const std::string key = "s" + notificationId.asString();
    if (s->sd.count(key))
        return true;
    DlgCard c;
    c.id      = notificationId.asString();
    c.object  = n->getPayload()["object_id"].asUUID();
    c.h       = dialogEstimate(s, n);
    c.waiting = true;
    // The object's last dialog, replaced just now (ScriptDialogLimitations cancelled it): it goes, and
    // its place (a gap while it holds, or where the person put it) is the newcomer's.
    if (const auto last = s->lastKey.find(c.object); last != s->lastKey.end())
        if (const auto was = s->sd.find(last->second); was != s->sd.end())
            if (LLNotificationPtr on = find(was->second.id); !on || !on->isActive())
                dropDialog(s, last->second);
    if (s->lastKey.size() >= kObjectsKept && !s->lastKey.count(c.object))
        s->lastKey.erase(s->lastKey.begin());
    s->sd[key] = c;
    s->waiting.push_back(key);
    // In while there is room (its object's place, else the column's end with the list row still on the
    // window); otherwise it waits in the list, a dialog row that opens in place.
    admitDialogs(s);
    s->queued = s->arrived = true;
    return true;
}

bool SSNewUINotices::gripHeld() const { return gState && !gState->dragKey.empty(); }

void SSNewUINotices::endDrag()
{
    if (gState)
        gState->dragKey.clear();
}

const std::string& SSNewUINotices::typingKey() const
{
    static const std::string none;
    return gState ? gState->focusKey : none;
}

void SSNewUINotices::clearTyping()
{
    if (gState)
    {
        gState->focusKey.clear();
        gState->queued = true;
    }
}

Rml::Element* SSNewUINotices::dialogField(const std::string& key) const
{
    State* s = gState;
    if (!s || !s->doc || key.empty() || !s->sd.count(key) || !s->doc->IsVisible())
        return nullptr; // (gone, or the cards hidden: camera mode)
    for (const char* prefix : { "c-", "f-", "l-" })
        if (Rml::Element* card = s->doc->GetElementById(prefix + key))
        {
            Rml::ElementList found;
            card->GetElementsByTagName(found, "textarea");
            if (!found.empty())
                return found.front();
        }
    return nullptr;
}

int SSNewUINotices::waitingCount()
{
    const int cards = bellCount(); // (prunes)
    return gState ? cards + int(gState->sd.size()) : cards;
}

bool SSNewUINotices::submitField(const Rml::Element* field)
{
    State* s = gState;
    if (!s || !field || field->GetOwnerDocument() != s->doc)
        return false;
    for (const Rml::Element* e = field; e && e != s->doc; e = e->GetParentNode())
    {
        const std::string& id = e->GetId();
        if (id.size() > 2 && (id.compare(0, 2, "c-") == 0 || id.compare(0, 2, "f-") == 0 || id.compare(0, 2, "l-") == 0))
        {
            const std::string key = id.substr(2);
            const auto        it  = s->sd.find(key);
            if (it == s->sd.end())
                return false;
            if (const auto* f = dynamic_cast<const Rml::ElementFormControl*>(field))
                it->second.text = ssnote::capText(f->GetValue()); // (as typed, to the last key)
            submitDialog(s, key);
            return true;
        }
    }
    return false;
}

bool SSNewUINotices::sync(int topDp, float rightDp, float density, float leftDp)
{
    State* s = gState;
    if (!s || !s->doc)
        return false;
    s->density      = density;
    const bool held = heldNow();
    s->notes.setHeld(held);
    s->cards.setHeld(held); // (take() may have held them while the interface was away)
    if (held != s->wasHeld)
    {
        s->wasHeld = held;
        if (held)
        {
            closeMenu(s);
            set(s, s->listOn, false, "listOn");
        }
        s->queued = true;
    }
    // Shown again after camera mode or a theme switch (the host shows what it hid; this heals a
    // document replaced meanwhile). Never while held.
    if (!held && !s->doc->IsVisible())
    {
        s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        s->changed = true;
    }
    // The channel's kept card toasts, each time the cards become ready for them: a start (the host retried,
    // the GPU came back, UIRenderer on again), login complete, Do Not Disturb off (B-I2, B-I3).
    if (s->sweep.due(readyForCards()) && adopt(s))
        s->queued = true;
    followPerson(s);
    s->bottomDp = bottomInsetDp();
    const F64 now = LLTimer::getTotalSeconds();
    if (s->notes.tick(now))
        s->queued = true;
    if (now >= s->nextRefresh)
    {
        s->nextRefresh = now + kRefreshPeriod;
        s->nextPrune   = now + kRefreshPeriod;
        prune(s);
        for (auto it = s->lines.begin(); it != s->lines.end();)
        {
            const bool shown = std::any_of(s->notes.notes().begin(), s->notes.notes().end(), [&](const ssnote::Note& n) { return n.id == it->first; });
            it               = shown ? std::next(it) : s->lines.erase(it);
        }
        s->queued = true; // names resolve, texts change: compared, pushed only when changed
    }
    // The cards' heights as laid out (a closed one's gap holds it), the dialog cards' too; a height that
    // changed makes or takes room (a waiting dialog may come in now).
    std::vector<std::string> firstLaid;
    if (density > 0.f)
        for (const sscol::Item& it : s->col.items())
            if (!it.gap && (it.kind == sscol::Kind::Card || s->sd.count(it.key)))
                if (Rml::Element* e = s->doc->GetElementById("c-" + it.key); e && e->GetOffsetHeight() > 0.f)
                {
                    if (s->col.setHeight(it.key, e->GetOffsetHeight() / density))
                        s->queued = true;
                    if (const auto d = s->sd.find(it.key); d != s->sd.end() && !d->second.measured)
                    {
                        d->second.measured = true;
                        d->second.h        = e->GetOffsetHeight() / density;
                        firstLaid.push_back(it.key);
                    }
                }
    // A dialog card laid out taller than its estimate (wide letters, other scripts) that no longer fits
    // with the list row on the window goes back to the list on its first layout, first in line, at its
    // measured height: its buttons are never clipped under the list.
    if (!s->cards.held())
        for (const std::string& key : firstLaid)
            if (float(std::max(0, s->topDp)) + s->col.extent() + sscol::kListRow > windowHDp(s) - s->bottomDp - sscol::kEdge && s->col.withdraw(key))
            {
                DlgCard& d = s->sd[key];
                d.waiting  = true;
                s->waiting.insert(s->waiting.begin(), key);
                s->queued = true;
            }
    followDialogs(s, now);
    followDrag(s, now);
    // (the gaps hold while the pointer is over the column, and while a dialog's text box has the
    // keyboard: closing one would move the rows under it)
    if (s->col.tick(now, pointerOverColumn(s) || dialogTyping(s)))
        s->queued = true;
    if (s->queued)
    {
        publishCards(s, now);
        publishNotes(s, now);
        s->queued = false;
    }
    else if (s->notes.fading(now))
        publishNotes(s, now); // a fading note: its opacity each frame
    // (an open popover stays over them: the place list, the Menu, the person card; they come forward once it
    // closes, B-M3)
    if (s->arrived && !held && !popoverOpen())
    {
        s->arrived = false;
        s->doc->PullToFront(); // over the windows; never focused
        s->changed = true;
    }
    const float windowW = density > 0.f ? float(s->context->GetDimensions().x) / density : 0.f;
    const float windowH = density > 0.f ? float(s->context->GetDimensions().y) / density : 0.f;
    // A panel docked or undocked at the right edge moves the column; while the pointer is on it the
    // column keeps still (rule 9.8) and moves once the pointer has left.
    if (s->rightDp >= 0.f && std::fabs(rightDp - s->rightDp) > 0.01f && std::fabs(windowW - s->windowW) <= 0.5f && pointerOverColumn(s))
        rightDp = s->rightDp;
    // The notes keep off the open place list under the left pill (B-M3), as off panels docked at the left.
    leftDp = sscol::clearOf(leftDp, placeList(s), float(topDp));
    if (topDp != s->topDp || std::fabs(rightDp - s->rightDp) > 0.01f || std::fabs(windowW - s->windowW) > 0.5f ||
        std::fabs(windowH - s->windowH) > 0.5f || std::fabs(leftDp - s->leftDp) > 0.5f || std::fabs(s->bottomDp - s->placedBottom) > 0.5f)
    {
        s->placedBottom = s->bottomDp;
        s->leftDp  = leftDp;
        s->topDp   = topDp;
        s->rightDp = rightDp;
        s->windowW = windowW;
        s->windowH = windowH;
        s->queued  = true; // (the floating dialog cards are placed from the column)
        if (Rml::Element* e = s->doc->GetElementById("notes"))
        {
            // level with the column and never under it: centred while that leaves room, else left of it
            const sscol::NoteSpan span = sscol::noteSpan(windowW, rightDp, leftDp);
            e->SetProperty("top", std::to_string(topDp) + "dp");
            e->SetProperty("left", dpText(span.left));
            e->SetProperty("right", dpText(span.right));
        }
        if (Rml::Element* e = s->doc->GetElementById("col"))
        {
            e->SetProperty("top", std::to_string(topDp) + "dp");
            e->SetProperty("right", dpText(rightDp));
            // the column's items clip at the window (#citems), never its list row
            e->SetProperty("max-height", dpText(sscol::maxHeight(windowH, float(topDp), s->bottomDp))); // (above the bottom bar: B-M6)
        }
        if (Rml::Element* e = s->doc->GetElementById("floats"))
        {
            e->SetProperty("top", std::to_string(topDp) + "dp");
            e->SetProperty("right", dpText(rightDp));
        }
        s->changed = true;
    }
    const bool changed = s->changed;
    s->changed         = false;
    return changed;
}
