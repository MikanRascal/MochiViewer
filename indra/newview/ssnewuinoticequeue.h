// #703 The new interface's notifications, the part that is pure and host-tested (decision 4, rules
// 9.2, 9.3, 9.5 and 2.6, board 2; scripts/check/test_newui_notes.cpp and test_newui_cards.cpp, the
// newui-notes and newui-cards checks). The controller is ssnewuinotices.h.
//
// Notifications are sorted by type (notifications.xml), not by hand (decision 4):
//   - alertmodal and alert: Classic, centred dialogs (confirmations of your own click, failures);
//   - a request from a person (a friendship, teleport or inventory offer, a group invitation, a call):
//     Request, the maintainer's Conversations (decision 6.11), never ours. Every "offer" is one; the
//     "notify" ones are named (kRequest, held to notifications.xml by the newui-cards check);
//   - a request from no particular person, an object or its script (a permission question, its
//     inventory offer, a page it would open: kObjectRequest): Card, with its answers (the owner's
//     ruling: never a line in the chat);
//   - a notice with buttons (a group notice, an event reminder, an upload done): Card, top right;
//   - notifytip and a notify without buttons: Note, top centre;
//   - who came online or went offline: Stream, one line in nearby chat and never a note (rule 9.2).
// Script dialogs (llDialog and its kin) keep their own path (the classic dialog in the card column);
// hints never reach this.
//
// Cards: at most three show, the oldest first, and a newcomer never moves what shows (rule 9.8): it
// waits in the list at the column's end ("2 more waiting") until one shown closes. The same sender and
// kind fold into one card with a count, in its place (rule 9.3; group notices never fold). The bell
// counts every card waiting, shown, listed or held, and nothing else (never a note, a script dialog
// or a request). Camera mode holds them: none shows, the count does (rule 9.5). An answered card
// stays gone, even when its handler posts it again. A card's actions are its form's buttons in order
// of likelihood; Block, Mute and Report go behind its more button (rule 8.4).
// Notes: at most two at once (a third pushes the oldest out), each 6 s, fading in its last 0.4 s;
// never counted on the bell; held while camera mode shows its own note (what they say is stale
// after it). A note carries at most one link to what it reports, never an answer.
// Ids are the notifications' ids as text (or a made-up one for a confirmation); times are seconds.
// Standard headers only.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace ssnote
{
constexpr int    kMaxNotes     = 2;   // notes at once
constexpr double kNoteSeconds  = 6.0; // a note's life
constexpr double kNoteFade     = 0.4; // its last part, fading out
constexpr int    kMaxCards     = 3;   // cards shown at once; the rest wait in the list
constexpr size_t kAnsweredKept = 256; // answered notifications remembered (never taken back as live)

enum class Route
{
    Classic, // not ours: a classic dialog, toast or floater
    Request, // the Chat panel's Requests row (the maintainer's)
    Card,    // top right, under the bar
    Note,    // top centre, fades after 6 s
    Stream   // a line in the nearby stream
};

namespace detail
{
// Finite by its bits: a NaN or infinity compares unreliably under /fp:fast.
inline bool finite(double d)
{
    std::uint64_t b;
    std::memcpy(&b, &d, sizeof b);
    return ((b >> 52) & 0x7FF) != 0x7FF;
}
inline bool finite(float f)
{
    std::uint32_t b;
    std::memcpy(&b, &f, sizeof b);
    return ((b >> 23) & 0xFF) != 0xFF;
}
inline bool oneOf(const std::string& s, const char* const* list, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        if (s == list[i])
            return true;
    return false;
}
} // namespace detail

// Where a notification goes. `type` its type (notifications.xml), `name` its name, `hasButtons`
// its form has buttons, `hasIgnore` its form has its own switch ("always choose this for this land"):
// a card does not show that switch, so such a notice stays classic.
inline Route routeOf(const std::string& type, const std::string& name, bool hasButtons, bool hasIgnore = false)
{
    static const char* const kStream[] = { "FriendOnlineOffline" };
    // A person's requests that are "notify" in notifications.xml (every "offer" is one by its type):
    // friendship and calling card offers, calls and conference invitations, a pose request.
    static const char* const kRequest[] = { "OfferFriendshipNoMessage", "OfferCallingCard", "VoiceInviteP2P", "VoiceInviteGroup",
                                            "VoiceInviteAdHoc", "InviteAdHoc", "SLPoseStudioRequestFrom" };
    // An object's or a script's requests: its permission questions, a page it would open, its inventory
    // offer (an "offer" by type, a card by name). The script floater manager shows the last three kinds
    // (llscriptfloater.cpp), which hands them to the cards (SSNewUINotices::takeRequest).
    static const char* const kObjectRequest[] = { "ScriptQuestion", "ScriptQuestionCaution", "ScriptQuestionExperience",
                                                  "LoadWebPage", "ObjectGiveItem", "OwnObjectGiveItem" };
    // Script dialogs: the classic dialog in the card column (llscriptfloater.cpp), never a card.
    static const char* const kDialog[] = { "ScriptDialog", "ScriptDialogGroup" };
    if (detail::oneOf(name, kStream, 1))
        return Route::Stream;
    if (detail::oneOf(name, kObjectRequest, sizeof(kObjectRequest) / sizeof(kObjectRequest[0])))
        return hasIgnore ? Route::Classic : Route::Card;
    if (type == "offer" || detail::oneOf(name, kRequest, sizeof(kRequest) / sizeof(kRequest[0])))
        return Route::Request;
    if (detail::oneOf(name, kDialog, 2))
        return Route::Classic;
    if (type == "groupnotify")
        return Route::Card;
    if (type == "notify")
        return !hasButtons ? Route::Note : hasIgnore ? Route::Classic : Route::Card;
    if (type == "notifytip")
        return hasButtons ? Route::Classic : Route::Note; // a tip with buttons asks something: not ours to answer
    return Route::Classic;                                // alertmodal, alert, notifytoast, hint, browser, ...
}

struct Note
{
    std::string id;
    double      since = 0.0;
};

class Notes
{
public:
    // A note at `now`. False while held (not shown), for an empty id, or when `id` shows already.
    bool add(const std::string& id, double now)
    {
        if (mHeld || id.empty())
            return false;
        for (const Note& n : mNotes)
            if (n.id == id)
                return false;
        mNotes.push_back({ id, now });
        while (int(mNotes.size()) > kMaxNotes)
            mNotes.erase(mNotes.begin());
        return true;
    }
    // Note `id` gone (its notification answered anywhere). True when it was showing.
    bool remove(const std::string& id)
    {
        for (size_t i = 0; i < mNotes.size(); ++i)
            if (mNotes[i].id == id)
            {
                mNotes.erase(mNotes.begin() + i);
                return true;
            }
        return false;
    }
    // Notes past their time leave. True when one did. A clock gone backwards or garbage keeps them.
    bool tick(double now)
    {
        if (!detail::finite(now))
            return false;
        const size_t before = mNotes.size();
        mNotes.erase(std::remove_if(mNotes.begin(), mNotes.end(), [now](const Note& n) { return now - n.since >= kNoteSeconds; }),
                     mNotes.end());
        return mNotes.size() != before;
    }
    // A note's opacity at `now`: 1, then down to 0 over its last kNoteFade seconds.
    static float alpha(const Note& n, double now)
    {
        if (!detail::finite(now) || !detail::finite(n.since))
            return 1.f;
        const double left = kNoteSeconds - (now - n.since);
        if (left >= kNoteFade)
            return 1.f; // (also a clock gone backwards)
        return left <= 0.0 ? 0.f : float(left / kNoteFade);
    }
    bool fading(double now) const
    {
        for (const Note& n : mNotes)
            if (alpha(n, now) < 1.f)
                return true;
        return false;
    }
    // Camera mode (or Video Studio) shows: no note shows, those showing are dropped.
    void setHeld(bool held)
    {
        mHeld = held;
        if (held)
            mNotes.clear();
    }
    bool                     held() const { return mHeld; }
    const std::vector<Note>& notes() const { return mNotes; } // oldest first, the top one

private:
    std::vector<Note> mNotes;
    bool              mHeld = false;
};

// ---- cards ----

// What a card folds by: its sender, except group notices (each notice its own card, so Dismiss never
// drops one unseen). "" never folds.
inline std::string foldSender(const std::string& type, const std::string& sender) { return type == "groupnotify" ? std::string() : sender; }

struct Card
{
    std::string              key;          // its first notification: names the card for as long as it waits
    std::string              sender, kind; // what folds: the same sender and kind ("" sender: never)
    std::vector<std::string> ids;          // the notifications on it, oldest first; it shows the newest
    bool                     backlog = false; // adopted at login / DND off / a restart: listed, never on the face
    int count() const { return int(ids.size()); }
};

class Cards
{
public:
    // A card for notification `id` from `sender` of `kind` (`groupNotice`: never folds). True for a new
    // card; false when it folded into a waiting card (which stays where it is), waits already, was
    // answered on its card, or has no id. `backlog`: a stored notice adopted at login, on Do Not Disturb
    // off or a host restart: it waits in the list, never on the face (in-game round 2: the column shows
    // only what arrives live); a live one folding into a backlog card brings it to the face.
    bool add(const std::string& id, const std::string& sender, const std::string& kind, bool groupNotice = false, bool backlog = false)
    {
        if (id.empty() || find(id) >= 0 || wasAnswered(id))
            return false;
        const std::string folds = groupNotice ? std::string() : sender;
        if (!folds.empty())
            for (Card& c : mCards)
                if (c.sender == folds && c.kind == kind)
                {
                    c.ids.push_back(id);
                    c.backlog = c.backlog && backlog;
                    return false;
                }
        mCards.push_back({ id, folds, kind, { id }, backlog });
        return true;
    }
    // Notification `id` gone (answered, dismissed, cancelled or expired anywhere): off its card, and
    // the card goes with its last. True when it was on one.
    bool remove(const std::string& id)
    {
        for (size_t i = 0; i < mCards.size(); ++i)
        {
            std::vector<std::string>& ids = mCards[i].ids;
            const auto                it  = std::find(ids.begin(), ids.end(), id);
            if (it == ids.end())
                continue;
            ids.erase(it);
            if (ids.empty())
                mCards.erase(mCards.begin() + i);
            return true;
        }
        return false;
    }
    // Notification `id` answered on its card: off it, and never taken back as a card (a handler may
    // post it again, active). True when it was on a card.
    bool answer(const std::string& id)
    {
        if (!remove(id))
            return false;
        mAnswered.push_back(id);
        if (mAnswered.size() > kAnsweredKept)
            mAnswered.erase(mAnswered.begin());
        return true;
    }
    bool   wasAnswered(const std::string& id) const { return std::find(mAnswered.begin(), mAnswered.end(), id) != mAnswered.end(); }
    size_t answeredKept() const { return mAnswered.size(); }
    // Camera mode or Video Studio: none shows, they keep arriving and counting (rule 9.5).
    void setHeld(bool held) { mHeld = held; }
    bool held() const { return mHeld; }
    // The cards that show, indexes into cards(): the oldest kMaxCards that arrived live, none while held.
    std::vector<int> shown() const
    {
        std::vector<int> out;
        for (int i = 0; !mHeld && i < int(mCards.size()) && int(out.size()) < kMaxCards; ++i)
            if (!mCards[size_t(i)].backlog)
                out.push_back(i);
        return out;
    }
    // The rest, oldest first: the list at the column's end.
    std::vector<int> listed() const
    {
        std::vector<int> out;
        if (mHeld)
            return out;
        const std::vector<int> face = shown();
        for (int i = 0; i < int(mCards.size()); ++i)
            if (std::find(face.begin(), face.end(), i) == face.end())
                out.push_back(i);
        return out;
    }
    int more() const { return int(listed().size()); } // "N more waiting"
    int waiting() const { return int(mCards.size()); } // every card, shown, listed or held
    // The card holding notification `id`, or the card named `key`; -1 when none.
    int find(const std::string& id) const
    {
        for (size_t i = 0; i < mCards.size(); ++i)
            if (std::find(mCards[i].ids.begin(), mCards[i].ids.end(), id) != mCards[i].ids.end())
                return int(i);
        return -1;
    }
    int byKey(const std::string& key) const
    {
        for (size_t i = 0; i < mCards.size(); ++i)
            if (mCards[i].key == key)
                return int(i);
        return -1;
    }
    const std::vector<Card>& cards() const { return mCards; } // oldest first

private:
    std::vector<Card>        mCards;
    std::vector<std::string> mAnswered; // oldest first, at most kAnsweredKept
    bool                     mHeld = false;
};

// The bell's number: the cards waiting top right, shown, listed or held (decision 4). Nothing else:
// never a note, a script dialog, a request or the classic well.
inline int bellCount(const Cards& cards) { return cards.waiting(); }

// A toast the classic notification channel keeps (stored in its well, or shown while the new interface
// was away) becomes a card when the cards adopt it (final review B-I2, B-I3): it routes as a card, is
// still active and not answered (its buttons not all disabled), is on no card yet and was never answered
// on one. Notes are never adopted: what they said is stale by then.
inline bool adoptable(Route route, bool active, bool answeredForm, bool onCard, bool answeredOnCard)
{
    return route == Route::Card && active && !answeredForm && !onCard && !answeredOnCard;
}

// When the cards sweep the channel's kept toasts: each time they become ready for them (`ready`: in world,
// the startup toast gone, Do Not Disturb off, the host alive), once. A fresh gate (a start: the host
// retried, the GPU came back, UIRenderer on again) sweeps at the first ready frame. Arrivals while ready
// come through take().
struct SweepGate
{
    bool was = false;
    bool due(bool ready)
    {
        const bool now = ready && !was;
        was            = ready;
        return now;
    }
};

// A double click on a card's button answers one notification (final review B-M7): a press on the same
// card within the double-click time of the press that acted is that double click's second press.
// Deliberate clicks further apart act each time; a garbage or backwards clock never blocks a click.
struct DoubleGuard
{
    static constexpr double kWithin = 0.5; // s: RmlUi's double-click time
    std::string             key;
    double                  at = -1e9;
    void acted(const std::string& card, double pressAt)
    {
        key = card;
        at  = detail::finite(pressAt) ? pressAt : -1e9;
    }
    bool allow(const std::string& card, double pressAt) const
    {
        return !(detail::finite(pressAt) && card == key && pressAt >= at && pressAt - at < kWithin);
    }
};

// A form's button: its name (the response key), its text, the form's default, enabled.
struct Button
{
    std::string name, text;
    bool        isDefault = false;
    bool        enabled   = true; // (a teleport offer's handler disables its buttons once answered)
};

// A form whose every button is disabled: answered already, not a live card.
inline bool answered(const std::vector<Button>& buttons)
{
    if (buttons.empty())
        return false;
    for (const Button& b : buttons)
        if (b.enabled)
            return false;
    return true;
}

inline std::string lower(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return s;
}

// Block, Report and Mute (by name or by their words): never on a card's face (rule 8.4).
inline bool harmful(const Button& b)
{
    const std::string n = lower(b.name), t = lower(b.text);
    for (const char* w : { "mute", "block", "report" })
        if (n.find(w) != std::string::npos || t.find(w) != std::string::npos)
            return true;
    return false;
}

// Indexes into the buttons: on the card's face, in order; behind its more button.
struct Actions
{
    std::vector<int> face, more;
};

// Order of likelihood: the form's default first (the form knows its own likeliest answer: "Don't play"
// stays the accent over "Play"), else the likeliest word (Accept, Keep, Yes, Teleport, Join, Grant, OK,
// Open, Show, Download, Details), then the others in the form's order; the harmful ones behind the more button.
inline Actions orderActions(const std::vector<Button>& buttons)
{
    static const char* const kLikely[] = { "accept", "keep", "yes", "teleport", "join", "grant", "ok", "open", "show", "download", "details" };
    Actions a;
    int     first = -1;
    for (size_t i = 0; i < buttons.size() && first < 0; ++i)
        if (!harmful(buttons[i]) && buttons[i].isDefault)
            first = int(i);
    for (const char* w : kLikely)
    {
        for (size_t i = 0; i < buttons.size() && first < 0; ++i)
            if (!harmful(buttons[i]) && lower(buttons[i].name) == w)
                first = int(i);
        if (first >= 0)
            break;
    }
    if (first >= 0)
        a.face.push_back(first);
    for (size_t i = 0; i < buttons.size(); ++i)
    {
        if (int(i) == first)
            continue;
        (harmful(buttons[i]) ? a.more : a.face).push_back(int(i));
    }
    return a;
}

// A button that lets the notice go and changes nothing: Later, Dismiss, No, Decline, Deny, Close;
// Cancel only beside another answer (alone it cancels an operation in progress); OK only alone (an
// acknowledgement). Never a choice that persists or acts: Skip this version, Don't install, Ignore,
// Discard, Defer (SLAOScriptedAODetected's pauses an AO): those stay answers and the card adds a plain
// Dismiss. `answers` the form's enabled, harmless buttons.
inline bool dismisses(const Button& b, size_t answers)
{
    const std::string n = lower(b.name), t = lower(b.text);
    for (const char* w : { "later", "dismiss", "decline", "deny", "close" })
        if (n.find(w) != std::string::npos || t.find(w) != std::string::npos)
            return true;
    if (n == "no" || t == "no")
        return true;
    if ((n == "cancel" || t == "cancel") && answers > 1)
        return true;
    return (n == "ok" || t == "ok") && answers == 1;
}

// "Dismiss all" (the list's last row, in-game round 2) lets go a notification only when a plain Dismiss
// answers no question: a group notice (as the well's close), a card with no buttons, or one whose every
// enabled, harmless button only lets it go (a lone OK, Later, Close ...). Anything with another answer
// (Download, Skip this version, Accept) stays for the person. Mute / Block / Report are never pressed.
inline bool sweepable(bool groupNotice, const std::vector<Button>& buttons)
{
    if (groupNotice)
        return true;
    size_t answers = 0;
    for (const Button& b : buttons)
        answers += b.enabled && !harmful(b);
    for (const Button& b : buttons)
        if (b.enabled && !harmful(b) && !dismisses(b, answers))
            return false;
    return true;
}

constexpr size_t kFaceButtons = 2; // of the form's buttons on a card's face (board 2: two actions)

// A card's actions (board 2, rule 8.4): the likeliest first (filled), then the one that lets it go
// when the form has one, else the next; at most kFaceButtons of the form's buttons. `dismiss`: no
// button lets it go, so the card adds its own Dismiss (as the notification well's close). The rest,
// and Mute / Block / Report, behind the more button, in the form's order. Disabled buttons are not
// offered. Indexes into `buttons`.
struct CardActions
{
    std::vector<int> face, more;
    bool             dismiss = false;
};
inline CardActions cardActions(const std::vector<Button>& buttons)
{
    std::vector<Button> live;
    std::vector<int>    at; // live -> buttons
    for (size_t i = 0; i < buttons.size(); ++i)
        if (buttons[i].enabled)
        {
            live.push_back(buttons[i]);
            at.push_back(int(i));
        }
    const Actions o = orderActions(live);
    size_t        answers = o.face.size();
    CardActions   c;
    int           letGo = -1;
    for (int i : o.face)
        if (dismisses(live[size_t(i)], answers))
        {
            letGo = i;
            break;
        }
    // the first: the likeliest; but the way out only when the form makes it its default (GotoURL's
    // Later is not: Go Now... is filled, Later beside it)
    int first = o.face.empty() ? -1 : o.face.front();
    if (first >= 0 && first == letGo && !live[size_t(first)].isDefault)
        for (int i : o.face)
            if (i != letGo)
            {
                first = i;
                break;
            }
    if (first >= 0)
        c.face.push_back(first);
    if (letGo >= 0 && letGo != first)
        c.face.push_back(letGo);
    for (int i : o.face) // the second slot: the next answer when the way out is first or missing
        if (c.face.size() < kFaceButtons && std::find(c.face.begin(), c.face.end(), i) == c.face.end())
            c.face.push_back(i);
    c.dismiss = letGo < 0;
    std::vector<int> rest;
    for (int i : o.face)
        if (std::find(c.face.begin(), c.face.end(), i) == c.face.end())
            rest.push_back(i);
    std::sort(rest.begin(), rest.end()); // (the form's order)
    rest.insert(rest.end(), o.more.begin(), o.more.end());
    for (int& i : c.face)
        i = at[size_t(i)];
    for (int i : rest)
        c.more.push_back(at[size_t(i)]);
    return c;
}

// The text after the sender's name when it starts with it ("Ann Pone has given you" -> "has given
// you"; "Ann Pone: hi" -> "hi"): the card shows the name once, as its handle.
inline std::string afterName(const std::string& text, const std::string& name)
{
    if (name.empty() || text.size() <= name.size() || text.compare(0, name.size(), name) != 0)
        return text;
    size_t at = name.size();
    if (text[at] != ' ' && text[at] != ':' && text[at] != ',')
        return text;
    while (at < text.size() && (text[at] == ' ' || text[at] == ':' || text[at] == ','))
        ++at;
    return at < text.size() ? text.substr(at) : text;
}

// A notification's text as one plain line: its own tags gone (<nolink>, <icon>...</icon> and the
// " - " after an icon), white space folded.
inline std::string plain(const std::string& text)
{
    std::string s = text;
    for (const char* tag : { "<nolink>", "</nolink>" })
        for (size_t at; (at = s.find(tag)) != std::string::npos;)
            s.erase(at, std::char_traits<char>::length(tag));
    for (size_t at; (at = s.find("<icon>")) != std::string::npos;)
    {
        const size_t end = s.find("</icon>", at);
        if (end == std::string::npos)
            break;
        size_t stop = end + 7;
        if (s.compare(stop, 3, " - ") == 0)
            stop += 3;
        s.erase(at, stop - at);
    }
    std::string out;
    bool        space = false;
    for (char c : s)
    {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v')
        {
            space = !out.empty();
            continue;
        }
        if (space)
            out += ' ';
        space = false;
        out += c;
    }
    return out;
}

// ---- script dialogs (llDialog, llTextBox) as cards: board 2's dialog card, rule 9.7, decision 4 ----
// A script dialog's notification (ScriptDialog, ScriptDialogGroup; process_script_dialog) carries the
// notification's own two buttons, Block (index -2: the object is muted) and Ignore (index -1: nothing
// goes to the object), then the script's buttons, each named and labelled by its text, indexed from 0;
// llTextBox is one magic button (kTextBoxToken). The card answers exactly as the classic panels do: a
// button's name true (LLToastNotifyPanel::onClickButton), the typed text under the magic name, or true
// for an empty one (LLToastScriptTextbox::onClickSubmit); its close is Ignore (a text box's classic
// Ignore answers with the bare template). callback_script_dialog turns that into the reply on the
// script's channel, once.
constexpr const char* kTextBoxToken = "!!llTextBox!!"; // lllslconstants.h TEXTBOX_MAGIC_TOKEN
constexpr size_t      kTextBoxMax   = 250;             // the classic text box's max_length (panel_notify_textbox.xml)
constexpr size_t      kDialogMax    = 12;              // llDialog's buttons at most (SCRIPT_DIALOG_MAX_BUTTONS)

struct FormElement
{
    std::string type, name, text;
    int         index = 0;
};

struct DialogForm
{
    std::vector<int> buttons;      // the script's buttons, indexes into the elements, in the script's order
    bool             textBox = false;
    std::string      ignore, mute; // the names of the notification's own Ignore (-1) and Block (-2); "" none
};

inline DialogForm dialogForm(const std::vector<FormElement>& elements)
{
    DialogForm f;
    for (size_t i = 0; i < elements.size(); ++i)
    {
        const FormElement& e = elements[i];
        if (e.type != "button")
            continue;
        if (e.name == kTextBoxToken)
            f.textBox = true;
        else if (e.index == -1)
            f.ignore = e.name;
        else if (e.index == -2)
            f.mute = e.name;
        else if (e.index >= 0 && f.buttons.size() < kDialogMax)
            f.buttons.push_back(int(i));
    }
    if (f.textBox)
        f.buttons.clear(); // (a text box with buttons is a text box: as the classic floater decides)
    return f;
}

// The button grid: rows top to bottom, three cells each (-1 an empty cell), as llDialog lays its buttons
// out: from the bottom left, the first three on the bottom row, a short row on top from the left. `n`
// buttons (at most kDialogMax).
inline std::vector<std::array<int, 3>> dialogGrid(size_t n)
{
    n = std::min(n, kDialogMax);
    std::vector<std::array<int, 3>> rows;
    for (size_t first = 0; first < n; first += 3)
    {
        std::array<int, 3> row{ -1, -1, -1 };
        for (size_t c = 0; c < 3 && first + c < n; ++c)
            row[c] = int(first + c);
        rows.insert(rows.begin(), row);
    }
    return rows;
}

// An answer: `key` set (true, or `text` when `hasText`) on the notification's response template; an
// empty key answers with the bare template.
struct Reply
{
    std::string key, text;
    bool        hasText = false;
};

// The script's button `b` (an index into form.buttons); nothing for no such button.
inline Reply buttonReply(const std::vector<FormElement>& elements, const DialogForm& form, int b)
{
    Reply r;
    if (b >= 0 && size_t(b) < form.buttons.size() && size_t(form.buttons[size_t(b)]) < elements.size())
        r.key = elements[size_t(form.buttons[size_t(b)])].name;
    return r;
}
// The card's close: the form's Ignore; a text box's close answers with the template, as its classic Ignore.
inline Reply closeReply(const DialogForm& form)
{
    Reply r;
    if (!form.textBox)
        r.key = form.ignore;
    return r;
}
// Mute this object: the form's Block (the classic Block: the object muted, the block list shown).
inline Reply muteReply(const DialogForm& form)
{
    Reply r;
    r.key = form.mute;
    return r;
}
// A text box's text held to `max` bytes (the reply's label field holds 255), never cut inside a UTF-8
// character: applied while typing, so what shows is what goes.
inline std::string capText(std::string typed, size_t max = kTextBoxMax)
{
    if (typed.size() > max)
    {
        size_t at = max;
        while (at > 0 && (static_cast<unsigned char>(typed[at]) & 0xC0) == 0x80)
            --at; // (back to the start of the character the cut fell in)
        typed.resize(at);
    }
    return typed;
}

// What was typed in a text box (capText); empty is sent as true (a blank answer, not an ignore).
inline Reply textReply(std::string typed)
{
    Reply r;
    r.key     = kTextBoxToken;
    typed     = capText(typed);
    r.hasText = !typed.empty();
    r.text    = typed;
    return r;
}

// The script's message as the card shows it (white space as written, white-space: pre-wrap): CR LF and
// CR are line breaks, a blank line holds a no-break space (the layout drops an empty line), the trailing
// white space goes; nothing but white space is no message.
inline std::string dialogText(const std::string& message)
{
    std::vector<std::string> lines(1);
    for (size_t i = 0; i < message.size(); ++i)
    {
        const char c = message[i];
        if (c == '\r' || c == '\n')
        {
            if (c == '\r' && i + 1 < message.size() && message[i + 1] == '\n')
                ++i;
            lines.emplace_back();
        }
        else
            lines.back() += c;
    }
    const auto blank = [](const std::string& l) { return l.find_first_not_of(" \t") == std::string::npos; };
    while (!lines.empty() && blank(lines.back()))
        lines.pop_back();
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (i)
            out += '\n';
        out += blank(lines[i]) ? std::string("\xc2\xa0") : lines[i];
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '\t'))
        out.pop_back();
    return out;
}

