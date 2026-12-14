// #703 The item previews' data models (board r6: P1 animation "anim", P2 sound "sound", P3 gesture "gesture";
// SSNewUIPreviewDocs): what each document binds and the one event it sends. RmlUi only, no viewer code: the
// controllers (ssnewuipreviews.cpp) fill them from the viewer, the lab (rmluilab_newui.cpp) from a sample,
// through the same bind(), so the documents and both stay in step. Every word shown comes from strings.xml
// (the controllers fill the *Words members through LLTrans; the defaults here are the English, for the lab).
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Variant.h>

#include <functional>
#include <string>
#include <vector>

namespace sspreview
{
// The documents' one event: pvev('name', ...) with the mouse event (its button, where it was); a row's index first.
using Dispatch = ssparts::Dispatch; // (the window framework's one event: name, the arguments after it, the event)

struct StatCell
{
    std::string label, value;
    bool operator==(const StatCell& o) const { return label == o.label && value == o.value; }
};

// The words every preview shows (strings.xml NewUIPreview*).
struct Words
{
    std::string everyone = "Play for everyone", justMe = "Play just for me", stop = "Stop", desc = "Description",
                descHint = "Add a description", descNone = "No description", details = "Details";
};

// P1: the animation.
struct AnimView
{
    Words                 w;
    bool                  worldStop = false, localStop = false; // that button shows Stop (it plays)
    bool                  canPlay   = false;                    // the item is there
    std::string           desc;
    bool                  descEdit  = false; // modifiable: edited in place
    bool                  detailsOn = false; // the Details fold is open (remembered)
    std::vector<StatCell> stats;
};

// P2: the sound. The waveform's bars (their heights, dp) are drawn twice: muted, and in the accent inside the
// played part (a clip as wide as the playhead's place), so a moving playhead changes one width, not every bar.
struct Bar
{
    float h = 0.f; // dp, centred in the well, one every 4 dp
    bool operator==(const Bar& o) const { return h == o.h; }
};
struct SoundView
{
    Words            w;
    std::string      loopWord = "Loop just for me";
    bool             canWorld = false, canLocal = false; // the item is there and the audio runs / the sound is ready
    bool             localStop = false;                  // playing just for you: that button is Stop
    bool             loopOn    = false;
    bool             ready     = false; // the waveform, its playhead and the time show
    std::vector<Bar> bars;
    float            headPct = 0.f;  // the playhead, % across the waveform
    std::string      time    = "0.00 / 0.00", note;
    std::string      desc;
    bool             descEdit = false;
};

// P3: the gesture editor.
struct Opt
{
    std::string label, value;
    bool operator==(const Opt& o) const { return label == o.label && value == o.value; }
};
struct MenuRow
{
    std::string label;
    int         kind = 0; // the icon: 0 animation, 1 sound, 2 chat, 3 wait, -1 none
    bool        on   = true;
    bool operator==(const MenuRow& o) const { return label == o.label && kind == o.kind && on == o.on; }
};
struct StepRow
{
    int         index = 0, kind = 0; // its step; 0 animation, 1 sound, 2 chat
    std::string k, v;                // what it does, to what
    bool        sel = false;
    bool operator==(const StepRow& o) const { return index == o.index && kind == o.kind && k == o.k && v == o.v && sel == o.sel; }
};
struct StepBlock
{
    bool                 wait  = false;
    int                  index = -1; // a wait: its step
    std::string          text, at;   // a wait's words; a group's start time
    bool                 sel = false;
    std::vector<StepRow> rows;
    bool operator==(const StepBlock& o) const
    {
        return wait == o.wait && index == o.index && text == o.text && at == o.at && sel == o.sel && rows == o.rows;
    }
};
struct GestureUiWords
{
    std::string trigger = "Trigger", triggerHint = "/flop", replace = "Replace with", replaceHint = "Nothing", shortcut = "Shortcut",
                pressKeys = "Press keys", pressing = "Press a key", controller = "Controller button", steps = "Steps",
                together = "Together", add = "Add a step", remove = "Remove", active = "Active", preview = "Preview", save = "Save",
                start = "Start", stop = "Stop", time = "Time", untilAnims = "Until animations are done", seconds = "s",
                keyRelease = "Until the key is released", chatHint = "Chat to say", loading = "Loading...", empty = "No steps yet";
};
struct GestureView
{
    Words        w;
    GestureUiWords g;
    // the top
    std::string              trigger, replace, desc;
    bool                     descEdit = false;
    std::vector<std::string> keys;              // the shortcut's keycaps
    bool                     capturing = false; // the shortcut field waits for keys
    std::string              controller = "-1";
    std::vector<Opt>         controllerOpts;
    // what works now (sspreview::editState)
    bool fieldsOn = false, stepsOn = false, replaceOn = false, saveOn = false, previewOn = false, activeOn = false;
    // the steps
    std::string            caption;
    bool                   loading = true;
    std::vector<StepBlock> blocks;
    // the selected step's settings
    int              selKind = -1; // 0 animation, 1 sound, 2 chat, 3 wait
    bool             selStop = false;
    std::string      selAnim, selSound, selChat, waitSecs;
    std::vector<Opt> animOpts, soundOpts;
    int              waitMode = 0; // 0 time, 1 until animations, 2 neither
    bool             waitKey  = false;
    // the menus (Add a step, a step's own) are the window's context menu (decision 26); Add a step shows pressed while
    // its menu is the one open ("wmenuOn && addMenu")
    bool addMenu = false;
    // the footer
    bool active = false, previewing = false;
};

namespace detail
{
inline bool bindEvent(Rml::DataModelConstructor& m, const Dispatch& dispatch)
{
    return ssparts::bindEvent(m, "pvev", dispatch);

}
inline bool bindWords(Rml::DataModelConstructor& m, Words& w)
{
    bool ok = true;
    ok &= bool(m.Bind("wEveryone", &w.everyone));
    ok &= bool(m.Bind("wJustMe", &w.justMe));
    ok &= bool(m.Bind("wStop", &w.stop));
    ok &= bool(m.Bind("wDesc", &w.desc));
    ok &= bool(m.Bind("wDescHint", &w.descHint));
    ok &= bool(m.Bind("wDescNone", &w.descNone));
    ok &= bool(m.Bind("wDetails", &w.details));
    return ok;
}
} // namespace detail

inline bool bind(Rml::DataModelConstructor& m, AnimView& v, const Dispatch& dispatch)
{
    if (auto s = m.RegisterStruct<StatCell>())
    {
        s.RegisterMember("label", &StatCell::label);
        s.RegisterMember("value", &StatCell::value);
    }
    m.RegisterArray<std::vector<StatCell>>();
    bool ok = detail::bindWords(m, v.w);
    ok &= bool(m.Bind("worldStop", &v.worldStop));
    ok &= bool(m.Bind("localStop", &v.localStop));
    ok &= bool(m.Bind("canPlay", &v.canPlay));
    ok &= bool(m.Bind("desc", &v.desc));
    ok &= bool(m.Bind("descEdit", &v.descEdit));
    ok &= bool(m.Bind("detailsOn", &v.detailsOn));
    ok &= bool(m.Bind("stats", &v.stats));
    ok &= detail::bindEvent(m, dispatch);
    return ok;
}

inline bool bind(Rml::DataModelConstructor& m, SoundView& v, const Dispatch& dispatch)
{
    if (auto b = m.RegisterStruct<Bar>())
    {
        b.RegisterMember("h", &Bar::h);
    }
    m.RegisterArray<std::vector<Bar>>();
    bool ok = detail::bindWords(m, v.w);
    ok &= bool(m.Bind("wLoop", &v.loopWord));
    ok &= bool(m.Bind("canWorld", &v.canWorld));
    ok &= bool(m.Bind("canLocal", &v.canLocal));
    ok &= bool(m.Bind("localStop", &v.localStop));
    ok &= bool(m.Bind("loopOn", &v.loopOn));
    ok &= bool(m.Bind("ready", &v.ready));
    ok &= bool(m.Bind("bars", &v.bars));
    ok &= bool(m.Bind("headPct", &v.headPct));
    ok &= bool(m.Bind("time", &v.time));
    ok &= bool(m.Bind("note", &v.note));
    ok &= bool(m.Bind("desc", &v.desc));
    ok &= bool(m.Bind("descEdit", &v.descEdit));
    ok &= detail::bindEvent(m, dispatch);
    return ok;
}

inline bool bind(Rml::DataModelConstructor& m, GestureView& v, const Dispatch& dispatch)
{
    if (auto o = m.RegisterStruct<Opt>())
    {
        o.RegisterMember("label", &Opt::label);
        o.RegisterMember("value", &Opt::value);
    }
    if (auto r = m.RegisterStruct<MenuRow>())
    {
        r.RegisterMember("label", &MenuRow::label);
        r.RegisterMember("kind", &MenuRow::kind);
        r.RegisterMember("on", &MenuRow::on);
    }
    if (auto r = m.RegisterStruct<StepRow>())
    {
        r.RegisterMember("index", &StepRow::index);
        r.RegisterMember("kind", &StepRow::kind);
        r.RegisterMember("k", &StepRow::k);
        r.RegisterMember("v", &StepRow::v);
        r.RegisterMember("sel", &StepRow::sel);
    }
    m.RegisterArray<std::vector<StepRow>>();
    if (auto b = m.RegisterStruct<StepBlock>())
    {
        b.RegisterMember("wait", &StepBlock::wait);
        b.RegisterMember("index", &StepBlock::index);
        b.RegisterMember("text", &StepBlock::text);
        b.RegisterMember("at", &StepBlock::at);
        b.RegisterMember("sel", &StepBlock::sel);
        b.RegisterMember("rows", &StepBlock::rows);
    }
    m.RegisterArray<std::vector<StepBlock>>();
    m.RegisterArray<std::vector<Opt>>();
    m.RegisterArray<std::vector<MenuRow>>();
    m.RegisterArray<std::vector<std::string>>();
    bool ok = detail::bindWords(m, v.w);
    ok &= bool(m.Bind("gTrigger", &v.g.trigger));
    ok &= bool(m.Bind("gTriggerHint", &v.g.triggerHint));
    ok &= bool(m.Bind("gReplace", &v.g.replace));
    ok &= bool(m.Bind("gReplaceHint", &v.g.replaceHint));
    ok &= bool(m.Bind("gShortcut", &v.g.shortcut));
    ok &= bool(m.Bind("gPressKeys", &v.g.pressKeys));
    ok &= bool(m.Bind("gPressing", &v.g.pressing));
    ok &= bool(m.Bind("gController", &v.g.controller));
    ok &= bool(m.Bind("gSteps", &v.g.steps));
    ok &= bool(m.Bind("gTogether", &v.g.together));
    ok &= bool(m.Bind("gAdd", &v.g.add));
    ok &= bool(m.Bind("gRemove", &v.g.remove));
    ok &= bool(m.Bind("gActive", &v.g.active));
    ok &= bool(m.Bind("gPreview", &v.g.preview));
    ok &= bool(m.Bind("gSave", &v.g.save));
    ok &= bool(m.Bind("gStart", &v.g.start));
    ok &= bool(m.Bind("gStop", &v.g.stop));
    ok &= bool(m.Bind("gTime", &v.g.time));
    ok &= bool(m.Bind("gUntilAnims", &v.g.untilAnims));
    ok &= bool(m.Bind("gSeconds", &v.g.seconds));
    ok &= bool(m.Bind("gKeyRelease", &v.g.keyRelease));
    ok &= bool(m.Bind("gChatHint", &v.g.chatHint));
    ok &= bool(m.Bind("gLoading", &v.g.loading));
    ok &= bool(m.Bind("gEmpty", &v.g.empty));
    ok &= bool(m.Bind("trigger", &v.trigger));
    ok &= bool(m.Bind("replace", &v.replace));
    ok &= bool(m.Bind("desc", &v.desc));
    ok &= bool(m.Bind("descEdit", &v.descEdit));
    ok &= bool(m.Bind("keys", &v.keys));
    ok &= bool(m.Bind("capturing", &v.capturing));
    ok &= bool(m.Bind("controller", &v.controller));
    ok &= bool(m.Bind("controllerOpts", &v.controllerOpts));
    ok &= bool(m.Bind("fieldsOn", &v.fieldsOn));
    ok &= bool(m.Bind("stepsOn", &v.stepsOn));
    ok &= bool(m.Bind("replaceOn", &v.replaceOn));
    ok &= bool(m.Bind("saveOn", &v.saveOn));
    ok &= bool(m.Bind("previewOn", &v.previewOn));
    ok &= bool(m.Bind("activeOn", &v.activeOn));
    ok &= bool(m.Bind("caption", &v.caption));
    ok &= bool(m.Bind("loading", &v.loading));
    ok &= bool(m.Bind("blocks", &v.blocks));
    ok &= bool(m.Bind("selKind", &v.selKind));
    ok &= bool(m.Bind("selStop", &v.selStop));
    ok &= bool(m.Bind("selAnim", &v.selAnim));
    ok &= bool(m.Bind("selSound", &v.selSound));
    ok &= bool(m.Bind("selChat", &v.selChat));
    ok &= bool(m.Bind("waitSecs", &v.waitSecs));
    ok &= bool(m.Bind("animOpts", &v.animOpts));
    ok &= bool(m.Bind("soundOpts", &v.soundOpts));
    ok &= bool(m.Bind("waitMode", &v.waitMode));
    ok &= bool(m.Bind("waitKey", &v.waitKey));
    ok &= bool(m.Bind("addMenu", &v.addMenu));
    ok &= bool(m.Bind("isActive", &v.active));
    ok &= bool(m.Bind("previewing", &v.previewing));
    ok &= detail::bindEvent(m, dispatch);
    return ok;
}
} // namespace sspreview
