// #703 Tests for indra/newview/ssnewuichatfind.h: finding words in a conversation (the Chat panel's find
// bar): case folding, the matches in a line's name and text, the count's label, Enter / Shift+Enter
// stepping, where the log scrolls to show a match, keeping the current match as the history changes, and
// the bounded loading of older messages. Built by scripts/check/checks/newui_chatfind.py, with and
// without -ffast-math.
#include "ssnewuichatfind.h"

#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using namespace ssfind;

static void folding()
{
    CHECK(fold(fromUtf8("Hello World")) == fromUtf8("hello world"));
    // Latin-1, Greek, Cyrillic capitals fold; the multiplication sign does not
    CHECK(fold(fromUtf8("ÀÉÎÕÜ")) == fromUtf8("àéîõü"));
    CHECK(fold(fromUtf8("×")) == fromUtf8("×"));
    CHECK(fold(fromUtf8("ΑΒΓ")) == fromUtf8("αβγ"));
    CHECK(fold(fromUtf8("ПРИВЕТ Ё")) == fromUtf8("привет ё"));
    // an emoji is one code point, kept
    CHECK(fromUtf8("a\xF0\x9F\x98\x80" "b").size() == 3);
    // a broken sequence is a replacement character, never a crash or a skipped tail
    CHECK(fromUtf8("a\xE2\x82").size() == 2);
    CHECK(fromUtf8("a\xE2\x82").back() == U'\xFFFD');
}

static void matches()
{
    std::vector<int> at;
    occurrences(fold(fromUtf8("Ana and anabel, ANA")), fold(fromUtf8("ana")), at);
    CHECK((at == std::vector<int>{ 0, 8, 16 }));
    // non-overlapping, left to right
    occurrences(fold(fromUtf8("aaaa")), fold(fromUtf8("aa")), at);
    CHECK((at == std::vector<int>{ 0, 2 }));
    // nothing to find, or nothing to look in
    occurrences(fold(fromUtf8("abc")), std::u32string(), at);
    CHECK(at.empty());
    occurrences(std::u32string(), fold(fromUtf8("a")), at);
    CHECK(at.empty());
    // a line's matches: its name first, then its text (the order the boxes and the current match use)
    CHECK(lineHits(fold(fromUtf8("Ada Lovelace")), fold(fromUtf8("ada said ADA")), fold(fromUtf8("ada"))) == 3);
    CHECK(lineHits(std::u32string(), fold(fromUtf8("nothing here")), fold(fromUtf8("ada"))) == 0);
    // a query of spaces finds nothing (it is not a search yet)
    CHECK(query(fromUtf8("   ")).empty());
    CHECK(query(fromUtf8("  Ada ")) == fold(fromUtf8("ada")));
}

static void counting()
{
    // no query: no label; a query with no match says so; otherwise "n of N", the newest match 1
    CHECK(label(-1, 0, false).empty());
    CHECK(label(-1, 0, true) == "No matches");
    CHECK(label(11, 12, true) == "1 of 12");
    CHECK(label(9, 12, true) == "3 of 12");
    CHECK(label(0, 12, true) == "12 of 12");
    // Enter: the next older (towards index 0), wrapping; Shift+Enter: newer
    CHECK(step(11, 12, true) == 10);
    CHECK(step(0, 12, true) == 11);
    CHECK(step(11, 12, false) == 0);
    CHECK(step(3, 12, false) == 4);
    CHECK(step(-1, 0, true) == -1);
    CHECK(step(-1, 5, true) == 4); // none current yet: the newest
    CHECK(step(-1, 5, false) == 4);
    // the newest match is the one nearest the bottom
    std::vector<Hit> hits = { { 10, 0, 0 }, { 12, 2, 0 }, { 12, 2, 1 }, { 20, 7, 0 } };
    CHECK(newest(hits) == 3);
    CHECK(newest({}) == -1);
}

static void scrolling()
{
    // the match's message with up to `context` newer ones under it
    CHECK(backFor(99, 100, 3) == 0);   // the newest: at the bottom
    CHECK(backFor(97, 100, 3) == 0);   // within the last few: the bottom still
    CHECK(backFor(50, 100, 3) == 46);  // 49 newer, 3 of them kept under it
    CHECK(backFor(0, 100, 3) == 96);
    CHECK(backFor(0, 1, 3) == 0);
    CHECK(backFor(5, 0, 3) == 0);      // (no history: nothing hidden)
    CHECK(backFor(500, 100, 3) == 0);  // (a stale position: the bottom)
}

static void keeping()
{
    const std::vector<Hit> was = { { 10, 0, 0 }, { 12, 2, 0 }, { 12, 2, 1 }, { 20, 7, 0 } };
    // the same match (its line and place in it) stays current when lines come in or the query is retyped
    const std::vector<Hit> now = { { 10, 0, 0 }, { 12, 2, 0 }, { 12, 2, 1 }, { 20, 7, 0 }, { 25, 9, 0 } };
    CHECK(keep(was, 2, now) == 2);
    // gone: the newest
    const std::vector<Hit> fewer = { { 10, 0, 0 }, { 20, 7, 0 } };
    CHECK(keep(was, 2, fewer) == 1);
    CHECK(keep(was, -1, now) == 4);
    CHECK(keep(was, 2, {}) == -1);
    // older messages loaded in: the newest match among them (indices below `below`), else as before
    const std::vector<Hit> loaded = { { 3, 0, 0 }, { 5, 2, 0 }, { 10, 4, 0 }, { 20, 9, 0 } };
    CHECK(newestBelow(loaded, 10) == 1);
    CHECK(newestBelow(loaded, 3) == -1);
}

static void older()
{
    // a page at a time, never past the cap
    CHECK(olderPage(0) == kOlderPage);
    CHECK(olderPage(kOlderMax - 10) == 10);
    CHECK(olderPage(kOlderMax) == 0);
    CHECK(olderPage(kOlderMax + 5) == 0);
    // offered while the disk has more, nothing is loading and the cap is not reached
    CHECK(offerOlder(true, false, false, 0));
    CHECK(!offerOlder(false, false, false, 0));  // nothing older on disk
    CHECK(!offerOlder(true, true, false, 0));    // a page is loading
    CHECK(!offerOlder(true, false, true, 0));    // no query
    CHECK(!offerOlder(true, false, false, kOlderMax));
}

int main()
{
    folding();
    matches();
    counting();
    scrolling();
    keeping();
    older();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("chat find: all tests pass\n");
    return 0;
}
