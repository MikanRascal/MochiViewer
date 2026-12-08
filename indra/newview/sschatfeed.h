/**
 * @file sschatfeed.h
 * @brief The chat lines the stream over the world (ssnewuistream.cpp) and camera mode's chat line
 *        (sscameraview.cpp) share (#703, decisions 6.4, 6.6 and 9.2), pure and host-tested
 *        (scripts/check/test_newui_chatfeed.cpp, the newui-chatfeed check):
 *         - which lines show: nearby chat (LLNearbyChatLog) and the messages to you (IMs, conferences, group
 *           chat: where the classic interface would have toasted them), per host;
 *         - how a message to you is tagged: the lock and "IM" for a private one, a group's name, a
 *           conference's name with the lock; nobody is marked a friend (decision 7, rule 6.5);
 *         - the unread badge on camera mode's chat key hint;
 *         - the conversations a reply can go to (Tab / Shift+Tab, the same ring for camera mode's line, the
 *           stream's line and the Chat panel's), what was typed kept with its conversation, the chat line's Tab /
 *           Shift+Tab / Esc, where Enter in play goes, and where a line goes.
 *        The timing of the lines (five, 15 s, the fade, bursts folded) is sschatstream.h's. Standard headers
 *        only; nothing here touches the viewer.
 */

