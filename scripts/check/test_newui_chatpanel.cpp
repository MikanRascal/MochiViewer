// #703 Tests for indra/newview/ssnewuichatpanel.h: the Chat panel's own rules (boards 7a-7c, decision 6):
// the column collapsed / expanded by its handle (a click, or a drag past 120 dp), its row marks and
// tooltips, the picture's stand-in, the log's selected lines as copied text, the emoji search and the
// Contacts list's order. Built by scripts/check/checks/newui_chatpanel.py, with and without -ffast-math.
#include <algorithm>
#include "ssnewuichatpanel.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using namespace sschat;

// stage 2 (decision 26, rule 2.7): Esc in the chat backs out one level: a picker or the suggestions first, then a
// search's text, then the find bar or the contacts, then the line's own Esc
static void escLadder()
{
    CHECK(chatEsc(true, false, EscField::Find, true) == ChatEsc::ClosePicker);  // chat_esc_ladder_picker_first
    CHECK(chatEsc(false, true, EscField::Line, true) == ChatEsc::ClearSuggest);
    CHECK(chatEsc(false, false, EscField::Find, true) == ChatEsc::ClearField);  // chat_esc_ladder_find_clears_then_closes
    CHECK(chatEsc(false, false, EscField::Find, false) == ChatEsc::CloseFind);
    CHECK(chatEsc(false, false, EscField::Contacts, true) == ChatEsc::ClearField); // chat_esc_ladder_contacts
    CHECK(chatEsc(false, false, EscField::Contacts, false) == ChatEsc::LeaveContacts);
    CHECK(chatEsc(false, false, EscField::Emoji, true) == ChatEsc::ClearField);
    CHECK(chatEsc(false, false, EscField::Line, true) == ChatEsc::Line);        // chat_esc_ladder_line
    CHECK(chatEsc(false, false, EscField::None, false) == ChatEsc::LetGo);
}

static void column()
{
    // decision 6.2: collapsed 47 dp, expanded 170 dp by default
    Column c;
    CHECK(!c.expanded);
    CHECK(columnWidth(c) == kColumnCollapsedDp && kColumnCollapsedDp == 47.f);
    c.expanded = true;
    CHECK(columnWidth(c) == 170.f);
    // garbage saved width: the default; out of range: clamped
    CHECK(savedWidth(std::numeric_limits<float>::quiet_NaN()) == kColumnExpandedDp);
    CHECK(savedWidth(std::numeric_limits<float>::infinity()) == kColumnExpandedDp);
    CHECK(savedWidth(-5.f) == kColumnExpandedDp);
    CHECK(savedWidth(30.f) == kExpandAtDp);
    CHECK(savedWidth(9000.f) == kColumnMaxDp);
    CHECK(savedWidth(200.f) == 200.f);
    // a click on the handle toggles, the width kept
    Column a{ false, 200.f };
    Column b = afterHandle(a, 0.f, false, 428.f);
    CHECK(b.expanded && b.width == 200.f);
    CHECK(!afterHandle(b, 0.f, false, 428.f).expanded);
    // a drag from collapsed (47) past 120 dp expands, the width where it was let go
    Column d = afterHandle(Column{ false, 170.f }, 100.f, true, 428.f); // 147
    CHECK(d.expanded && d.width == 147.f);
    // not past 120: stays collapsed, the remembered width untouched
    Column e = afterHandle(Column{ false, 190.f }, 50.f, true, 428.f); // 97
    CHECK(!e.expanded && e.width == 190.f);
    // a drag from expanded under 120 collapses, keeps the remembered width
    Column f = afterHandle(Column{ true, 170.f }, -80.f, true, 428.f);
    CHECK(!f.expanded && f.width == 170.f);
    // never wider than 260 dp nor 60 % of the panel
    CHECK(std::fabs(afterHandle(Column{ true, 170.f }, 400.f, true, 428.f).width - 256.8f) < 0.01f);
    CHECK(afterHandle(Column{ true, 170.f }, 400.f, true, 900.f).width == kColumnMaxDp);
    // garbage delta: nothing changes
    Column g = afterHandle(Column{ true, 180.f }, std::numeric_limits<float>::quiet_NaN(), true, 428.f);
    CHECK(g.expanded && g.width == 180.f);
    // a press is a drag past 3 dp
    CHECK(!pastDrag(2.f, 2.f));
    CHECK(pastDrag(4.f, 0.f));
    CHECK(pastDrag(0.f, -4.f));
}

