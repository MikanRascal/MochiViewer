// #703 The item previews' pure rules (board r6 "Item previews": P1 animation, P2 sound, P3 gesture): what the
// windows show and do, standard C++ only (tested by scripts/check/test_newui_previews.cpp). The controllers are
// ssnewuipreviews.cpp; the documents SSNewUIPreviewDocs (ssnewuipreviewdocs.h), their models ssnewuipreviewview.h.
//
// Shared: an item's description is edited in place when the item can be modified (the classic LLPreview's
// rule) and is cleaned as the classic line editor's prevalidator cleans it (printable ASCII, no '|', at most
// 127 bytes); a gesture's trigger and replacement are cut at the classic editors' 31 bytes, never inside a
// letter.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace sspreview
{
// ---- shared ----
// By its bits: -ffast-math and MSVC /fp:fast may fold std::isfinite to true.
inline bool finite(float v)
{
    std::uint32_t b = 0;
    std::memcpy(&b, &v, sizeof b);
    return (b & 0x7f800000u) != 0x7f800000u;
}

constexpr size_t kDescMaxBytes = 127; // floater_preview_*.xml: the desc editor's max_length_bytes

// The classic desc editor's text: LLTextValidate::validateASCIIPrintableNoPipe (printable ASCII, no '|'),
// cut at its 127 bytes.
inline std::string cleanDescription(const std::string& s)
{
    std::string out;
    for (const char c : s)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u >= 32 && u <= 126 && c != '|')
            out += c;
        if (out.size() == kDescMaxBytes)
            break;
    }
    return out;
}

// A line cut at `maxBytes` bytes, never inside a UTF-8 letter (the classic editors' max_length_bytes).
inline std::string cutBytes(const std::string& s, size_t maxBytes)
{
    if (s.size() <= maxBytes)
        return s;
    size_t n = maxBytes;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80)
        --n; // s[n] continues a letter: cut before the letter starts
    return s.substr(0, n);
}

// ---- P1 animation ----
// Who sees it play: nobody (stopped), everyone (in world: the agent's animation request), just you (the local
// motion on your avatar).
enum class Play
{
    None,
    World,
    Local
};

// A press on one of the two buttons (`pressed` World or Local) while `now` plays. Pressing the one playing
// stops it; pressing the other stops what plays and starts that one ("The other button stays usable").
struct PressResult
{
    bool stopFirst = false; // stop the motion and the in-world request first (classic's stop)
    Play start     = Play::None; // then start this (None: nothing)
    Play after     = Play::None; // what plays afterwards
};
inline PressResult press(Play now, Play pressed)
{
    PressResult r;
    if (pressed == Play::None)
    {
        r.after = now;
        return r;
    }
    if (now == pressed)
    {
        r.stopFirst = true;
        return r;
    }
    r.stopFirst = now != Play::None;
    r.start     = pressed;
    r.after     = pressed;
    return r;
}

// Each button shows Stop while its own play runs, in its own place (board P1: where it sits says who sees it).
inline bool showsStop(Play now, Play button) { return button != Play::None && now == button; }

// The Details fold's numbers (LLPreviewAnim::showAdvanced's): priority, length, ease in, ease out, loops, joints.
struct Motion
{
    bool  known    = false; // the motion exists (createMotion gave one)
    int   priority = 0;
    float length = 0.f, easeIn = 0.f, easeOut = 0.f;
    bool  loops  = false;
    int   joints = 0;
};
struct Stat
{
    std::string label, value;
    bool operator==(const Stat& o) const { return label == o.label && value == o.value; }
};
struct DetailWords
{
    std::string priority = "Priority", length = "Length", easeIn = "Ease in", easeOut = "Ease out", loops = "Loops",
                joints = "Joints", yes = "Yes", no = "No", seconds = "s";
};
inline std::string seconds2(float s, const std::string& unit)
{
    if (!finite(s) || s < 0.f)
        s = 0.f;
    char b[48];
    std::snprintf(b, sizeof(b), "%.2f %s", double(s), unit.c_str());
    return b;
}
// In reading order, two to a line (Priority | Length, Ease in | Ease out, Loops | Joints); "-" while unknown.
inline std::vector<Stat> details(const Motion& m, const DetailWords& w = DetailWords())
{
    const std::string unknown = "-";
    return { { w.priority, m.known ? std::to_string(m.priority) : unknown },
             { w.length, m.known ? seconds2(m.length, w.seconds) : unknown },
             { w.easeIn, m.known ? seconds2(m.easeIn, w.seconds) : unknown },
             { w.easeOut, m.known ? seconds2(m.easeOut, w.seconds) : unknown },
             { w.loops, m.known ? (m.loops ? w.yes : w.no) : unknown },
             { w.joints, m.known ? std::to_string(m.joints) : unknown } };
}