#ifndef SL_CHATFEED_H
#define SL_CHATFEED_H

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace sschatfeed
{
// Where the lines show: the stream over the world (the new interface in play), or camera mode's chat line
// (the rest of the interface hidden: its stream is the only place chat can be read).
enum class Host
{
    Overlay,
    Camera
};

// What a line is: nearby chat, or a message to you in a conversation.
enum class Kind
{
    Nearby,
    IM,         // one to one
    Conference, // ad-hoc, private
    Group
};
// The IM model's session type (LLIMModel::LLIMSession: isP2PSessionType / isAdHocSessionType / isGroupSessionType).
enum class Session
{
    P2P,
    AdHoc,
    Group,
    Other
};
inline Kind kindOf(Session s)
{
    switch (s)
    {
        case Session::AdHoc: return Kind::Conference;
        case Session::Group: return Kind::Group;
        default: return Kind::IM;
    }
}
inline bool toYou(Kind k) { return k != Kind::Nearby; }

// A nearby line shows over the world only where its kind's new message action (Preferences > Chat > Alerts)
// is the overlay ("toast", #1711); a friend's online line always (it takes the toast's place). In camera mode
// every line shows: nothing else shows chat there.
inline bool showsNearby(Host h, const std::string& action, bool presence)
{
    return h == Host::Camera || presence || action == "toast";
}

// A message to you is a line where the classic interface would have shown it while its conversation is not
// in sight: over the world for the pop-up ("toast"; "openconversations" opens the Chat panel instead); in
// camera mode for either (nothing else may show over the shot). Never for "noaction", in Do Not Disturb, for
// a line that is not a person's (a system notice, "X is typing") or while its conversation shows.
inline bool showsIM(Host h, const std::string& action, bool doNotDisturb, bool fromPerson, bool conversationShown)
{
    if (doNotDisturb || !fromPerson || conversationShown)
        return false;
    return action == "toast" || (h == Host::Camera && action == "openconversations");
}

// ---- the tag

constexpr std::size_t kTagChars = 18; // a group's name on its tag, in characters (with the ellipsis)

// `s` without the spaces around it, at most `chars` characters (UTF-8; never half a character): a longer one
// ends with an ellipsis within the count.
inline std::string clip(const std::string& s, std::size_t chars)
{
    const char*       ws = " \t\r\n";
    const std::size_t a  = s.find_first_not_of(ws);
    if (a == std::string::npos || chars == 0)
        return std::string();
    const std::string t = s.substr(a, s.find_last_not_of(ws) - a + 1);
    // the byte offset where each character starts
    std::vector<std::size_t> starts;
    for (std::size_t i = 0; i < t.size(); ++i)
        if ((static_cast<unsigned char>(t[i]) & 0xC0) != 0x80)
            starts.push_back(i);
    if (starts.size() <= chars)
        return t;
    return t.substr(0, starts[chars - 1]) + "\xE2\x80\xA6";
}

struct Tag
{
    std::string text; // empty: no tag (nearby chat)
    bool        lock = false; // a private line (the IM's lock)
};
// A one-to-one line: the lock and `imWord` ("IM"; the name is the line's sender already). A conference: the
// lock and its name. A group: its name, no lock (group chat is not private). A name not known yet: the word.
inline Tag tagOf(Kind k, const std::string& conversation, const std::string& imWord = "IM", const std::string& groupWord = "Group")
{
    Tag t;
    switch (k)
    {
        case Kind::Nearby: return t;
        case Kind::IM:
            t.text = imWord;
            t.lock = true;
            return t;
        case Kind::Conference:
            t.text = clip(conversation, kTagChars);
            if (t.text.empty())
                t.text = imWord;
            t.lock = true;
            return t;
        case Kind::Group:
            t.text = clip(conversation, kTagChars);
            if (t.text.empty())
                t.text = groupWord;
            return t;
    }
    return t;
}

// Friends: the streams mark nobody (decision 7, rule 6.5: a friend's colour and icon are for where people are
// listed; a line's sender is the chat colour's).
inline bool marksFriend(Host) { return false; }

// ---- the unread badge (camera mode's chat key hint)

constexpr int kBadgeCap = 9; // "9+" beyond

// The messages to you that came while the chat line was closed; opening the line has them seen.
class Unread
{
public:
    void arrive(Kind k, bool lineOpen)
    {
        if (toYou(k) && !lineOpen && mCount < 1000000)
            ++mCount;
    }
    void seen() { mCount = 0; }
    int  count() const { return mCount; }
    // "" with nothing unread, "1" .. "9", "9+".
    std::string badge() const
    {
        if (mCount <= 0)
            return std::string();
        return mCount > kBadgeCap ? std::to_string(kBadgeCap) + "+" : std::to_string(mCount);
    }

private:
    int mCount = 0;
};
// The badge shows while the line is closed and something is unread (no pop-up over the shot).
inline bool badgeShown(bool lineOpen, const Unread& u) { return !lineOpen && u.count() > 0; }

// ---- the conversations a reply can go to

constexpr std::size_t kTargets = 8; // the newest few conversations that wrote while the lines showed

// The conversations that wrote, newest first, by `Id` (a default `Id` is nearby chat, never listed). Tab in
// the open line goes nearby -> the newest -> ... -> the oldest -> nearby.
template <class Id> class Targets
{
public:
    void heard(const Id& id, const std::string& name)
    {
        if (id == Id())
            return;
        forget(id);
        mList.insert(mList.begin(), { id, name });
        if (mList.size() > kTargets)
            mList.resize(kTargets);
    }
    void forget(const Id& id)
    {
        mList.erase(std::remove_if(mList.begin(), mList.end(), [&](const Entry& e) { return e.id == id; }), mList.end());
    }
    void clear() { mList.clear(); }
    bool has(const Id& id) const { return find(id) != nullptr; }
    std::string name(const Id& id) const
    {
        const Entry* e = find(id);
        return e ? e->name : std::string();
    }
    // Tab: the one after `current` (nearby, or one not listed: the newest), after the oldest nearby again.
    Id next(const Id& current) const
    {
        if (mList.empty())
            return Id();
        for (std::size_t i = 0; i < mList.size(); ++i)
            if (mList[i].id == current)
                return i + 1 < mList.size() ? mList[i + 1].id : Id();
        return mList.front().id;
    }
    // Shift+Tab: the same ring backwards (from nearby, or one not listed: the oldest; from the newest nearby).
    Id prev(const Id& current) const
    {
        if (mList.empty())
            return Id();
        for (std::size_t i = 0; i < mList.size(); ++i)
            if (mList[i].id == current)
                return i > 0 ? mList[i - 1].id : Id();
        return mList.back().id;
    }
    std::size_t size() const { return mList.size(); }
    bool        empty() const { return mList.empty(); }

private:
    struct Entry
    {
        Id          id;
        std::string name;
    };
    const Entry* find(const Id& id) const
    {
        for (const Entry& e : mList)
            if (e.id == id)
                return &e;
        return nullptr;
    }
    std::vector<Entry> mList;
};

// The ring from a conversation list (the Chat panel's): each conversation with when it last wrote to you
// (`time`, seconds; 0: not yet), heard oldest first, so the ring is the one camera mode builds as the same
// messages come in: the newest first, the newest kTargets of them, nearby chat never in it. A tie: the one
// listed first is the newer.
template <class Id> struct Wrote
{
    Id          id;
    std::string name;
    double      time = 0.0;
};
template <class Id> Targets<Id> targetsOf(const std::vector<Wrote<Id>>& list)
{
    std::vector<std::size_t> order(list.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    const auto when = [&](std::size_t i) { return list[i].time > 0.0 ? list[i].time : 0.0; };
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b)
              { return when(a) != when(b) ? when(a) < when(b) : a > b; });
    Targets<Id> t;
    for (std::size_t i : order)
        t.heard(list[i].id, list[i].name);
    return t;
}

// Tab (`back`: Shift+Tab) from `current`. Where nearby chat is not on hand (`nearbyHere` false: a window of one
// conversation, nearby chat torn off into its own) the ring goes round without it.
template <class Id> Id step(const Targets<Id>& t, const Id& current, bool back, bool nearbyHere)
{
    Id to = back ? t.prev(current) : t.next(current);
    if (to == Id() && !nearbyHere && !t.empty())
        to = back ? t.prev(Id()) : t.next(Id());
    return to == Id() && !nearbyHere ? current : to;
}