static void marks()
{
    CHECK(countLabel(0).empty());
    CHECK(countLabel(-2).empty());
    CHECK(countLabel(2) == "2");
    CHECK(countLabel(99) == "99");
    CHECK(countLabel(120) == "99+");
    CHECK(unreadCaption(0).empty());
    CHECK(unreadCaption(1) == "1 new message");
    CHECK(unreadCaption(2) == "2 new messages");
    // the picture's stand-in: two letters in the column (28 dp), one in the expanded row (20 dp)
    CHECK(initials("Wren Halloway", 2) == "WH");
    CHECK(initials("Pip Larkspur", 1) == "P");
    CHECK(initials("  clover dunmore", 2) == "CD");
    CHECK(initials("", 2).empty());
    CHECK(initials("\xC3\x89lise Moreau", 2) == "\xC3\x89M"); // a UTF-8 letter whole
    // the disc: the board's two-stop hue gradient, the same for the same seed
    const std::string disc = discDecorator(seedOf("a"));
    CHECK(disc.rfind("linear-gradient(135deg, #", 0) == 0);
    CHECK(disc == discDecorator(seedOf("a")));
    CHECK(disc.size() == std::string("linear-gradient(135deg, #000000, #000000)").size());
    CHECK(discDecorator(200) == "linear-gradient(135deg, " + hsl(200.f, .42f, .52f) + ", " + hsl(235.f, .45f, .32f) + ")");
    CHECK(hsl(0.f, 0.f, 1.f) == "#ffffff");
    CHECK(hsl(120.f, 1.f, .5f) == "#00ff00");
    CHECK(hsl(std::numeric_limits<float>::quiet_NaN(), .5f, .5f).size() == 7);
}

static void selection()
{
    Range r = range(5, 2);
    CHECK(r.from == 2 && r.to == 5);
    CHECK(r.contains(2) && r.contains(5) && r.contains(3) && !r.contains(6) && !r.contains(1));
    std::vector<CopyLine> lines = {
        { "21:01", "Tamsin Reed: ", "who brought the bunting?" },
        { "21:02", "Otto Brindle", " hangs a lantern" },
        { "", "", "Second Life: Juniper Vale is online" },
    };
    CHECK(copyText(lines, false) == "Tamsin Reed: who brought the bunting?\nOtto Brindle hangs a lantern\nSecond Life: Juniper Vale is online");
    CHECK(copyText(lines, true) == "[21:01] Tamsin Reed: who brought the bunting?\n[21:02] Otto Brindle hangs a lantern\nSecond Life: Juniper Vale is online");
    CHECK(copyText({}, true).empty());
    // links come out as their label text (the rich markup is not copied)
    CHECK(plainText("see <span class=\"chatlink\" chat-url=\"x\">Fern &amp; Co</span> &lt;3") == "see Fern & Co <3");
    // a message's own lines and braces come back as typed (escapeText writes { } as &#123; &#125;)
    CHECK(plainText("one\ntwo &#123;x&#125;") == "one\ntwo {x}");
}

