// #703 The chat lines both chat streams show (see ssnewuichatfeed.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuichatfeed.h"

#include "llagent.h"
#include "llchat.h"
#include "llimview.h"
#include "ssnewuiavatar.h"
#include "ssnewuichatmarkup.h"
#include "ssnewuikitstyle.h"
#include "ssnewuiperson.h"
#include "lltrans.h"
#include "llui.h"
#include "llurlregistry.h"
#include "llviewerchat.h"
#include "llviewercontrol.h"

#include <algorithm>
#include <map>
#include <utility>

namespace
{
// A message to you has an id of its own, apart from the log's revisions.
constexpr std::uint64_t kImIds = std::uint64_t(1) << 62;

bool lightTheme()
{
    static LLCachedControl<U32> theme(gSavedSettings, "UIKitTheme", 0u);
    return U32(theme) == 1;
}

const std::string& kitToken(bool light, const char* token)
{
    static std::map<std::string, std::string> cache[2];
    std::string& c = cache[light ? 1 : 0][token];
    if (c.empty())
        for (const auto& [name, value] : SSNewUIKit::tokens(light ? SSNewUIKit::Theme::Light : SSNewUIKit::Theme::Dark, false))
            if (name == token)
                c = value;
    return c;
}

bool isEmote(const std::string& text) { return text.rfind("/me ", 0) == 0 || text.rfind("/me'", 0) == 0; }

// A name inside a line's words (a SLURL as the Chat panel labels it): the anonym under RLVa.
std::string shownName(const LLUUID& id)
{
    return ssnewui::avatarPresentationAllowed(id) ? ssnewui::newuiAvatarName(id) : SSNewUIPerson::anonym(id);
}

// The words as text: the lines are not links (a click is the line's).
std::string plainText(const std::string& text)
{
    return ssnewui::chatPlainText(text, &LLUrlRegistryNullCallback, [](const LLUUID& id) { return shownName(id); });
}

// The folding key: the same sender saying the same words (rule 9.6: rapid repeats fold).
std::string foldKey(const LLNearbyChatLog::Line& l)
{
    return (l.fromID.notNull() ? l.fromID.asString() : l.from) + "\n" + std::to_string(l.source) + "\n" + l.text;
}

// The new message action a nearby line's kind has (Preferences > Chat > Alerts: "toast" is the overlay).
std::string nearbyAction(const LLNearbyChatLog::Line& l)
{
    static LLCachedControl<std::string> nearby(gSavedSettings, "NotificationNearbyChatOptions", "toast");
    static LLCachedControl<std::string> object(gSavedSettings, "NotificationObjectIMOptions", "toast");
    return l.source == CHAT_SOURCE_OBJECT ? object() : nearby();
}

sschatfeed::Session sessionOf(const LLIMModel::LLIMSession* s)
{
    if (!s)
        return sschatfeed::Session::Other;
    if (s->isP2PSessionType())
        return sschatfeed::Session::P2P;
    if (s->isGroupSessionType())
        return sschatfeed::Session::Group;
    if (s->isAdHocSessionType())
        return sschatfeed::Session::AdHoc;
    return sschatfeed::Session::Other;
}
} // namespace

bool SSNewUIChatFeed::isIM(std::uint64_t id) { return (id & kImIds) != 0; }

std::string SSNewUIChatFeed::conversationName(const LLUUID& session)
{
    const LLIMModel::LLIMSession* s = session.notNull() ? LLIMModel::instance().findIMSession(session) : nullptr;
    if (!s)
        return std::string();
    if (s->isP2PSessionType())
    {
        const std::string n = shownName(s->mOtherParticipantID);
        return n == "Loading..." ? s->mName : n;
    }
    return s->mName;
}

void SSNewUIChatFeed::reset()
{
    mStream.clear();
    mEntries.clear();
    mShownIds.clear();
    mRows.clear();
    mSeenSet = false;
    mSeen    = 0;
}

SSNewUIChatFeed::Entry* SSNewUIChatFeed::find(std::uint64_t id)
{
    for (Entry& e : mEntries)
        if (e.id == id)
            return &e;
    return nullptr;
}

const SSNewUIChatFeed::Entry* SSNewUIChatFeed::entry(std::uint64_t id) const
{
    for (const Entry& e : mEntries)
        if (e.id == id)
            return &e;
    return nullptr;
}

const SSNewUIChatFeed::Entry* SSNewUIChatFeed::shownAt(int i) const
{
    return i >= 0 && std::size_t(i) < mShownIds.size() ? entry(mShownIds[std::size_t(i)]) : nullptr;
}

