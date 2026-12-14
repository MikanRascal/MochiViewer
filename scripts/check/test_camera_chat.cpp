// Tests for indra/newview/sscamerachat.h: camera mode's chat line (#703, decision 9.2, boards 11 / 11b).
// Built and run by scripts/check/checks/camera_chat.py.
#include "sscamerachat.h"

#include <cstdio>
#include <limits>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using namespace sscamchat;

int main()
{
    // ---- the stream: count, fade, expiry, pause
    {
        Stream s;
        CHECK(s.shown().empty());
        for (std::uint64_t i = 1; i <= kMaxLines + 2; ++i)
            s.add(i);
        auto v = s.shown();
        CHECK(v.size() == kMaxLines);              // only the newest few
        CHECK(v.front().id == 3 && v.back().id == kMaxLines + 2); // oldest first
        CHECK(v.back().alpha == 1.0f);
        s.tick(kLife - kFade / 2, false);           // half way through the fade
        v = s.shown();
        CHECK(v.size() == kMaxLines);
        CHECK(v.back().alpha > 0.45f && v.back().alpha < 0.55f);
        s.tick(kFade, false);                       // past the life
        CHECK(s.shown().empty());
    }
    {   // fades in order: an older line leaves first
        Stream s;
        s.add(1);
        s.tick(10.0, false);
        s.add(2);
        s.tick(5.5, false);                         // 1 is 15.5 old (gone), 2 is 5.5
        auto v = s.shown();
        CHECK(v.size() == 1 && v[0].id == 2 && v[0].alpha == 1.0f);
    }
    {   // pointed at: nothing ages, nothing vanishes
        Stream s;
        s.add(1);
        s.tick(100.0, true);
        CHECK(s.shown().size() == 1 && s.shown()[0].alpha == 1.0f);
        s.tick(kLife + 1.0, false);
        CHECK(s.shown().empty());
    }
    {   // bad time steps never age a line or give nan
        Stream s;
        s.add(1);
        s.tick(-5.0, false);
        s.tick(std::numeric_limits<double>::quiet_NaN(), false);
        s.tick(std::numeric_limits<double>::infinity(), false);
        CHECK(s.shown().size() == 1 && s.shown()[0].alpha == 1.0f);
    }
    {   // clear
        Stream s;
        s.add(1);
        s.clear();
        CHECK(s.shown().empty());
    }
    // ---- which log lines are new
    CHECK(newCount(10, 10, 50) == 0);
    CHECK(newCount(10, 12, 50) == 2);
    CHECK(newCount(10, 12, 1) == 1);                // the log kept only one
    CHECK(newCount(0, 500, 200) == kMaxLines);      // never more than are shown
    CHECK(newCount(12, 10, 50) == 0);               // the log went backwards: nothing new
    // ---- key routing
    CHECK(route(false, false, Key::T, false) == Act::Open);
    CHECK(route(false, false, Key::T, true) == Act::Swallow);   // a held T is one press
    CHECK(route(false, true, Key::T, false) == Act::Swallow);   // the bar (and chat) is hidden
    CHECK(route(false, false, Key::Enter, false) == Act::None); // Enter is the shutter
    CHECK(route(false, false, Key::Esc, false) == Act::None);
    CHECK(route(false, false, Key::H, false) == Act::None);
    CHECK(route(false, false, Key::Other, false) == Act::None);
    CHECK(route(true, false, Key::Enter, false) == Act::Send);
    CHECK(route(true, false, Key::Enter, true) == Act::Swallow); // a held Enter sends once
    CHECK(route(true, false, Key::Esc, false) == Act::Close);
    CHECK(route(true, false, Key::T, false) == Act::Field);     // while open every key types
    CHECK(route(true, false, Key::H, false) == Act::Field);
    CHECK(route(true, false, Key::Other, false) == Act::Field);
    // ---- answering a conversation (the "To:" chip): Tab, Esc and Backspace in the open line
    CHECK(route(true, false, Key::Tab, false) == Act::Next);           // Tab: the next conversation
    CHECK(route(true, false, Key::Tab, true) == Act::Swallow);         // a held Tab is one step
    CHECK(route(true, false, Key::BackTab, false) == Act::Prev);       // Shift+Tab: the conversation before
    CHECK(route(true, false, Key::BackTab, false, true, true) == Act::Prev);
    CHECK(route(true, false, Key::BackTab, true) == Act::Swallow);
    CHECK(route(false, false, Key::BackTab, false) == Act::None);      // closed: not the line's
    CHECK(route(false, false, Key::Tab, false) == Act::None);          // closed: not the line's
    CHECK(route(false, false, Key::Backspace, false) == Act::None);
    CHECK(route(true, false, Key::Esc, false, true, true) == Act::Nearby);   // Esc on an empty line with a chip: back to nearby
    CHECK(route(true, false, Key::Esc, false, false, true) == Act::Close);   // with text: closes (text and chip stay)
    CHECK(route(true, false, Key::Esc, false, true, false) == Act::Close);   // nearby already: closes
    CHECK(route(true, false, Key::Esc, true, true, true) == Act::Swallow);
    CHECK(route(true, false, Key::Backspace, false, true, true) == Act::Nearby);  // Backspace on the empty chip
    CHECK(route(true, false, Key::Backspace, false, false, true) == Act::Field);  // with text: it deletes
    CHECK(route(true, false, Key::Backspace, true, true, true) == Act::Field);    // a held one never takes the chip
    CHECK(route(true, false, Key::Backspace, false, true, false) == Act::Field);
    CHECK(route(true, false, Key::Enter, false, true, true) == Act::Send);
    // ---- the field
    {
        Field f;
        CHECK(!f.open());
        f.begin();
        CHECK(f.open());
        f.set("hold still");
        CHECK(f.close() && !f.open());              // Esc: closes
        CHECK(f.text() == "hold still");            // ...and keeps what was typed
        f.begin();
        CHECK(f.text() == "hold still");
        std::string out;
        CHECK(f.send(out) && out == "hold still");  // Enter: sends
        CHECK(!f.open() && f.text().empty());       // ...closes, empty
    }
    {
        Field f;
        f.begin();
        f.set("   \t ");
        std::string out;
        CHECK(!f.send(out));                        // nothing to say: closes, sends nothing
        CHECK(!f.open());
        f.begin();
        f.set("  hi  ");
        CHECK(f.send(out) && out == "hi");          // trimmed
    }
    {   // a press on the picture and the bar leaving close the field, keeping the text
        Field f;
        f.begin();
        f.set("abc");
        CHECK(f.pressOutside(false) == false && f.open()); // a press on our own surface: stays
        CHECK(f.pressOutside(true) && !f.open() && f.text() == "abc");
        CHECK(f.pressOutside(true) == false);       // already closed
    }
    // ---- the character of the T that opened the line
    {
        OpenChar c;
        CHECK(!takeOpenChar(c, 1.0));               // nothing opened it
        opened(c, 1.0);
        CHECK(takeOpenChar(c, 1.02));               // its character: not typed
        CHECK(!takeOpenChar(c, 1.03));              // the next one is typed
        opened(c, 2.0);
        CHECK(!takeOpenChar(c, 2.5));               // no character came: later typing is typed
        opened(c, 3.0);
        CHECK(!takeOpenChar(c, 2.0));               // the clock went backwards
    }
    // ---- where the stack sits (dp from the bottom of the frame)
    CHECK(baseBottom(false) == 104.f);
    CHECK(baseBottom(true) == 198.f);
    CHECK(slotHeight() == 36.f);
    CHECK(onRight(true, false) && !onRight(true, true) && !onRight(false, false)); // rail open and docked left -> right
    if (failures == 0)
        std::printf("camera chat: all passed\n");
    return failures ? 1 : 0;
}
