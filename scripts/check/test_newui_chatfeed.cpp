// Tests for indra/newview/sschatfeed.h: the chat lines the stream over the world and camera mode's chat line
// share (#703, decisions 6.4, 6.6 and 9.2): which lines show, how a message to you is tagged, the unread
// badge, the conversations a reply can go to, and where a line goes. Built and run by
// scripts/check/checks/newui_chatfeed.py (plain and -ffast-math).
#include "sschatfeed.h"

#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using namespace sschatfeed;

int main()
{
    // ---- what a session is
    CHECK(kindOf(Session::P2P) == Kind::IM);
    CHECK(kindOf(Session::AdHoc) == Kind::Conference);
    CHECK(kindOf(Session::Group) == Kind::Group);
    CHECK(kindOf(Session::Other) == Kind::IM);
    CHECK(!toYou(Kind::Nearby) && toYou(Kind::IM) && toYou(Kind::Conference) && toYou(Kind::Group));

    // ---- which nearby lines show: over the world as the new message action says (#1711), in camera mode all
    CHECK(showsNearby(Host::Overlay, "toast", false));
    CHECK(!showsNearby(Host::Overlay, "openconversations", false));
    CHECK(!showsNearby(Host::Overlay, "noaction", false));
    CHECK(showsNearby(Host::Overlay, "noaction", true));     // a friend's online line takes the toast's place
    CHECK(showsNearby(Host::Camera, "noaction", false));     // camera mode: its stream is the only place to read it
    CHECK(showsNearby(Host::Camera, "openconversations", false));

    // ---- which messages to you show
    CHECK(showsIM(Host::Overlay, "toast", false, true, false));
    CHECK(!showsIM(Host::Overlay, "openconversations", false, true, false)); // the panel opens instead
    CHECK(!showsIM(Host::Overlay, "noaction", false, true, false));
    CHECK(showsIM(Host::Camera, "toast", false, true, false));
    CHECK(showsIM(Host::Camera, "openconversations", false, true, false));   // nothing else can show it over the shot
    CHECK(!showsIM(Host::Camera, "noaction", false, true, false));            // "nothing" stays nothing
    CHECK(!showsIM(Host::Camera, "toast", true, true, false));                // Do Not Disturb: no line
    CHECK(!showsIM(Host::Overlay, "toast", true, true, false));
    CHECK(!showsIM(Host::Camera, "toast", false, false, false));              // a system notice, "X is typing"
    CHECK(!showsIM(Host::Overlay, "toast", false, true, true));               // it shows where you read it already
    CHECK(!showsIM(Host::Camera, "toast", false, true, true));

    // ---- the tag
    {
        const Tag n = tagOf(Kind::Nearby, "anything");
        CHECK(n.text.empty() && !n.lock);
        const Tag im = tagOf(Kind::IM, "Wren Halloway");
        CHECK(im.text == "IM" && im.lock);                       // a private line: the lock and "IM", never a name twice
        const Tag g = tagOf(Kind::Group, "Moonlit Photographers");
        CHECK(g.text == "Moonlit Photograp\xE2\x80\xA6" && !g.lock); // a group: its name, clipped, no lock (not private)
        CHECK(tagOf(Kind::Group, "Pony Club").text == "Pony Club");
        CHECK(tagOf(Kind::Group, "").text == "Group");           // a name not known yet
        const Tag c = tagOf(Kind::Conference, "Ad-hoc Conference");
        CHECK(c.text == "Ad-hoc Conference" && c.lock);
        CHECK(tagOf(Kind::Conference, "").text == "IM");
        CHECK(tagOf(Kind::IM, "x", "MP").text == "MP");          // the word is the host's string
    }
    // clipping counts characters, never cuts one in half
    CHECK(clip("abc", 5) == "abc");
    CHECK(clip("abcdef", 5) == "abcd\xE2\x80\xA6");
    CHECK(clip("\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", 4) == "\xC3\xA9\xC3\xA9\xC3\xA9\xE2\x80\xA6");
    CHECK(clip("\xF0\x9F\x90\xB4\xF0\x9F\x90\xB4", 2) == "\xF0\x9F\x90\xB4\xF0\x9F\x90\xB4");
    CHECK(clip("abc", 0).empty());
    CHECK(clip("  Pony  ", 18) == "Pony");                    // spaces around a name are not shown

    // ---- friends: the streams mark nobody (decision 7, rule 6.5)
    CHECK(!marksFriend(Host::Overlay) && !marksFriend(Host::Camera));

    // ---- the unread badge on the chat key hint
    {
        Unread u;
        CHECK(u.count() == 0 && u.badge().empty() && !badgeShown(false, u));
        u.arrive(Kind::Nearby, false);                           // nearby chat is no message to you
        CHECK(u.count() == 0);
        u.arrive(Kind::IM, false);
        u.arrive(Kind::Group, false);
        CHECK(u.count() == 2 && u.badge() == "2" && badgeShown(false, u));
        CHECK(!badgeShown(true, u));                             // the line is open: no badge
        u.arrive(Kind::IM, true);                                // read as it comes, the line being open
        CHECK(u.count() == 2);
        for (int i = 0; i < 20; ++i)
            u.arrive(Kind::Conference, false);
        CHECK(u.badge() == "9+");
        u.seen();                                                // opening the line
        CHECK(u.count() == 0 && u.badge().empty());
        for (int i = 0; i < 3000000; ++i)
            u.arrive(Kind::IM, false);
        CHECK(u.count() > 0 && u.badge() == "9+");               // saturates, never wraps
    }

    // ---- the conversations a reply can go to (Tab), newest first; "" is nearby chat
    {
        Targets<std::string> t;
        CHECK(t.empty() && t.next("") == "");                    // nothing to answer: Tab stays on nearby
        t.heard("wren", "Wren Halloway");
        t.heard("club", "Pony Club");
        CHECK(t.size() == 2 && t.next("") == "club");            // the newest first
        CHECK(t.next("club") == "wren");
        CHECK(t.next("wren") == "");                             // ...then back to nearby
        CHECK(t.next("gone") == "club");                         // not listed (any more): the newest
        t.heard("wren", "Wren Halloway");                        // she wrote again: to the front, once
        CHECK(t.size() == 2 && t.next("") == "wren" && t.next("wren") == "club");
        CHECK(t.has("club") && !t.has("") && t.name("club") == "Pony Club" && t.name("nobody").empty());
        t.heard("club", "Pony Club (renamed)");
        CHECK(t.name("club") == "Pony Club (renamed)");
        t.heard("", "nearby");                                   // nearby chat is never a conversation
        CHECK(!t.has("") && t.size() == 2);
        t.forget("club");
        CHECK(t.size() == 1 && t.next("") == "wren");
        for (int i = 0; i < 20; ++i)
            t.heard("p" + std::to_string(i), "P");
        CHECK(t.size() == kTargets && t.next("") == "p19");      // the newest few
        t.clear();
        CHECK(t.empty());
    }

    // ---- Shift+Tab: the same ring backwards
    {
        Targets<std::string> t;
        CHECK(t.prev("") == "");                                 // nothing to answer: stays on nearby
        t.heard("wren", "Wren");
        t.heard("club", "Club");
        t.heard("ana", "Ana");                                   // ring: "" -> ana -> club -> wren -> ""
        CHECK(t.prev("") == "wren");                             // nearby back to the oldest
        CHECK(t.prev("wren") == "club" && t.prev("club") == "ana");
        CHECK(t.prev("ana") == "");                              // the newest back to nearby
        CHECK(t.prev("gone") == "wren");                         // not listed: as from nearby
        for (const std::string& id : { std::string(), std::string("ana"), std::string("club"), std::string("wren") })
            CHECK(t.prev(t.next(id)) == id && t.next(t.prev(id)) == id);
    }

    // ---- Tab's ring from a conversation list (the Chat panel's): newest first by when each last wrote
    {
        std::vector<Wrote<std::string>> list = {
            { "", "Nearby chat", 900.0 },                        // nearby chat: never in the ring
            { "zed", "Zed", 100.0 },
            { "club", "Club", 300.0 },
            { "ana", "Ana", 200.0 },
            { "quiet", "Quiet", 0.0 },                           // nobody wrote yet: after the ones that did
        };
        const Targets<std::string> t = targetsOf(list);
        CHECK(t.size() == 4 && !t.has(""));
        CHECK(t.next("") == "club" && t.next("club") == "ana" && t.next("ana") == "zed");
        CHECK(t.next("zed") == "quiet" && t.next("quiet") == "");
        CHECK(t.name("club") == "Club");
        // the same messages heard live (camera mode) give the same ring
        Targets<std::string> live;
        live.heard("zed", "Zed");
        live.heard("ana", "Ana");
        live.heard("club", "Club");
        CHECK(live.next("") == t.next("") && live.next("club") == t.next("club") && live.next("ana") == t.next("ana"));
        // a tie: the one listed first is the newer
        const Targets<std::string> tie = targetsOf(std::vector<Wrote<std::string>>{ { "a", "A", 5.0 }, { "b", "B", 5.0 } });
        CHECK(tie.next("") == "a" && tie.next("a") == "b");
        // more than the ring holds: the newest few
        std::vector<Wrote<std::string>> many;
        for (int i = 0; i < 20; ++i)
            many.push_back({ "p" + std::to_string(i), "P", double(i + 1) });
        const Targets<std::string> few = targetsOf(many);
        CHECK(few.size() == kTargets && few.next("") == "p19" && !few.has("p0"));
        CHECK(targetsOf(std::vector<Wrote<std::string>>{}).empty());
    }

    // ---- a step where nearby chat may not be on hand (a window of one conversation, nearby torn off)
    {
        Targets<std::string> t;
        t.heard("wren", "Wren");
        t.heard("club", "Club");                                 // ring: "" -> club -> wren -> ""
        CHECK(step(t, std::string(), false, true) == "club");
        CHECK(step(t, std::string("wren"), false, true) == "");  // back to nearby
        CHECK(step(t, std::string("club"), true, true) == "");
        CHECK(step(t, std::string("wren"), false, false) == "club"); // no nearby here: round to the newest
        CHECK(step(t, std::string("club"), true, false) == "wren");  // ...and back to the oldest
        Targets<std::string> one;
        one.heard("solo", "Solo");
        CHECK(step(one, std::string("solo"), false, false) == "solo"); // only itself: stays
        CHECK(step(Targets<std::string>(), std::string(), false, true) == "");
    }

    // ---- drafts: what was typed stays with its conversation
    {
        Drafts<std::string> d;
        CHECK(d.swap("", "hello all", "wren").empty());          // leave nearby with a line: wren's field is empty
        CHECK(d.size() == 1 && d.peek("") == "hello all");
        CHECK(d.swap("wren", "hi Wren", "") == "hello all");     // back: nearby's line again, wren's kept
        CHECK(d.peek("").empty() && d.peek("wren") == "hi Wren"); // (the one in the field is not kept twice)
        CHECK(d.swap("", "", "wren") == "hi Wren");              // an empty field keeps nothing
        CHECK(d.size() == 0);
        CHECK(d.swap("wren", "  ", "club").empty());             // spaces are a draft too: kept as typed
        CHECK(d.peek("wren") == "  ");
        CHECK(d.swap("club", "x", "club") == "x");               // to itself: nothing moves
        d.rename("wren", "wren2");                               // the session's id changed
        CHECK(d.peek("wren").empty() && d.peek("wren2") == "  ");
        d.forget("wren2");
        CHECK(d.size() == 0);
        for (int i = 0; i < 50; ++i)
            d.keep("c" + std::to_string(i), "t" + std::to_string(i));
        CHECK(d.size() == kDrafts && d.peek("c0").empty() && d.peek("c49") == "t49"); // the oldest go first
        d.keep("c49", "");
        CHECK(d.size() == kDrafts - 1 && d.peek("c49").empty());
    }
    // what the field holds while Up has a sent line on show: what was typed before, unless it was edited
    CHECK(parkedLine("sent before", true, "sent before", "my draft") == "my draft");
    CHECK(parkedLine("sent before, edited", true, "sent before", "my draft") == "sent before, edited");
    CHECK(parkedLine("typing", false, "", "") == "typing");

    // ---- the keys in a chat line (the Chat panel's; camera mode's through sscamchat::route)
    CHECK(lineKey(LineKey::Tab, false, true, false) == LineAct::Next);           // Tab: the next conversation
    CHECK(lineKey(LineKey::Tab, false, false, true) == LineAct::Next);           // with text too (it stays with its conversation)
    CHECK(lineKey(LineKey::Tab, false, false, false, true) == LineAct::Complete);// a name to complete: that first
    CHECK(lineKey(LineKey::Tab, true, true, false) == LineAct::Swallow);         // a held Tab is one step
    CHECK(lineKey(LineKey::BackTab, false, true, true) == LineAct::Prev);        // Shift+Tab: backwards
    CHECK(lineKey(LineKey::BackTab, false, false, false, true) == LineAct::Prev);
    CHECK(lineKey(LineKey::BackTab, true, true, true) == LineAct::Swallow);
    CHECK(lineKey(LineKey::Esc, false, true, true) == LineAct::Nearby);          // Esc on an empty line: back to nearby
    CHECK(lineKey(LineKey::Esc, false, true, false) == LineAct::Field);          // on nearby already: as today
    CHECK(lineKey(LineKey::Esc, false, false, true) == LineAct::Field);          // with text: as today
    CHECK(lineKey(LineKey::Esc, true, true, true) == LineAct::Swallow);          // a held Esc does not go on to leave
    // the Chat panel's line (owner, 2026-11-30): Esc only lets the field go, the conversation it answers stays
    CHECK(lineKey(LineKey::Esc, false, true, true, false, LineOf::Panel) == LineAct::Field);
    CHECK(lineKey(LineKey::Esc, false, true, true, false, LineOf::Overlay) == LineAct::Nearby); // camera mode's, the stream's
    CHECK(lineKey(LineKey::Tab, false, true, true, false, LineOf::Panel) == LineAct::Next);     // Tab unchanged in the panel
    CHECK(lineKey(LineKey::Other, false, true, true) == LineAct::Field);         // (Ctrl+Tab: cycling windows)
    CHECK(lineKey(LineKey::Other, true, true, true, true) == LineAct::Field);

    // ---- where the line goes
    CHECK(sendTo(false, false) == SendTo::Nearby);
    CHECK(sendTo(false, true) == SendTo::Nearby);
    CHECK(sendTo(true, true) == SendTo::Conversation);
    CHECK(sendTo(true, false) == SendTo::Nothing);               // its conversation ended: never to nearby instead

    // ---- Enter in play: the Chat panel showing takes it; closed, the stream's line opens over the world (the
    // overlay's own, as camera mode's T); without the stream, the panel opens on Nearby chat
    CHECK(enterGoes(true, true) == Enter::Panel);
    CHECK(enterGoes(true, false) == Enter::Panel);
    CHECK(enterGoes(false, true) == Enter::Line);
    CHECK(enterGoes(false, false) == Enter::OpenPanel);

    if (failures == 0)
        std::printf("chat feed: all passed\n");
    return failures ? 1 : 0;
}