// A message to you: the name (the anonym under RLVa's @shownames, no handle), its words in the text colour, the
// line in the IM's tint with its tag; an emote's words follow the name.
void SSNewUIChatFeed::presentIM(Entry& e) const
{
    const LLNearbyChatLog::Line& l = e.line;
    const bool  emote = isEmote(l.text);
    SSChatRow&  r     = e.row;
    const bool  shown = ssnewui::avatarPresentationAllowed(l.fromID);
    std::string who   = shown ? ssnewui::newuiAvatarName(l.fromID) : SSNewUIPerson::anonym(l.fromID);
    if (who.empty() || who == "Loading...")
        who = l.from;
    const bool mine = l.fromID == gAgentID; // (one you sent from a chat line: "You", as your nearby line)
    if (mine && !emote)
        who = LLTrans::getString("NewUIStreamYou");
    e.person = shown && !mine ? l.fromID : LLUUID::null;
    e.object = false;
    r.obj    = false;
    r.im     = true;
    r.tinted = false;
    const std::string named = conversationName(e.session);
    if (!named.empty())
        e.conversation = named; // (a name that came in since; the last known one stays)
    const sschatfeed::Tag tag = sschatfeed::tagOf(e.kind, e.conversation, LLTrans::getString("NewUIChatFeedIM"),
                                                  LLTrans::getString("NewUIChatFeedGroup"));
    r.tag   = tag.text;
    r.lock  = tag.lock;
    r.text  = plainText(emote ? l.text.substr(3) : l.text);
    r.sep   = emote && !r.text.empty() && r.text[0] == '\'' ? std::string() : std::string(" ");
    r.who   = emote ? who : who + ":";
    r.color = kitToken(lightTheme(), "text");
    e.copy  = r.who + r.sep + r.text;
}

// One log line (as the Chat panel's nearby log shows it): a hidden name stays hidden, a filtered or @shownames
// name is the anonym and no handle, the agent's own line is "You", nobody is marked a friend; the chat colour
// settings' colour (an emote the kit's green); the object icon.
void SSNewUIChatFeed::present(Entry& e) const
{
    if (e.session.notNull())
        return presentIM(e);
    const LLNearbyChatLog::Line& l     = e.line;
    const EChatSourceType        src   = EChatSourceType(l.source);
    const bool                   emote = isEmote(l.text);
    SSChatRow&                   r     = e.row;
    std::string                  who   = l.from;
    e.person.setNull();
    e.object = src == CHAT_SOURCE_OBJECT;
    if (LLViewerChat::hideSenderName(src, l.from))
        who.clear();
    else if (src == CHAT_SOURCE_AGENT && l.fromID == gAgentID && !emote)
        who = LLTrans::getString("NewUIStreamYou");
    else if (src == CHAT_SOURCE_AGENT && l.fromID.notNull())
    {
        // RLVa (as the chat's own paths): filtered when it arrived, or @shownames now: the anonym, no handle
        if (l.presentation.namesFiltered || !ssnewui::avatarPresentationAllowed(l.fromID))
            who = SSNewUIPerson::anonym(l.fromID);
        else
        {
            const std::string n = ssnewui::newuiAvatarName(l.fromID);
            if (n != "Loading..." && !n.empty())
                who = n;
            if (l.fromID != gAgentID)
                e.person = l.fromID;
        }
    }
    const bool sys = src == CHAT_SOURCE_SYSTEM;
    r.obj    = e.object;
    r.im     = false;
    r.tag.clear();
    r.lock   = false;
    // a SLURL as the Chat panel labels it (a chat relay's "secondlife:///app/agent/<id>/inspect: hi" is the
    // speaker's name), as text: the lines are not links (a click is the line's)
    r.text   = plainText(emote ? l.text.substr(3) : l.text);
    r.tinted = emote || e.object;
    if (sys)
    {
        // "Second Life: Juniper Vale is online": the whole line in the system colour, no handle
        r.text = who.empty() ? r.text : who + ": " + r.text;
        who.clear();
        e.person.setNull();
        // a friend's online / offline line: their menu on a right click (the name was shown when it came)
        if (mPresence)
            if (const LLUUID p = mPresence(l.text); p.notNull() && p != gAgentID && ssnewui::avatarPresentationAllowed(p))
                e.person = p;
    }
    if (emote && !r.text.empty() && r.text[0] == '\'')
        r.sep.clear(); // "/me's house": the 's sticks to the name
    else
        r.sep = who.empty() ? std::string() : std::string(" ");
    r.who = who.empty() || emote ? who : who + ":";
    LLChat chat;
    chat.mFromID           = l.fromID;
    chat.mFromName         = l.from;
    chat.mOwnerID          = l.presentation.ownerID;
    chat.mRlvNamesFiltered = l.presentation.namesFiltered;
    chat.mRlvLocFiltered   = l.presentation.locationsFiltered;
    chat.mText             = l.text;
    chat.mSourceType       = src;
    chat.mChatType         = EChatType(l.type);
    LLUIColor color;
    F32       alpha = 1.f;
    LLViewerChat::getChatColor(chat, color, alpha);
    LLColor4 value = color.get();
    value.mV[3] *= alpha;
    const bool light = lightTheme();
    r.color = SSNewUIKit::chatColor({ value.mV[0], value.mV[1], value.mV[2], value.mV[3] },
                                    light ? SSNewUIKit::Theme::Light : SSNewUIKit::Theme::Dark);
    if (emote && src == CHAT_SOURCE_AGENT)
        r.color = kitToken(light, "chatEmote"); // decision 6.7: an emote has no classic colour setting
    e.copy = (r.who.empty() ? std::string() : r.who + r.sep) + r.text;
}