// #1704 part of a text
static void textSelection()
{
    int from = 0, to = 0;
    // one line, either way round
    CHECK(covers({ 4, 2 }, { 4, 7 }, 4, 10, from, to) && from == 2 && to == 7);
    CHECK(covers({ 4, 7 }, { 4, 2 }, 4, 10, from, to) && from == 2 && to == 7);
    CHECK(!covers({ 4, 3 }, { 4, 3 }, 4, 10, from, to)); // a caret, nothing
    // across lines: the first from its point, the middle whole with its head, the last to its point
    CHECK(covers({ 7, 1 }, { 4, 5 }, 4, 10, from, to) && from == 5 && to == 10);
    CHECK(covers({ 4, 5 }, { 7, 1 }, 5, 12, from, to) && from == kHead && to == 12);
    CHECK(covers({ 4, 5 }, { 7, 1 }, 7, 9, from, to) && from == kHead && to == 1);
    CHECK(!covers({ 4, 5 }, { 7, 1 }, 8, 9, from, to) && !covers({ 4, 5 }, { 7, 1 }, 3, 9, from, to));
    // the first line from its end takes nothing; from its head, all of it
    CHECK(!covers({ 4, 10 }, { 7, 1 }, 4, 10, from, to));
    CHECK(covers({ 4, kHead }, { 4, 10 }, 4, 10, from, to) && from == kHead && to == 10);
    CHECK(!covers({ 4, kHead }, { 5, kHead }, 5, 10, from, to)); // ends before the last line's head
    CHECK(covers({ 4, 2 }, { 4, 99 }, 4, 6, from, to) && to == 6); // a point past the end: the end
    // the caret nearest the pointer
    CHECK(nearestEdge({ 0.f, 6.f, 12.f, 20.f }, 2.f) == 0);
    CHECK(nearestEdge({ 0.f, 6.f, 12.f, 20.f }, 4.f) == 1);
    CHECK(nearestEdge({ 0.f, 6.f, 12.f, 20.f }, 17.f) == 3);
    CHECK(nearestEdge({ 0.f, 6.f, 12.f, 20.f }, -5.f) == 0 && nearestEdge({ 0.f, 6.f }, 99.f) == 1);
    CHECK(nearestEdge({ 3.f }, 9.f) == 0);
    // a double click's word
    size_t a = 0, b = 0;
    const std::u32string t = U"hi Fern's caf\u00e9, ok";
    wordAround(t, 4, a, b);
    CHECK(a == 3 && b == 9); // Fern's
    wordAround(t, 11, a, b);
    CHECK(a == 10 && b == 14); // café
    wordAround(t, 14, a, b);
    CHECK(a == 14 && b == 15); // the comma alone
    wordAround(t, 2, a, b);
    CHECK(a == 2 && b == 3); // the space
    wordAround(t, 99, a, b);
    CHECK(a == 16 && b == 18); // past the end: the last word
    wordAround(U"", 0, a, b);
    CHECK(a == 0 && b == 0);
}

static void emoji()
{
    std::vector<Emoji> all = {
        { "\xF0\x9F\x98\x80", { "grinning_face" }, "Smileys" },
        { "\xF0\x9F\x98\x84", { "smile", "grinning_face_with_smiling_eyes" }, "Smileys" },
        { "\xF0\x9F\x99\x82", { "slightly_smiling_face" }, "Smileys" },
        { "\xE2\x9D\xA4", { "heart", "red_heart" }, "Symbols" },
        { "\xF0\x9F\x98\xBA", { "smiley_cat" }, "Animals" },
    };
    const auto none = emojiSearch(all, "", 3);
    CHECK(none.size() == 3 && none[0] == 0 && none[1] == 1 && none[2] == 2);
    // exact code first, then a code that starts with it, then a word in a code, then anywhere
    const auto smile = emojiSearch(all, "smil", 10);
    CHECK(smile.size() == 3);
    CHECK(smile[0] == 1 && smile[1] == 4); // smile, smiley_cat (start)
    CHECK(smile[2] == 2);                  // slightly_SMILing (word)
    const auto exact = emojiSearch(all, ":heart:", 10);
    CHECK(exact.size() == 1 && exact[0] == 3);
    CHECK(emojiSearch(all, "HEART", 10).size() == 1);
    CHECK(emojiSearch(all, "zzz", 10).empty());
    CHECK(emojiSearch(all, "a", 2).size() == 2);
}