// Window sizes (dp): the board's widths; the height follows the content (a window that fits what it shows).
constexpr float kAnimW = 380.f, kAnimMinH = 150.f;
// The window's height for content `contentDp` tall below its top (header included) and a 16 dp bottom inset,
// never under its minimum.
inline float fitHeight(float contentDp, float minH, float insetDp = 16.f)
{
    if (!finite(contentDp) || contentDp <= 0.f)
        return minH;
    return std::max(minH, std::ceil(contentDp + insetDp));
}

// ---- P2 sound ----
// The play buttons: "Play for everyone" (the sound triggered in world once, at full volume, as classic's Play)
// is the filled one while nothing plays here; "Play just for me" (the local player) is Stop while it plays.
// The same rule draws the animation's (both drawings of board r6: the filled button is the one at rest).
inline bool everyoneFilled(bool worldStop, bool localStop) { return !worldStop && !localStop; }

// A time inside the waveform: seconds with hundredths under a minute ("0.14"), minutes after ("1:02.50"),
// rounded down (a playhead never shows a time it has not reached); rate 0 shows 0.00.
inline std::string clock(std::uint32_t frames, std::uint32_t rate)
{
    const std::uint64_t cs = rate ? std::uint64_t(frames) * 100u / rate : 0u; // hundredths
    char b[32];
    if (cs < 6000u)
        std::snprintf(b, sizeof(b), "%u.%02u", unsigned(cs / 100u), unsigned(cs % 100u));
    else
        std::snprintf(b, sizeof(b), "%u:%02u.%02u", unsigned(cs / 6000u), unsigned((cs / 100u) % 60u), unsigned(cs % 100u));
    return b;
}
// "current / length"
inline std::string timeLine(std::uint32_t cursor, std::uint32_t frames, std::uint32_t rate)
{
    return clock(cursor, rate) + " / " + clock(frames, rate);
}
// The playhead's place, 0..1, for `frame` of a clip `frames` long.
inline float fractionAt(std::uint32_t frame, std::uint32_t frames)
{
    return frames ? std::min(1.f, float(frame) / float(frames)) : 0.f;
}
// The frame a place seeks to (the last frame at most, so a seek to the very end still plays it).
inline std::uint32_t frameAt(float fraction, std::uint32_t frames)
{
    if (!frames)
        return 0;
    if (!finite(fraction) || fraction <= 0.f)
        return 0;
    const std::uint32_t f = std::uint32_t(std::min(1.f, fraction) * float(frames));
    return std::min(f, frames - 1);
}
// A click or drag at `xDp` across a waveform `wDp` wide: the place, 0..1.
inline float placeAt(float xDp, float wDp)
{
    if (!finite(xDp) || !finite(wDp) || wDp <= 0.f)
        return 0.f;
    return std::max(0.f, std::min(1.f, xDp / wDp));
}

// The waveform: one bar per 4 dp (2 dp wide, round), centred, its height the column's loudest sample
// (-1..1) over the well's height less 6 dp above and below, never under 2 dp (a silent stretch is a dotted line).
constexpr float kSoundW = 440.f, kSoundMinH = 190.f, kWaveH = 64.f, kBarPitch = 4.f, kBarW = 2.f, kBarMin = 2.f;
inline int barCount(float waveDp)
{
    if (!finite(waveDp) || waveDp < kBarPitch)
        return 0;
    return std::min(400, int((waveDp - 2.f) / kBarPitch));
}
inline float barHeight(float low, float high, float wellDp = kWaveH)
{
    float a = std::max(std::fabs(finite(low) ? low : 0.f), std::fabs(finite(high) ? high : 0.f));
    a       = std::min(1.f, a);
    return std::max(kBarMin, std::round(a * (wellDp - 12.f)));
}