void SSNewUIChatFeed::pullNearby(bool skip, std::size_t most)
{
    LLNearbyChatLog&    log = LLNearbyChatLog::instance();
    const std::uint64_t rev = log.revision();
    if (skip || !mSeenSet)
    {
        mSeenSet = true;
        mSeen    = rev;
    }
    const std::size_t fresh = ssstream::newCount(mSeen, rev, log.size(), most);
    for (std::size_t k = 0; k < fresh; ++k)
    {
        const LLNearbyChatLog::Line& l = log.at(log.size() - fresh + k);
        if (l.text.empty())
            continue;
        const bool presence = mPresence && l.source == CHAT_SOURCE_SYSTEM && mPresence(l.text).notNull();
        if (!sschatfeed::showsNearby(mHost, nearbyAction(l), presence))
            continue;
        Entry e;
        e.id   = rev - fresh + k + 1;
        e.line = l;
        present(e);
        mStream.add(e.id, foldKey(l));
        mEntries.push_back(std::move(e));
    }
    mSeen = rev;
    trim();
}

std::uint64_t SSNewUIChatFeed::addIM(const LLUUID& session, const LLUUID& from, const std::string& name, const std::string& text)
{
    Entry e;
    e.id          = kImIds | ++mNextIM;
    e.session     = session;
    e.kind        = sschatfeed::kindOf(sessionOf(LLIMModel::instance().findIMSession(session)));
    e.line.from   = name;
    e.line.fromID = from;
    e.line.text   = text;
    e.line.source = CHAT_SOURCE_AGENT;
    present(e);
    const std::uint64_t id = e.id;
    mStream.add(id, session.asString() + "\n" + text); // (a repeat folds, as a nearby one does)
    mEntries.push_back(std::move(e));
    trim();
    return id;
}

// Kept: the lines on show and, while held, what waits; the oldest of the rest go.
void SSNewUIChatFeed::trim()
{
    while (mEntries.size() > 2 * ssstream::kMaxLines + 64)
    {
        auto it = std::find_if(mEntries.begin(), mEntries.end(), [&](const Entry& x)
                               { return std::find(mShownIds.begin(), mShownIds.end(), x.id) == mShownIds.end(); });
        if (it == mEntries.end())
            break;
        mEntries.erase(it);
    }
}

bool SSNewUIChatFeed::publish(bool refresh, const LLUUID& to)
{
    std::vector<SSChatRow>     rows;
    std::vector<std::uint64_t> ids;
    std::vector<Entry>         keep;
    for (const ssstream::Stream::Shown& sh : mStream.shown())
        if (Entry* e = find(sh.id))
        {
            if (refresh)
                present(*e);
            SSChatRow r = e->row;
            r.alpha     = ssstream::alphaText(sh.alpha);
            r.fading    = r.alpha != "1";
            r.fold      = ssstream::foldLabel(sh.count);
            r.to        = to.notNull() && e->session == to;
            rows.push_back(std::move(r));
            ids.push_back(sh.id);
        }
    if (mStream.held())
        keep.swap(mEntries); // the shown and the waiting, as they are
    else
        for (Entry& e : mEntries) // the shown only (moved, not copied)
            if (std::find(ids.begin(), ids.end(), e.id) != ids.end())
                keep.push_back(std::move(e));
    if (!rows.empty())
    {
        rows.front().first = true;
        rows.back().last   = true;
    }
    mEntries.swap(keep);
    mShownIds.swap(ids);
    if (rows == mRows)
        return false;
    mRows.swap(rows);
    return true;
}