static void contacts()
{
    std::vector<Person> friends = {
        { "4", "Rowan Ellery", "", true, 0 },
        { "1", "Wren Halloway", "", true, 2 },
        { "9", "aria Moonbeam", "", true, 0 },
        { "5", "Clover Dunmore", "", false, 0 },
        { "6", "Basil Thorne", "", false, 0 },
    };
    std::vector<Group> groups;
    for (int i = 0; i < 9; ++i)
        groups.push_back({ "g" + std::to_string(i), std::string("Group ") + char('I' - i), "", 0 });
    ContactsView v;
    auto rows = contactRows(friends, groups, "", v);
    // board 7c: Friends online (sorted), Groups (6 then "Show N more"), Friends offline folded, Search
    CHECK(rows.size() == 1 + 3 + 1 + 6 + 1 + 1 + 1);
    CHECK(rows[0].kind == RowKind::Header && rows[0].label == "Friends online" && rows[0].count == "3" && rows[0].open);
    CHECK(rows[1].label == "aria Moonbeam" && rows[2].label == "Rowan Ellery" && rows[3].label == "Wren Halloway");
    CHECK(rows[3].kind == RowKind::Friend && rows[3].index == 1);
    CHECK(rows[4].kind == RowKind::Header && rows[4].label == "Groups" && rows[4].count == "9");
    CHECK(rows[5].kind == RowKind::Group && rows[5].label == "Group A");
    CHECK(rows[11].kind == RowKind::More && rows[11].label == "Show 3 more");
    CHECK(rows[12].kind == RowKind::Header && rows[12].label == "Friends offline" && rows[12].count == "2" && !rows[12].open);
    CHECK(rows[13].kind == RowKind::Search && rows[13].label == "Search all residents\xE2\x80\xA6");
    // opened: the offline friends in order, all groups
    v.offlineOpen = true;
    v.allGroups = true;
    rows = contactRows(friends, groups, "", v);
    CHECK(rows.size() == 1 + 3 + 1 + 9 + 1 + 2 + 1);
    CHECK(rows[15].label == "Basil Thorne" && rows[16].label == "Clover Dunmore");
    // folded online friends: the header alone
    v = ContactsView{};
    v.onlineOpen = false;
    rows = contactRows(friends, groups, "", v);
    CHECK(rows[0].kind == RowKind::Header && !rows[0].open && rows[1].label == "Groups");
    // a filter: matches only, every section open, counts "k of n" for groups, empty sections gone
    v = ContactsView{};
    rows = contactRows(friends, groups, "OVER", v);
    CHECK(rows.size() == 3);
    CHECK(rows[0].label == "Friends offline" && rows[0].open && rows[0].count == "1");
    CHECK(rows[1].label == "Clover Dunmore");
    CHECK(rows[2].kind == RowKind::Search);
    rows = contactRows(friends, groups, "group", v);
    CHECK(rows[0].label == "Groups" && rows[0].count == "9 of 9" && rows.size() == 1 + 9 + 1);
    // a search key (the viewer's username form) is matched too
    std::vector<Person> keyed = { { "7", "Fern", "fern.ashcombe", true, 0 } };
    CHECK(contactRows(keyed, {}, "ashc", v).size() == 3);
    // nothing at all: the search row alone
    rows = contactRows({}, {}, "", v);
    CHECK(rows.size() == 1 && rows[0].kind == RowKind::Search);
}