// What the waveform says instead of its bars while the sound cannot play (the classic player's states).
enum class SoundState
{
    NoSound,
    NoAudio,
    Blocked,
    Loading,
    Unavailable,
    Ready
};
struct SoundWords
{
    std::string noAudio = "Sound is off", blocked = "Blocked", loading = "Loading...", unavailable = "Not available";
};
inline std::string waveNote(SoundState s, const SoundWords& w = SoundWords())
{
    switch (s)
    {
    case SoundState::NoAudio: return w.noAudio;
    case SoundState::Blocked: return w.blocked;
    case SoundState::Loading: return w.loading;
    case SoundState::Unavailable: return w.unavailable;
    case SoundState::NoSound:
    case SoundState::Ready: break;
    }
    return std::string();
}

// ---- P3 gesture ----
// A step as the editor sees it (llmultigesture.h's four kinds; the wait flags are LLGestureStepWait's).
enum class StepKind
{
    Animation,
    Sound,
    Chat,
    Wait
};
constexpr unsigned kWaitTime = 0x01, kWaitAnims = 0x02, kWaitKey = 0x04; // WAIT_FLAG_TIME / _ALL_ANIM / _KEY_RELEASE
struct GStep
{
    StepKind    kind    = StepKind::Animation;
    bool        stop    = false; // an animation step that stops it (ANIM_FLAG_STOP)
    std::string name;            // the animation's or the sound's
    std::string text;            // the chat's
    float       seconds = 0.f;   // the wait's
    unsigned    flags   = 0;     // the wait's
};

// The list drawn the way it runs (board P3): steps between two waits happen together (a group, its start time
// when every wait before it is a plain time), and a wait is the divider between groups.
struct Block
{
    bool             wait  = false;
    int              index = -1;      // a wait: its step
    std::vector<int> steps;           // a group: its steps, in order
    bool             known = true;    // a group: its start time is known (no wait for animations or a key before it)
    float            at    = 0.f;     // ... and it is (seconds after the gesture starts)
};
inline std::vector<Block> layout(const std::vector<GStep>& steps)
{
    std::vector<Block> out;
    Block              group;
    bool               known = true;
    float              at    = 0.f;
    auto               flush = [&]()
    {
        if (group.steps.empty())
            return;
        out.push_back(group);
        group = Block();
    };
    for (int i = 0; i < int(steps.size()); ++i)
    {
        const GStep& s = steps[size_t(i)];
        if (s.kind != StepKind::Wait)
        {
            if (group.steps.empty())
            {
                group.known = known;
                group.at    = known ? at : 0.f;
            }
            group.steps.push_back(i);
            continue;
        }
        flush();
        Block w;
        w.wait  = true;
        w.index = i;
        out.push_back(w);
        // what the gesture manager does with it (llgesturemgr.cpp, STEP_WAIT): a key release first when the gesture
        // was started by its key, then the time if it has one, else the animations; neither: no wait
        if (s.flags & kWaitKey)
            known = false;
        if (s.flags & kWaitTime)
            at += std::max(0.f, finite(s.seconds) ? s.seconds : 0.f);
        else if (s.flags & kWaitAnims)
            known = false;
    }
    flush();
    return out;
}
inline int groupCount(const std::vector<Block>& blocks)
{
    int n = 0;
    for (const Block& b : blocks)
        n += b.wait ? 0 : 1;
    return n;
}