// A dialog card's height before it is laid out (dp, the kit's .sdcard): to decide whether it fits the
// column with the list row still on the window (ssnewuicolumn.h fits). Its 20 dp of border and padding,
// the 22 dp head, the owner's line, the message (about 44 characters to a line of 18 dp, at most 180 dp:
// it scrolls), then the buttons (22 dp rows 4 dp apart) or the text box (a 64 dp field, Submit under it).
struct DialogShape
{
    bool        owner = false, box = false;
    std::string message;
    size_t      buttons = 0;
};
constexpr float kDialogMsgMax = 180.f; // a message taller than this scrolls inside the card
inline float dialogHeight(const DialogShape& d)
{
    float h = 20.f + 22.f;
    if (d.owner)
        h += 14.f;
    if (!d.message.empty())
    {
        size_t lines = 0, run = 0;
        for (size_t i = 0; i <= d.message.size(); ++i)
            if (i == d.message.size() || d.message[i] == '\n')
            {
                lines += std::max<size_t>(1, (run + 43) / 44);
                run = 0;
            }
            else
                ++run;
        h += 6.f + std::min(kDialogMsgMax, 18.f * float(lines));
    }
    if (d.box)
        h += 6.f + 2.f + 64.f + 4.f + 22.f;
    else if (d.buttons > 0)
    {
        const size_t rows = (std::min(d.buttons, kDialogMax) + 2) / 3;
        h += 6.f + 2.f + 22.f * float(rows) + 4.f * float(rows - 1);
    }
    return h;
}