// The classic ordering preferences (in-game: "the new chat doesn't respect the preferences like
// ordering I set on the old"): the conversations' Sort by (ConversationSortOrder, as
// LLConversationSort compares sessions) and the contacts' name order (FSFriendListSortOrder).
static void ordering()
{
    using namespace sschat;
    // types as classic numbers them: nearby 2, one-to-one 3, ad hoc 4, group 5
    const Session nearby{ 2, "Nearby chat", 50.0, true, 0 }, wren{ 3, "Wren", 10.0, true, 2 }, abe{ 3, "abe", 30.0, true, 3 },
                  grp{ 5, "Anchors", 40.0, true, 1 }, quiet{ 3, "Quiet", 0.0, false, 4 };
    auto order = [](std::vector<Session> v, unsigned by, bool nearbyTop)
    {
        std::stable_sort(v.begin(), v.end(), [&](const Session& a, const Session& b) { return sessionBefore(a, b, by, nearbyTop); });
        std::string out;
        for (const auto& x : v) out += x.name + ",";
        return out;
    };
    const std::vector<Session> all{ wren, grp, nearby, abe, quiet };
    // by name (0): nearby last, the rest by name (dictionary order, case-blind)
    CHECK(order(all, 0, false) == "abe,Anchors,Quiet,Wren,Nearby chat,");
    // by date (1): most recent first, nearby by its time too; no time goes last
    CHECK(order(all, 1, false) == "Nearby chat,Anchors,abe,Wren,Quiet,");
    // by type (2, classic default): nearby last, then lower types first, then by name
    CHECK(order(all, 2, false) == "abe,Quiet,Wren,Anchors,Nearby chat,");
    // by opening order (4): nearby last, then as opened
    CHECK(order(all, 4, false) == "Anchors,Wren,abe,Quiet,Nearby chat,");
    // ConversationsNearbyChatAtTop pins nearby first whatever the order
    CHECK(order(all, 2, true) == "Nearby chat,abe,Quiet,Wren,Anchors,");
    CHECK(sessionOrderOf(131073u) == 2u && sessionOrderOf(1u) == 0u); // the high half is the sessions' order

    // contacts by their sort key (the classic user name or display name), online first as before
    std::vector<Person> f{ { "1", "Zed Display", "", true, 0, "aaa.resident" }, { "2", "Amy Display", "", true, 0, "zzz.resident" } };
    const auto rows = contactRows(f, {}, "", ContactsView{});
    std::string seen;
    for (const auto& r : rows) if (r.kind == RowKind::Friend) seen += r.label + ",";
    CHECK(seen == "Zed Display,Amy Display,"); // sorted by key: aaa before zzz
}

// The typing animation nearby stays on while typing (in-game: it "doesn't fire most of the time"):
// LLAgent stops it on its own a few seconds after the last start, so every keystroke restarts it,
// as the classic chat bar does; nothing for a command line ("/...") or an empty field.
static void typing()
{
    using namespace sschat;
    CHECK(typingRestart("h", ""));          // the first key
    CHECK(typingRestart("he", "h"));        // every further key
    CHECK(!typingRestart("he", "he"));      // no key since: nothing to send
    CHECK(!typingRestart("", "he"));        // emptied: the stop, not a start
    CHECK(!typingRestart("/me waves", "/me wave")); // a command line
    // a one-to-one IM: started, again every 4 s while keys come, stopped when emptied or 5 s without a key
    CHECK(imTyping(true, false, 10.0, 0.0, 10.0) == TypingSend::Start);
    CHECK(imTyping(true, true, 12.0, 10.0, 12.0) == TypingSend::None);
    CHECK(imTyping(true, true, 14.5, 10.0, 14.0) == TypingSend::Start); // the other side's 9 s never runs out
    CHECK(imTyping(true, true, 20.0, 14.5, 14.0) == TypingSend::Stop);  // no key for 6 s
    CHECK(imTyping(true, false, 20.0, 14.5, 14.0) == TypingSend::None); // stopped: no start until a key
    CHECK(imTyping(false, true, 15.0, 14.5, 15.0) == TypingSend::Stop);
    CHECK(imTyping(false, false, 15.0, 14.5, 15.0) == TypingSend::None);
}

// A request in the Chat panel (the owner's ruling): a person's stays there; while the cards run, an
// object's or a script's (it routes as a card) is a card, not a line in the chat (in-game: "would like
// to: Animate your avatar" filled Nearby chat at every login). Without the cards, as before.
static void requests()
{
    using namespace sschat;
    CHECK(requestInChat(true, false, true, "ScriptQuestion"));   // no cards: the classic rule
    CHECK(!requestInChat(true, true, true, "ScriptQuestion"));   // the cards': not in the chat
    CHECK(!requestInChat(true, true, true, "ObjectGiveItem"));
    CHECK(requestInChat(true, true, false, "UserGiveItem"));     // a person's offer stays
    CHECK(requestInChat(true, true, false, "JoinGroup"));
    CHECK(!requestInChat(true, true, false, "DebitPermissionDetails")); // the classic modal of your own click
    CHECK(requestInChat(true, false, false, "DebitPermissionDetails"));
    CHECK(!requestInChat(true, true, true, "GroupNotice") && requestInChat(true, false, true, "GroupNotice"));
    CHECK(!requestInChat(false, true, false, "X") && !requestInChat(false, false, false, "X"));
}