// The words of the list (strings.xml NewUIGesture*); [N] / [S] are filled in.
struct GestureWords
{
    std::string steps = "[N] steps", oneStep = "1 step", groups = "[N] groups", oneGroup = "1 group", sep = " \xC2\xB7 ";
    std::string start = "Start", stop = "Stop", sound = "Sound", chat = "Chat", none = "None";
    std::string wait = "Wait [S] s", waitAnims = "Wait until animations are done", waitNone = "Wait",
                waitKey = "Wait until the key is released", waitKeyTime = "Wait until the key is released, then [S] s",
                waitKeyAnims = "Wait until the key is released, then until animations are done";
    std::string at = "[S] s";
};
inline std::string fill(std::string s, const char* tag, const std::string& value)
{
    const std::string t(tag);
    for (size_t p = s.find(t); p != std::string::npos; p = s.find(t, p + value.size()))
        s.replace(p, t.size(), value);
    return s;
}
inline std::string seconds1(float s)
{
    if (!finite(s) || s < 0.f)
        s = 0.f;
    char b[32];
    std::snprintf(b, sizeof(b), "%.1f", double(s));
    return b;
}
// "5 steps · 2 groups"
inline std::string stepsCaption(int steps, int groups, const GestureWords& w = GestureWords())
{
    const std::string a = steps == 1 ? w.oneStep : fill(w.steps, "[N]", std::to_string(steps));
    const std::string b = groups == 1 ? w.oneGroup : fill(w.groups, "[N]", std::to_string(groups));
    return a + w.sep + b;
}
// A group's start time ("0.5 s"); nothing when a wait before it is for animations or a key.
inline std::string startText(const Block& b, const GestureWords& w = GestureWords())
{
    return b.known ? fill(w.at, "[S]", seconds1(b.at)) : std::string();
}
// A wait divider's words, by what the gesture manager waits for.
inline std::string waitText(const GStep& s, const GestureWords& w = GestureWords())
{
    const bool key = s.flags & kWaitKey, time = s.flags & kWaitTime, anims = s.flags & kWaitAnims;
    if (key)
        return time ? fill(w.waitKeyTime, "[S]", seconds1(s.seconds)) : anims ? w.waitKeyAnims : w.waitKey;
    if (time)
        return fill(w.wait, "[S]", seconds1(s.seconds));
    return anims ? w.waitAnims : w.waitNone;
}
// A step row's two words: what it does (Start / Stop, Sound, Chat) and to what (the name, the text; None).
inline std::string stepKey(const GStep& s, const GestureWords& w = GestureWords())
{
    switch (s.kind)
    {
    case StepKind::Animation: return s.stop ? w.stop : w.start;
    case StepKind::Sound: return w.sound;
    case StepKind::Chat: return w.chat;
    case StepKind::Wait: break;
    }
    return std::string();
}
inline std::string stepValue(const GStep& s, const GestureWords& w = GestureWords())
{
    const std::string& v = s.kind == StepKind::Chat ? s.text : s.name;
    return v.empty() ? w.none : v;
}

// Moving a step: Alt+Up / Alt+Down, the step's menu, a drag. The selection follows the step.
template <class T> bool moveItem(std::vector<T>& v, int from, int to)
{
    const int n = int(v.size());
    if (from < 0 || from >= n || to < 0 || to >= n || from == to)
        return false;
    T x = std::move(v[size_t(from)]);
    v.erase(v.begin() + from);
    v.insert(v.begin() + to, std::move(x));
    return true;
}
inline int upFrom(int index) { return index > 0 ? index - 1 : -1; }
inline int downFrom(int index, int count) { return index >= 0 && index + 1 < count ? index + 1 : -1; }
// A drag: the place the dragged row (`from`) goes to, among the rows whose middles were at `mids` (dp, in order)
// when the drag started, the pointer at `y`: after every other row whose middle is above the pointer.
inline int dropIndex(const std::vector<float>& mids, float y, int from)
{
    if (from < 0 || from >= int(mids.size()) || !finite(y))
        return from;
    int to = 0;
    for (int i = 0; i < int(mids.size()); ++i)
        if (i != from && mids[size_t(i)] < y)
            ++to;
    return to;
}
constexpr float kDragDp = 3.f; // a press moves a row past 3 dp (a click is not a drag)

// The wait's settings: its time or until the animations are done (the gesture manager reads the time first), and
// whether it waits for the key to be let go first.
enum class WaitMode
{
    Time,
    Anims,
    None
};
inline WaitMode waitMode(unsigned flags)
{
    return (flags & kWaitTime) ? WaitMode::Time : (flags & kWaitAnims) ? WaitMode::Anims : WaitMode::None;
}
inline unsigned withMode(unsigned flags, WaitMode m)
{
    flags &= ~(kWaitTime | kWaitAnims);
    return flags | (m == WaitMode::Time ? kWaitTime : m == WaitMode::Anims ? kWaitAnims : 0u);
}
inline unsigned withKey(unsigned flags, bool key) { return key ? (flags | kWaitKey) : (flags & ~kWaitKey); }
// The time typed (LLPreviewGesture::onCommitWait: 0 to 3600 s; a comma as the decimal mark too; anything else 0).
inline float waitSeconds(const std::string& typed)
{
    std::string t;
    for (const char c : typed)
        t += c == ',' ? '.' : c;
    // A number starts with a digit or '.' (after spaces and a sign): "nan" / "inf" are refused as text, since
    // -ffast-math folds any NaN / infinity test away.
    size_t p = t.find_first_not_of(" \t");
    if (p != std::string::npos && (t[p] == '+' || t[p] == '-'))
        ++p;
    if (p == std::string::npos || p >= t.size() || !((t[p] >= '0' && t[p] <= '9') || t[p] == '.'))
        return 0.f;
    char* end    = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    if (end == t.c_str())
        return 0.f;
    const float c = float(v < 0.0 ? 0.0 : v > 3600.0 ? 3600.0 : v);
    return finite(c) ? c : 0.f; // ("nan")
}
constexpr size_t kTriggerMaxBytes = 31, kReplaceMaxBytes = 31, kChatMaxBytes = 127, kWaitMaxBytes = 15;

