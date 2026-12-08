// #703 Tests for the item previews' pure rules (indra/newview/ssnewuipreviewrules.h; board r6 "Item previews"):
// the description and line cleaning, the animation's two buttons and Details, the window's fitted height.
#include "ssnewuipreviewrules.h"

#include <cstdio>
#include <cstring>
#include <limits>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
using namespace sspreview;

void shared()
{
    expect(cleanDescription("Flops over, stays down") == "Flops over, stays down", "a plain description is kept");
    expect(cleanDescription("a|b") == "ab", "no pipe (the classic prevalidator)");
    expect(cleanDescription("caf\xc3\xa9\tx") == "cafx", "printable ASCII only");
    expect(cleanDescription(std::string(200, 'x')).size() == kDescMaxBytes, "cut at 127 bytes");
    expect(cutBytes("/flop", 31) == "/flop", "a short trigger is kept");
    expect(cutBytes(std::string(40, 'a'), 31).size() == 31, "a trigger is cut at 31 bytes");
    // 30 ASCII bytes then a two-byte letter: the letter would straddle byte 31, so it goes
    expect(cutBytes(std::string(30, 'a') + "\xc3\xa9", 31) == std::string(30, 'a'), "never cut inside a letter");
    expect(cutBytes(std::string(29, 'a') + "\xc3\xa9" + "b", 31) == std::string(29, 'a') + "\xc3\xa9", "a whole letter at the end stays");
}