// ---- what was typed stays with its conversation (the Chat panel's line)

constexpr std::size_t kDrafts = 32; // the conversations a draft is kept for (the oldest kept goes first)

template <class Id> class Drafts
{
public:
    // The field leaves `from` holding `text` for `to`: `from`'s draft kept (an empty field keeps none), `to`'s
    // handed back for the field (and no longer kept: it is in the field).
    std::string swap(const Id& from, const std::string& text, const Id& to)
    {
        if (from == to)
            return text;
        keep(from, text);
        return take(to);
    }
    void keep(const Id& id, const std::string& text)
    {
        forget(id);
        if (text.empty())
            return;
        mList.push_back({ id, text });
        if (mList.size() > kDrafts)
            mList.erase(mList.begin());
    }
    std::string take(const Id& id)
    {
        const std::string t = peek(id);
        forget(id);
        return t;
    }
    std::string peek(const Id& id) const
    {
        for (const Entry& e : mList)
            if (e.id == id)
                return e.text;
        return std::string();
    }
    void forget(const Id& id)
    {
        mList.erase(std::remove_if(mList.begin(), mList.end(), [&](const Entry& e) { return e.id == id; }), mList.end());
    }
    // A conversation's id changed (the IM model's sessionIDUpdated): its draft follows.
    void rename(const Id& from, const Id& to)
    {
        for (Entry& e : mList)
            if (e.id == from)
                e.id = to;
    }
    std::size_t size() const { return mList.size(); }

private:
    struct Entry
    {
        Id          id;
        std::string text;
    };
    std::vector<Entry> mList;
};

// What the field's draft is while Up has a sent line on show (`recalling`, `recalled`): what was typed before
// Up (`typed`), unless the sent line was edited (then the edited line, as shown).
inline std::string parkedLine(const std::string& shown, bool recalling, const std::string& recalled, const std::string& typed)
{
    return recalling && shown == recalled ? typed : shown;
}

// ---- the keys in a chat line: the Chat panel's (ssnewuichat.cpp) and camera mode's (sscamchat::route)
// In-field keys like Enter and Esc (fixed, not rebindable): Ctrl / Alt + Tab are not the line's (Ctrl+Tab cycles
// the windows, a key command).

enum class LineKey
{
    Tab,
    BackTab, // Shift+Tab
    Esc,
    Other
};
enum class LineAct
{
    Field,    // not the conversations': the field's, as before (Esc lets the field go / closes camera mode's line)
    Complete, // Tab completes the name (or emoji) being typed
    Next,     // the next conversation (Targets::next): nearby -> the newest -> ... -> the oldest -> nearby
    Prev,     // the one before (Targets::prev)
    Nearby,   // back to nearby chat, the field kept
    Swallow   // a held key's repeats: taken, nothing more
};
// Which line: the Chat panel's, where Esc only lets the field go and the conversation it answers stays (the owner,
// 2026-11-30), or an overlay line over the world (camera mode's, the stream's), where Esc on an empty line answering
// a conversation goes back to nearby chat first.
enum class LineOf
{
    Panel,
    Overlay
};
// `empty`: nothing typed; `targeted`: a conversation (not nearby chat) is answered and nearby chat is on hand;
// `completes`: Tab has a name or emoji to complete at the caret.
inline LineAct lineKey(LineKey k, bool repeat, bool empty, bool targeted, bool completes = false, LineOf of = LineOf::Overlay)
{
    switch (k)
    {
        case LineKey::Tab: return repeat ? LineAct::Swallow : completes ? LineAct::Complete : LineAct::Next;
        case LineKey::BackTab: return repeat ? LineAct::Swallow : LineAct::Prev;
        case LineKey::Esc: return repeat ? LineAct::Swallow : (empty && targeted && of == LineOf::Overlay) ? LineAct::Nearby : LineAct::Field;
        case LineKey::Other: break;
    }
    return LineAct::Field;
}

// ---- Enter in play (the start_chat key)

enum class Enter
{
    Panel,    // the Chat panel showing: its line, in the conversation it shows
    Line,     // closed: the stream's own line over the world (camera mode's T line; owner, 2026-11-30)
    OpenPanel // no stream (it does not run): the panel opens on Nearby chat with its line
};
inline Enter enterGoes(bool panelShowing, bool streamLine)
{
    if (panelShowing)
        return Enter::Panel;
    return streamLine ? Enter::Line : Enter::OpenPanel;
}

// ---- where a line goes

enum class SendTo
{
    Nearby,
    Conversation,
    Nothing // its conversation ended: the line stays in the field (a private line never goes to nearby chat)
};
inline SendTo sendTo(bool targeted, bool conversationAlive)
{
    if (!targeted)
        return SendTo::Nearby;
    return conversationAlive ? SendTo::Conversation : SendTo::Nothing;
}
} // namespace sschatfeed

#endif // SL_CHATFEED_H