// A dialog waiting for room in the column (in the list row meanwhile), oldest first.
struct Pending
{
    std::string key, object;
    float       h = 0.f; // its height (dialogHeight)
};
// The waiting dialog to show next (an index), or -1: the oldest, skipping those whose object shows a
// dialog already when only one per object shows (ScriptDialogLimitations "unconstrained": answer one,
// the next comes), and those taller than even an empty column (`emptyRoom`: they stay in the list, where
// they open); and only when it fits `room` (dp): a later one never passes one that does not fit.
inline int nextDialog(const std::vector<Pending>& waiting, const std::vector<std::string>& shownObjects, bool onePerObject, float room,
                      float emptyRoom = 1e9f)
{
    for (size_t i = 0; i < waiting.size(); ++i)
    {
        if (onePerObject && std::find(shownObjects.begin(), shownObjects.end(), waiting[i].object) != shownObjects.end())
            continue;
        if (!(waiting[i].h <= emptyRoom))
            continue; // (never fits: no blocking the queue)
        return detail::finite(room) && waiting[i].h <= room ? int(i) : -1;
    }
    return -1;
}

// The floating dialog cards' stacking (z-index): the last moved on top, always under the more menu and
// its scrim (kMenuZ, the notices document). Once the serial reaches kFloatZMax the floats are numbered
// again from 1 in the order they stand.
constexpr unsigned kFloatZMax = 900;
constexpr unsigned kMenuZ     = 1000;
inline void restack(std::vector<unsigned>& z, unsigned& serial, unsigned max)
{
    if (serial < max)
        return;
    std::vector<size_t> order(z.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return z[a] < z[b]; });
    for (size_t r = 0; r < order.size(); ++r)
        z[order[r]] = unsigned(r + 1);
    serial = unsigned(z.size());
}