void animation()
{
    // pressing a button while nothing plays starts it
    PressResult r = press(Play::None, Play::World);
    expect(!r.stopFirst && r.start == Play::World && r.after == Play::World, "Play for everyone starts in world");
    r = press(Play::None, Play::Local);
    expect(!r.stopFirst && r.start == Play::Local && r.after == Play::Local, "Play just for me starts locally");
    // the same button again: Stop
    r = press(Play::World, Play::World);
    expect(r.stopFirst && r.start == Play::None && r.after == Play::None, "the playing button is Stop");
    r = press(Play::Local, Play::Local);
    expect(r.stopFirst && r.start == Play::None && r.after == Play::None, "Stop just for me");
    // the other button stays usable: it stops what plays and starts its own
    r = press(Play::World, Play::Local);
    expect(r.stopFirst && r.start == Play::Local && r.after == Play::Local, "switching to just for me stops the in-world play first");
    r = press(Play::Local, Play::World);
    expect(r.stopFirst && r.start == Play::World && r.after == Play::World, "switching to everyone stops the local play first");
    expect(press(Play::World, Play::None).after == Play::World && !press(Play::World, Play::None).stopFirst, "no button: nothing changes");

    expect(showsStop(Play::World, Play::World) && !showsStop(Play::World, Play::Local), "only the pressed button shows Stop");
    expect(!showsStop(Play::None, Play::World) && !showsStop(Play::None, Play::Local), "stopped: both play");
    expect(!showsStop(Play::None, Play::None), "no button never shows Stop");

    Motion m;
    m.known = true; m.priority = 4; m.length = 2.4f; m.easeIn = 0.8f; m.easeOut = 0.8f; m.loops = false; m.joints = 31;
    const std::vector<Stat> d = details(m);
    expect(d.size() == 6, "six numbers, as classic's Advanced");
    expect(d[0] == Stat{ "Priority", "4" } && d[1] == Stat{ "Length", "2.40 s" }, "priority and length (two decimals, a unit)");
    expect(d[2] == Stat{ "Ease in", "0.80 s" } && d[3] == Stat{ "Ease out", "0.80 s" }, "ease in and out");
    expect(d[4] == Stat{ "Loops", "No" } && d[5] == Stat{ "Joints", "31" }, "loops and joints");
    m.loops = true;
    expect(details(m)[4].value == "Yes", "a looping animation says Yes");
    m.length = std::numeric_limits<float>::quiet_NaN();
    expect(details(m)[1].value == "0.00 s", "never nan");
    const std::vector<Stat> u = details(Motion());
    expect(u[0].value == "-" && u[5].value == "-", "unknown until the motion exists");
    DetailWords w;
    w.priority = "Priorite"; w.seconds = "sec";
    expect(details(m, w)[0].label == "Priorite" && details(m, w)[2].value == "0.80 sec", "the words come from the strings");

    expect(fitHeight(120.f, kAnimMinH) == kAnimMinH, "never under the minimum");
    expect(fitHeight(200.4f, kAnimMinH) == 217.f, "the content plus the 16 dp inset, whole dp");
    expect(fitHeight(std::numeric_limits<float>::quiet_NaN(), kAnimMinH) == kAnimMinH, "no layout yet: the minimum");
}
void sound()
{
    expect(everyoneFilled(false, false) && !everyoneFilled(false, true) && !everyoneFilled(true, false), "the filled button is the one at rest");
    expect(clock(0, 44100) == "0.00", "the start");
    expect(clock(6173, 44100) == "0.13" && clock(6174, 44100) == "0.14", "hundredths rounded down (0.14 s not reached)");
    expect(clock(16316, 44100) == "0.36", "0.37 s not reached yet");
    expect(clock(16317 + 100, 44100) == "0.37", "0.37 s");
    expect(clock(44100 * 62 + 22050, 44100) == "1:02.50", "a minute and more: m:ss.cc");
    expect(clock(100, 0) == "0.00", "no rate: 0.00");
    expect(timeLine(6174 + 441, 16317 + 100, 44100) == "0.15 / 0.37", "current / length");
    expect(fractionAt(0, 0) == 0.f && fractionAt(50, 100) == 0.5f && fractionAt(200, 100) == 1.f, "the playhead's place");
    expect(frameAt(0.5f, 100) == 50 && frameAt(1.f, 100) == 99 && frameAt(-1.f, 100) == 0 && frameAt(0.5f, 0) == 0, "a place seeks to a frame");
    expect(frameAt(std::numeric_limits<float>::quiet_NaN(), 100) == 0, "never nan");
    expect(placeAt(50.f, 200.f) == 0.25f && placeAt(-5.f, 200.f) == 0.f && placeAt(500.f, 200.f) == 1.f, "a click across the waveform");
    expect(placeAt(10.f, 0.f) == 0.f, "no width: the start");
    expect(barCount(418.f) == 104 && barCount(0.f) == 0 && barCount(std::numeric_limits<float>::quiet_NaN()) == 0, "a bar per 4 dp");
    expect(barHeight(0.f, 0.f) == kBarMin, "silence: the minimum");
    expect(barHeight(-1.f, 0.5f) == kWaveH - 12.f, "the loudest sample, either side");
    expect(barHeight(0.f, 2.f) == kWaveH - 12.f, "never over the well");
    expect(waveNote(SoundState::Ready).empty() && waveNote(SoundState::NoSound).empty(), "ready: the bars, no words");
    expect(waveNote(SoundState::Loading) == "Loading..." && waveNote(SoundState::Blocked) == "Blocked", "the classic player's states");
}
GStep anim(const char* name, bool stop = false)
{
    GStep s;
    s.kind = StepKind::Animation; s.name = name; s.stop = stop;
    return s;
}
GStep snd(const char* name)
{
    GStep s;
    s.kind = StepKind::Sound; s.name = name;
    return s;
}
GStep chat(const char* text)
{
    GStep s;
    s.kind = StepKind::Chat; s.text = text;
    return s;
}
GStep wait(float seconds, unsigned flags)
{
    GStep s;
    s.kind = StepKind::Wait; s.seconds = seconds; s.flags = flags;
    return s;
}