static void scrolling()
{
    // #1709: a selection held above or below the log scrolls it at the classic rate (100 dp/s,
    // +120 dp/s each second held, at most 1000 dp/s), in whole lines, while the button is held
    AutoScroll a;
    CHECK(autoScrollLines(a, 50.f, 200.f, 0.1f, 20.f) == 0); // inside the log: no scroll
    int older = 0;
    for (int i = 0; i < 10; ++i) older += autoScrollLines(a, -5.f, 200.f, 0.1f, 20.f); // above, 1 s, still pointer
    CHECK(older >= 5 && older <= 7); // ~100-160 dp in the first second
    CHECK(a.rate > kAutoScrollMinDp);
    int newer = 0;
    AutoScroll b;
    for (int i = 0; i < 10; ++i) newer += autoScrollLines(b, 230.f, 200.f, 0.1f, 20.f); // below
    CHECK(newer <= -5 && newer >= -7);
    AutoScroll c;
    for (int i = 0; i < 400; ++i) autoScrollLines(c, -5.f, 200.f, 0.1f, 20.f);
    CHECK(c.rate == kAutoScrollMaxDp);
    CHECK(autoScrollLines(c, 100.f, 200.f, 0.1f, 20.f) == 0 && c.rate == kAutoScrollMinDp && c.carry == 0.f); // back in: reset
    AutoScroll d; // a long hitch is not a jump; a zero line height does not divide by zero
    CHECK(autoScrollLines(d, -5.f, 200.f, 5.f, 20.f) <= 2);
    CHECK(autoScrollLines(d, -5.f, 200.f, 0.1f, 0.f) >= 0);
    // scrolled back, new lines keep the view where it is; at the bottom it follows them
    CHECK(backAfterNew(0, 3) == 0);
    CHECK(backAfterNew(10, 3) == 13);
    // the wheel: one message a notch (classic: a line), up older, down newer
    CHECK(wheelBack(1.f) == -1 && wheelBack(-1.f) == 1 && wheelBack(0.f) == 0);
    CHECK(wheelBack(3.f) == -3 && wheelBack(0.2f) == -1 && wheelBack(-0.4f) == 1);
    // gesture triggers: "/tr" offers "/troo" (shortest first); a trigger typed whole, a space, or no slash: none
    {
        const std::vector<std::string> trig = { "/troop", "/Troo", "/wave", "/troo", "" };
        CHECK(gestureMatches("/tr", trig, 6) == std::vector<std::string>({ "/Troo", "/troop" }));
        CHECK(gestureMatches("/TR", trig, 1) == std::vector<std::string>({ "/Troo" }));
        CHECK(gestureMatches("/troo", trig, 6).empty());
        CHECK(gestureMatches("/tr x", trig, 6).empty() && gestureMatches("tr", trig, 6).empty() && gestureMatches("/", trig, 6).empty());
    }
    // the wheel moves a distance: a 180 dp picture takes several notches, 18 dp lines go three a notch
    CHECK(wheelDp(-1.f) == kWheelDp && wheelDp(1.f) == -kWheelDp);
    const std::vector<float> tall = { 180.f, 100.f, 100.f };
    LogPlace p = movePlace({}, kWheelDp, tall, 100);
    CHECK(p.back == 0 && p.px == kWheelDp); // into the picture, not past it
    p = movePlace(p, 3 * kWheelDp, tall, 100);
    CHECK(p.back == 1 && p.px == 4 * kWheelDp - 180.f); // past it only once its height is used up
    const std::vector<float> lines = { 18.f, 18.f, 18.f, 18.f };
    p = movePlace({}, kWheelDp, lines, 100);
    CHECK(p.back == 3 && p.px == 0.f);
    // newer: within the newest shown, then into the one under it once it is laid out
    p = movePlace({ 2, 10.f, 0.f }, -4.f, lines, 100);
    CHECK(p.back == 2 && p.px == 6.f && p.deficit == 0.f);
    p = movePlace({ 2, 10.f, 0.f }, -30.f, lines, 100);
    CHECK(p.back == 1 && p.px == 0.f && p.deficit == -20.f);
    p = settlePlace(p, 180.f, 100);
    CHECK(p.back == 1 && p.px == 160.f && p.deficit == 0.f);
    p = settlePlace(movePlace({ 2, 5.f, 0.f }, -30.f, lines, 100), 18.f, 100); // through a short one into the next
    CHECK(p.back == 0 && p.px == 0.f && p.deficit == -7.f);
    CHECK(settlePlace(p, 18.f, 100).px == 11.f && settlePlace(p, 18.f, 100).back == 0);
    CHECK(movePlace({ 0, 5.f, 0.f }, -30.f, lines, 100).px == 0.f); // the bottom: it stops
    // the ends: never below the newest, never past the oldest
    CHECK(movePlace({}, -kWheelDp, lines, 100).back == 0 && movePlace({}, -kWheelDp, lines, 100).px == 0.f);
    p = movePlace({ 99, 0.f, 0.f }, kWheelDp, lines, 99);
    CHECK(p.back == 99 && p.px == 0.f);
}

