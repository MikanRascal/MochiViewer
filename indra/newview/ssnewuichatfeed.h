// #703 The chat lines both chat streams show (decisions 6.4, 6.6 and 9.2; boards 7a, 7b, 8, 11 and 11b): the
// stream over the world (ssnewuistream.cpp) and camera mode's chat line (sscameraview.cpp) each hold one
// SSNewUIChatFeed, so what a line is, says and looks like is decided in one place and a fix lands in both.
//
// Lines: what nearby chat holds (LLNearbyChatLog: what people and objects say, emotes, system lines), from when
// the feed started; and the messages to you (IMs, conferences, group chat) its host takes where the classic
// interface would have toasted them (llimview.cpp notify_of_message, by sschatfeed::showsIM). Which nearby lines
// show, a message's tag and the timing are sschatfeed.h's and sschatstream.h's (host-tested).
// Names as the chat shows them: a hidden name stays hidden, an RLVa-filtered or @shownames name is the person's
// anonym (SSNewUIPerson::anonym) and no handle, the agent's own line is "You"; friends are not marked (decision
// 7). Objects carry the object icon (rule 9.6), emotes the kit's green, colours the chat colour settings'
// (decision 6.7). The rows (ssnewuichatrow.h) go into either document's markup (ssnewuichatfeeddocs.h).
#pragma once

#include "llnearbychatlog.h"
#include "ssnewuichatrow.h"
#include "lluuid.h"
#include "sschatfeed.h"
#include "sschatstream.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class SSNewUIChatFeed
{
public:
    // A line the feed keeps (by its id in the stream): the log's line (or the message to you as one), what it
    // shows, whose name is a handle, its text for Copy this line, its conversation.
    struct Entry
    {
        std::uint64_t         id = 0;
        LLNearbyChatLog::Line line;
        SSChatRow             row;
        LLUUID                person; // a resident whose name opens their card (null: no handle)
        bool                  object = false;
        std::string           copy;
        LLUUID                session; // a message to you: its conversation (null: a nearby line)
        sschatfeed::Kind      kind = sschatfeed::Kind::Nearby;
        std::string           conversation; // its conversation's name as shown (the tag, camera mode's "To:")
    };
    // The friend a system line names ("Silicon Skies is online": the stream wrote it), for their menu.
    using PresencePerson = std::function<LLUUID(const std::string& text)>;

    explicit SSNewUIChatFeed(sschatfeed::Host host = sschatfeed::Host::Overlay) : mHost(host) {}
    void setPresencePerson(PresencePerson f) { mPresence = std::move(f); }

    // Everything gone, and the log's lines so far skipped (a fresh start).
    void reset();
    // It has read the log once (what was said before is skipped).
    bool started() const { return mSeenSet; }
    // Nearby chat: the log's lines since the last call come in (`most` at most), the host's rule choosing which
    // (sschatfeed::showsNearby); with `skip` none (what was said meanwhile stays in the Chat panel).
    void pullNearby(bool skip, std::size_t most);
    // A message to you in its conversation `session` (from `from`, named `name`): its line comes in, a rapid
    // repeat folded into it. Its id.
    std::uint64_t addIM(const LLUUID& session, const LLUUID& from, const std::string& name, const std::string& text);

    // The timing (ssstream): the host ticks it, holds it, pauses it.
    ssstream::Stream&       stream() { return mStream; }
    const ssstream::Stream& stream() const { return mStream; }
    // The lines (shown or waiting) `drop` says go.
    template <class Drop> void erase(Drop drop)
    {
        mStream.erase([&](std::uint64_t id)
                      {
                          const Entry* e = entry(id);
                          return !e || drop(*e);
                      });
    }
    bool empty() const { return mStream.empty(); }

    // The rows from the stream, oldest first (`refresh`: the names and colours again, for names that came in
    // since and a theme switch); `to`: the conversation an open line answers (its lines marked). True when the
    // rows changed.
    bool                          publish(bool refresh, const LLUUID& to = LLUUID::null);
    const std::vector<SSChatRow>& rows() const { return mRows; }
    // The entry of a row (its index in rows()), or of an id.
    const Entry* shownAt(int index) const;
    const Entry* entry(std::uint64_t id) const;
    static bool  isIM(std::uint64_t id);

    // A conversation's name as the lines show it: a person's name (their anonym under RLVa's @shownames), a
    // group's or a conference's own (empty: not known).
    static std::string conversationName(const LLUUID& session);

private:
    void  present(Entry& e) const;
    void  presentIM(Entry& e) const;
    void  trim();
    Entry* find(std::uint64_t id);

    sschatfeed::Host            mHost;
    ssstream::Stream            mStream;
    std::vector<Entry>          mEntries;
    std::vector<std::uint64_t>  mShownIds; // (the rows' index -> the entry)
    std::vector<SSChatRow>      mRows;
    std::uint64_t               mSeen    = 0;
    bool                        mSeenSet = false;
    std::uint64_t               mNextIM  = 0;
    PresencePerson              mPresence;
};