void gesture()
{
    // the board's gesture: two together, a 0.5 s wait, two together
    std::vector<GStep> g = { anim("OP Ragdoll"), snd("Peter 8-bit squeek4"), wait(0.5f, kWaitTime), snd("Peter 8-bit squeek4"),
                             snd("Peter 8-bit squeek4") };
    std::vector<Block> b = layout(g);
    expect(b.size() == 3 && !b[0].wait && b[1].wait && !b[2].wait, "group, wait, group");
    expect(b[0].steps == std::vector<int>({ 0, 1 }) && b[2].steps == std::vector<int>({ 3, 4 }) && b[1].index == 2, "their steps");
    expect(startText(b[0]) == "0.0 s" && startText(b[2]) == "0.5 s", "each group's start time");
    expect(groupCount(b) == 2 && stepsCaption(5, 2) == "5 steps \xC2\xB7 2 groups", "5 steps, 2 groups");
    expect(stepsCaption(1, 1) == "1 step \xC2\xB7 1 group", "one of each");
    expect(waitText(g[2]) == "Wait 0.5 s", "a timed wait");
    expect(stepKey(g[0]) == "Start" && stepValue(g[0]) == "OP Ragdoll" && stepKey(anim("x", true)) == "Stop", "an animation row");
    expect(stepKey(g[1]) == "Sound" && stepKey(chat("hi")) == "Chat" && stepValue(chat("hi")) == "hi", "sound and chat rows");
    expect(stepValue(anim("")) == "None" && stepValue(chat("")) == "None", "nothing chosen yet: None");

    // waits: leading, consecutive, trailing; times add up until a wait for animations or a key
    g = { wait(1.f, kWaitTime), anim("a"), wait(0.f, kWaitAnims), wait(2.f, kWaitTime), chat("hi"), wait(0.f, 0) };
    b = layout(g);
    expect(b.size() == 6 && b[0].wait && !b[1].wait && b[2].wait && b[3].wait && !b[4].wait && b[5].wait, "a divider per wait, no empty groups");
    expect(startText(b[1]) == "1.0 s", "after a leading wait");
    expect(startText(b[4]).empty(), "after a wait for animations: no start time");
    expect(waitText(g[2]) == "Wait until animations are done" && waitText(g[5]) == "Wait", "the other waits' words");
    GStep both = wait(0.5f, kWaitTime | kWaitAnims);
    expect(waitText(both) == "Wait 0.5 s", "time and animations: the time is what runs");
    expect(waitText(wait(0.5f, kWaitKey)) == "Wait until the key is released", "the key");
    expect(waitText(wait(0.5f, kWaitKey | kWaitTime)) == "Wait until the key is released, then 0.5 s", "the key, then the time");
    expect(startText(layout({ wait(1.f, kWaitTime | kWaitKey), chat("x") })[1]).empty(), "after a key wait: unknown");
    expect(layout({}).empty() && groupCount(layout({})) == 0, "no steps: nothing drawn");

    // moving
    std::vector<int> v = { 0, 1, 2, 3 };
    expect(moveItem(v, 3, 1) && v == std::vector<int>({ 0, 3, 1, 2 }), "a step moves to its new place");
    expect(!moveItem(v, 0, 0) && !moveItem(v, -1, 2) && !moveItem(v, 0, 9), "nowhere to go: nothing moves");
    expect(upFrom(0) == -1 && upFrom(2) == 1 && downFrom(3, 4) == -1 && downFrom(1, 4) == 2 && downFrom(-1, 4) == -1, "Alt+Up / Alt+Down");
    const std::vector<float> mids = { 10.f, 40.f, 70.f, 100.f };
    expect(dropIndex(mids, 5.f, 2) == 0 && dropIndex(mids, 55.f, 0) == 1 && dropIndex(mids, 85.f, 0) == 2, "dragged between rows");
    expect(dropIndex(mids, 200.f, 1) == 3 && dropIndex(mids, 72.f, 2) == 2, "past the end; still over itself");
    expect(dropIndex(mids, std::numeric_limits<float>::quiet_NaN(), 1) == 1 && dropIndex(mids, 5.f, 7) == 7, "never nan, never out of range");

    // the wait's settings
    expect(waitMode(kWaitTime | kWaitAnims) == WaitMode::Time && waitMode(kWaitAnims) == WaitMode::Anims && waitMode(kWaitKey) == WaitMode::None,
           "the mode is what runs");
    expect(withMode(kWaitAnims | kWaitKey, WaitMode::Time) == (kWaitTime | kWaitKey), "Time: the time, the key kept");
    expect(withMode(kWaitTime, WaitMode::Anims) == kWaitAnims && withMode(kWaitTime, WaitMode::None) == 0u, "the other modes");
    expect(withKey(kWaitTime, true) == (kWaitTime | kWaitKey) && withKey(kWaitTime | kWaitKey, false) == kWaitTime, "the key release switch");
    expect(waitSeconds("0.5") == 0.5f && waitSeconds("1,5") == 1.5f && waitSeconds("-3") == 0.f && waitSeconds("9999") == 3600.f, "0 to 3600 s");
    expect(waitSeconds("abc") == 0.f && waitSeconds("") == 0.f && waitSeconds("nan") == 0.f, "anything else: 0");

    // the shortcut
    KeyFacts f3;
    f3.allowed = true;
    expect(capture(f3, 0) == Capture::Accept && capture(f3, kMaskCtrl) == Capture::Accept && capture(f3, kMaskShift) == Capture::Accept,
           "a key alone, with Ctrl or with Shift");
    expect(capture(f3, kMaskAlt) == Capture::Refuse && capture(f3, kMaskCtrl | kMaskShift) == Capture::Refuse, "never Alt, never two modifiers");
    KeyFacts f10 = f3;
    f10.f10 = true;
    expect(capture(f10, 0) == Capture::Accept && capture(f10, kMaskCtrl) == Capture::Refuse, "never Ctrl+F10 (the menu)");
    KeyFacts shift;
    shift.modifier = true;
    expect(capture(shift, kMaskShift) == Capture::Wait, "a modifier alone waits for the key");
    KeyFacts esc;
    esc.escape = true;
    esc.allowed = true;
    expect(capture(esc, 0) == Capture::Cancel, "Esc leaves the field");
    KeyFacts odd;
    expect(capture(odd, 0) == Capture::Refuse, "a key the classic list lacks");
    expect(keptMask(kMaskShift) == kMaskShift && keptMask(0) == 0u && keptMask(kMaskCtrl) == kMaskCtrl, "the modifier kept");
    expect(keycaps("F3", 0) == std::vector<std::string>({ "F3" }) && keycaps("K", kMaskCtrl) == std::vector<std::string>({ "Ctrl", "K" }), "keycaps");
    expect(keycaps("", kMaskCtrl).empty(), "no shortcut: no keycaps");

    // the editor's state
    EditFacts e;
    e.complete = true; e.modifiable = true; e.steps = 3; e.trigger = true;
    EditState st = editState(e);
    expect(st.fields && st.steps && st.replace && !st.save && st.preview && st.active, "loaded, nothing changed: Save off");
    e.dirty = true;
    expect(editState(e).save, "changed: Save on");
    e.modifiable = false;
    st = editState(e);
    expect(st.fields && !st.steps && st.save, "no modify: the trigger and keys still, not the steps");
    e.previewing = true;
    st = editState(e);
    expect(!st.fields && !st.steps && !st.save && !st.active && st.preview, "previewing: only Stop");
    e = EditFacts();
    e.steps = 2;
    st = editState(e);
    expect(!st.fields && !st.preview, "not loaded: nothing");
    e.complete = true; e.steps = 0;
    expect(!editState(e).preview && !editState(e).replace, "no steps: no Preview; no trigger: no Replace with");
    e.replace = true;
    expect(editState(e).replace, "a replacement left: it can be cleared");

    expect(onClose(false, false) == CloseStep::Close && onClose(true, true) == CloseStep::Close && onClose(true, false) == CloseStep::Ask,
           "unsaved changes ask");
    expect(after(0).save && after(0).close && !after(1).save && after(1).close && !after(2).save && !after(2).close, "Yes, No, Cancel");
}
} // namespace

int main()
{
    shared();
    animation();
    sound();
    gesture();
    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