// The shortcut: one field, press the keys. The classic choices: no modifier, Shift or Ctrl (never Alt, never two),
// a printable key or a named one (LLKeyboard's names), the mouse's side buttons (your own gestures only); never
// Ctrl+F10 (the menu's, SL-14139). Esc leaves the field; a modifier alone waits for the key.
enum class Capture
{
    Accept,
    Refuse,
    Cancel,
    Wait
};
constexpr unsigned kMaskCtrl = 0x01, kMaskAlt = 0x02, kMaskShift = 0x04; // MASK_CONTROL / MASK_ALT / MASK_SHIFT
struct KeyFacts
{
    bool modifier = false; // Shift, Ctrl or Alt itself
    bool escape   = false;
    bool f10      = false;
    bool allowed  = false; // printable ASCII or a named key (the classic key list)
};
inline Capture capture(const KeyFacts& k, unsigned mask)
{
    if (k.escape && !(mask & (kMaskCtrl | kMaskAlt | kMaskShift)))
        return Capture::Cancel;
    if (k.modifier)
        return Capture::Wait;
    if ((mask & kMaskAlt) || ((mask & kMaskCtrl) && (mask & kMaskShift)))
        return Capture::Refuse;
    if (k.f10 && (mask & kMaskCtrl))
        return Capture::Refuse;
    return k.allowed ? Capture::Accept : Capture::Refuse;
}
// The one modifier kept (Ctrl or Shift; classic's modifier list).
inline unsigned keptMask(unsigned mask) { return (mask & kMaskCtrl) ? kMaskCtrl : (mask & kMaskShift) ? kMaskShift : 0u; }
// The field's keycaps: the modifier's name first, then the key's ("Ctrl", "F3"); none when unset.
inline std::vector<std::string> keycaps(const std::string& keyName, unsigned mask, const std::string& ctrl = "Ctrl",
                                        const std::string& shift = "Shift")
{
    std::vector<std::string> out;
    if (keyName.empty())
        return out;
    if (mask & kMaskCtrl)
        out.push_back(ctrl);
    else if (mask & kMaskShift)
        out.push_back(shift);
    out.push_back(keyName);
    return out;
}

// The editor's state (LLPreviewGesture::refresh): while it previews, or the item has not loaded, nothing but
// Preview (Stop) works; the steps and the description need the item modifiable, the trigger, the shortcut and
// the controller button do not; Replace with works once there is a trigger (or a replacement to clear); Save once
// something changed; Preview once there is a step.
struct EditFacts
{
    bool complete = false, previewing = false, modifiable = false, dirty = false;
    int  steps    = 0;
    bool trigger  = false, replace = false;
};
struct EditState
{
    bool fields = false, steps = false, replace = false, save = false, preview = false, active = false;
};
inline EditState editState(const EditFacts& f)
{
    EditState s;
    const bool on = f.complete && !f.previewing;
    s.fields      = on;
    s.steps       = on && f.modifiable;
    s.replace     = on && (f.trigger || f.replace);
    s.save        = on && f.dirty;
    s.active      = on;
    s.preview     = f.previewing || (f.complete && f.steps > 0);
    return s;
}

// Closing with unsaved changes asks the classic question (SaveChanges: Yes, No, Cancel).
enum class CloseStep
{
    Close,
    Ask
};
inline CloseStep onClose(bool dirty, bool force) { return dirty && !force ? CloseStep::Ask : CloseStep::Close; }
struct AfterAnswer
{
    bool save = false, close = false;
};
inline AfterAnswer after(int option) // 0 Yes, 1 No, 2 Cancel
{
    AfterAnswer a;
    a.save  = option == 0;
    a.close = option == 0 || option == 1;
    return a;
}

constexpr float kGestureW = 440.f, kGestureH = 600.f, kGestureMinW = 360.f, kGestureMinH = 360.f;
} // namespace sspreview