// Emoji shortcodes as the classic field (in-game: ":hea" suggested nothing and ":heart:" stayed text):
// a trailing ":xx" (2+ characters) asks for suggestions; a finished ":code:" that is a code becomes its glyph.
static void shortcodes()
{
    using namespace sschat;
    const std::vector<Emoji> all{ { "\xE2\x99\xA5", { "heart", "hearts" }, "symbols" }, { "\xF0\x9F\x98\x80", { "grinning" }, "faces" } };
    CHECK(emojiToken("I :hea") == "hea");
    CHECK(emojiToken(":he") == "he");
    CHECK(emojiToken("I :h") == "");          // one character: not yet
    CHECK(emojiToken("time 12:30") == "");    // a colon inside a word is not a code
    CHECK(emojiToken("I :heart:") == "");     // finished: replaced, not suggested
    CHECK(emojiToken("I :he art") == "");     // the token ended
    CHECK(replaceShortcode("I :heart:", all) == "I \xE2\x99\xA5");
    CHECK(replaceShortcode(":grinning:", all) == "\xF0\x9F\x98\x80");
    CHECK(replaceShortcode("I :nothere:", all) == "I :nothere:"); // not a code: as typed
    CHECK(replaceShortcode("see 12:30:", all) == "see 12:30:");
    CHECK(replaceShortcode("I :heart", all) == "I :heart");      // not closed yet
}

// Which Contacts rows show their picture (in-game: with 77 friends, offline friends past the 48th row
// never got one, whatever was scrolled into view): the rows in view and a margin, never by list position.
static void contactPictures()
{
    // no layout yet: the first `cap` rows
    auto w = contactPictureRows(100, -1, -1, 4, 48);
    CHECK(w.size() == 100 && w[0] && w[47] && !w[48] && !w[99]);
    // scrolled to the end (rows 70..90 in view): those and 4 either side, nothing at the top
    w = contactPictureRows(100, 70, 90, 4, 48);
    CHECK(w[66] && w[70] && w[90] && w[94] && !w[65] && !w[95] && !w[0] && !w[47]);
    // the last rows of a long list
    w = contactPictureRows(100, 80, 99, 4, 48);
    CHECK(w[76] && w[99] && !w[75]);
    // a view taller than the cap: at most `cap` rows, from the first in view
    w = contactPictureRows(200, 10, 150, 4, 48);
    size_t on = 0;
    for (bool b : w) on += b ? 1 : 0;
    CHECK(on == 48 && w[6] && w[53] && !w[54] && !w[5]);
    // a stale layout past the end (the list just got shorter): clamped, no out-of-range row
    w = contactPictureRows(10, 30, 40, 4, 48);
    CHECK(w.size() == 10);
    w = contactPictureRows(0, 0, 5, 4, 48);
    CHECK(w.empty());
    // last before first (no row in view): treated as no layout
    w = contactPictureRows(60, 20, 10, 4, 48);
    CHECK(w[0] && w[47] && !w[48]);
}

int main()
{
    column();
    marks();
    selection();
    textSelection();
    emoji();
    contacts();
    contactPictures();
    ordering();
    typing();
    shortcodes();
    requests();
    scrolling();
    escLadder();
    if (failures)
        std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
