/**
 * @file sscamerachat.h
 * @brief Camera mode's chat line (#703, decision 9.2, boards 11 / 11b), pure and host-tested
 *        (scripts/check/test_camera_chat.cpp): the stream's lines (count, fade, pause, which log lines
 *        are new: sschatstream.h, shared with the stream over the world), the key routing (T opens the
 *        line, Enter sends and closes it, Esc closes it, Tab answers the next conversation and Shift+Tab the one before, Esc on the
 *        empty line or Backspace on its empty "To:" chip goes back to nearby chat, every key types while
 *        it is open, a held key is one press; Tab / Shift+Tab / Esc are sschatfeed::lineKey's, shared with the
 *        Chat panel's line) and the field's state. What the lines are, their tags, the
 *        unread badge and where a line goes: sschatfeed.h (shared with the stream over the world).
 *        Standard headers only; nothing here touches the viewer.
 */

#ifndef SL_CAMERACHAT_H
#define SL_CAMERACHAT_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "sschatfeed.h"
#include "sschatstream.h"

namespace sscamchat
{
// The lines on show: the stream's rules, shared with the new interface's stream over the world
// (sschatstream.h): the newest five, about 15 s each, fading over the last second, ageing held while
// pointed at or typing; which log lines are new.
using ssstream::alphaOf;
using ssstream::finite;
using ssstream::kFade;
using ssstream::kLife;
using ssstream::kMaxLines;
using ssstream::newCount;
using ssstream::Stream;

enum class Key
{
    T,
    H,
    Enter,
    Esc,
    Tab,
    BackTab, // Shift+Tab
    Backspace,
    Other
};
enum class Act
{
    None,    // not the line's: camera mode goes on (Enter is the shutter, Esc leaves, H hides the bar)
    Open,    // T: open the line
    Send,    // Enter in the line: send and close
    Close,   // Esc in the line: close, keep the text (and where it goes)
    Field,   // any other key while the line is open: the field's (it types; nothing walks)
    Swallow, // taken, does nothing (a held key's repeats; T with the bar and chat hidden)
    Next,    // Tab in the line: the next conversation to answer (sschatfeed::Targets), nearby after the last
    Prev,    // Shift+Tab in the line: the one before (the same ring backwards)
    Nearby   // Esc on the empty line, or Backspace on its empty "To:" chip: back to nearby chat, the line open
};
// `empty`: nothing typed in the open line; `targeted`: it goes to a conversation (its "To:" chip shows).
inline Act route(bool fieldOpen, bool barHidden, Key k, bool repeat, bool empty = false, bool targeted = false)
{
    if (fieldOpen)
    {
        if (k == Key::Enter)
            return repeat ? Act::Swallow : Act::Send;
        // Tab / Shift+Tab / Esc: the chat line's keys, the Chat panel's too (sschatfeed::lineKey); never RmlUi's
        // focus step out of the line, and an Esc that is not the conversations' closes the line
        if (k == Key::Tab || k == Key::BackTab || k == Key::Esc)
        {
            const sschatfeed::LineKey lk = k == Key::Tab       ? sschatfeed::LineKey::Tab
                                         : k == Key::BackTab ? sschatfeed::LineKey::BackTab
                                                             : sschatfeed::LineKey::Esc;
            switch (sschatfeed::lineKey(lk, repeat, empty, targeted))
            {
                case sschatfeed::LineAct::Next: return Act::Next;
                case sschatfeed::LineAct::Prev: return Act::Prev;
                case sschatfeed::LineAct::Nearby: return Act::Nearby;
                case sschatfeed::LineAct::Swallow: return Act::Swallow;
                default: return Act::Close;
            }
        }
        if (k == Key::Backspace && !repeat && empty && targeted)
            return Act::Nearby; // (a held one only deletes: it never takes the chip as the text runs out)
        return Act::Field;
    }
    if (k == Key::T)
        return (repeat || barHidden) ? Act::Swallow : Act::Open;
    return Act::None;
}

// The one-line field. Closing keeps what was typed; sending clears it.
class Field
{
public:
    bool               open() const { return mOpen; }
    const std::string& text() const { return mText; }
    void               begin() { mOpen = true; }
    void               set(const std::string& t) { mText = t; }
    // Esc, and anything else that lets go without sending. True when it was open.
    bool close()
    {
        const bool was = mOpen;
        mOpen          = false;
        return was;
    }
    // Enter: `out` gets the trimmed line; false when there is nothing to say. Closes either way.
    bool send(std::string& out)
    {
        mOpen = false;
        const char*       ws = " \t\r\n";
        const std::size_t a  = mText.find_first_not_of(ws);
        if (a == std::string::npos)
        {
            mText.clear();
            return false;
        }
        out = mText.substr(a, mText.find_last_not_of(ws) - a + 1);
        mText.clear();
        return true;
    }
    // A press landed on the picture (true) or on one of our surfaces (false). True when it closed.
    bool pressOutside(bool onPicture) { return onPicture && close(); }

private:
    bool        mOpen = false;
    std::string mText;
};

// The press of T that opened the line also delivers its character (the viewer sends the key, then
// the character): the line must not type it. One character within a moment of the opening goes.
struct OpenChar
{
    double at    = -1.0;
    bool   armed = false;
};
inline void opened(OpenChar& s, double t)
{
    s.at    = t;
    s.armed = true;
}
inline bool takeOpenChar(OpenChar& s, double t)
{
    const bool take = s.armed && finite(t) && t - s.at >= 0.0 && t - s.at < 0.15;
    s.armed         = false;
    return take;
}

// Where the stack's bottom sits above the frame's bottom edge, in dp: above the bar and the
// thumbnails, and above the value strip and its hint row while Controls is open. The line has a
// slot of its own so the lines above do not move when it opens.
inline float baseBottom(bool controlsOpen) { return controlsOpen ? 198.f : 104.f; }
inline float slotHeight() { return 36.f; }
// To the right while the Photo Studio rail is open on the left.
inline bool onRight(bool railOpen, bool railOnRight) { return railOpen && !railOnRight; }
} // namespace sscamchat

#endif // SL_CAMERACHAT_H