// A dialog card dragged by its grip: a press arms it, past kDragDp it moves with the pointer from where
// it was taken, kept on the screen with its header reachable (kDragKeep). Positions in dp from the
// window's top left.
constexpr float kDragDp   = 3.f;  // the viewer's drag threshold (DRAG_N_DROP_DISTANCE_THRESHOLD)
constexpr float kDragKeep = 30.f; // the header's height: what stays on the screen at its bottom
struct DialogDrag
{
    struct Pos
    {
        float x = 0.f, y = 0.f;
    };
    float px = 0.f, py = 0.f; // the press
    float cx = 0.f, cy = 0.f; // the card's top left at the press
    float x = 0.f, y = 0.f;   // the pointer now
    bool  dragging = false;

    void press(float pointerX, float pointerY, float cardX, float cardY)
    {
        px = x = pointerX;
        py = y = pointerY;
        cx = cardX;
        cy = cardY;
        dragging = false;
    }
    // The pointer moved: true when this move starts the drag.
    bool move(float pointerX, float pointerY)
    {
        if (!detail::finite(pointerX) || !detail::finite(pointerY) || std::fabs(pointerX) > 1e6f || std::fabs(pointerY) > 1e6f)
            return false;
        x = pointerX;
        y = pointerY;
        if (dragging)
            return false;
        const float dx = x - px, dy = y - py;
        dragging = dx * dx + dy * dy > kDragDp * kDragDp;
        return dragging;
    }
    // Where the card stands in a window `w` x `h` (a card `cardW` x `cardH`).
    Pos at(float w, float h, float cardW, float cardH) const
    {
        (void)cardH;
        Pos p;
        p.x = std::max(0.f, std::min(cx + (x - px), w - cardW));
        p.y = std::max(0.f, std::min(cy + (y - py), h - kDragKeep));
        return p;
    }
};

// An opacity as a style value ("0.40"): never "nan" or "inf" (a style that is not a number would
// show nothing or break the line), clamped to 0..1.
inline std::string alphaText(float a)
{
    if (!detail::finite(a))
        return "0.00";
    if (a <= 0.f)
        return "0.00";
    if (a >= 1.f)
        return "1.00";
    const int h = int(a * 100.f + 0.5f); // 0..100
    if (h >= 100)
        return "1.00";
    return std::string(h < 10 ? "0.0" : "0.") + std::to_string(h);
}
} // namespace ssnote
