// #703 The new interface's status bar (see ssnewuistatus.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuistatus.h"

#include "llagent.h"
#include "llagentcamera.h"
#include "llappviewer.h"
#include "llcommandindex.h"
#include "llfloaterperformance.h"
#include "llfloaterreg.h"
#include "llkeyboard.h"
#include "ssnewui.h"
#include "ssnewuichatchip.h"
#include "ssnewuimenus.h"
#include "ssnewuinotices.h"
#include "ssnewuistatusdocs.h"
#include "ssnewuistatuslevels.h"
#include "ssnewuistatuspopover.h"
#include "ssnewuiwindowkinds.h"
#include "llparcel.h"
#include "llresmgr.h"
#include "llstartup.h"
#include "llstatusbar.h"
#include "lltracerecording.h"
#include "llui.h"
#include "llviewercontrol.h"
#include "llviewermedia.h"
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "llviewerstats.h"
#include "vkgfx/llvkframegen.h"
#include "vkgfx/llvrspacewarp.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <limits>
#include <new>
#include <string>

namespace
{
constexpr F64  kRefreshPeriod = 0.25; // values, 4x a second
constexpr F64  kRestDelay     = 0.3;  // a tip after the pointer rests this long (a popover: ssnewuistatuspop.h)
constexpr int  kRightDp = 4, kGapDp = 4, kTipWidthDp = 280; // the pill 4 dp from the right edge (board 1)
constexpr char kIdPrefix[] = "newui:status";
// The clock, in Second Life time: the classic status bar's formats with SLT where it has the zone.
constexpr char kTime12[]        = "[hour12, datetime, slt]:[min, datetime, slt] [ampm, datetime, slt] SLT";
constexpr char kTime12Seconds[] = "[hour12, datetime, slt]:[min, datetime, slt]:[second, datetime, slt] [ampm, datetime, slt] SLT";
constexpr char kTime24[]        = "[hour24, datetime, slt]:[min, datetime, slt] SLT";
constexpr char kTime24Seconds[] = "[hour24, datetime, slt]:[min, datetime, slt]:[second, datetime, slt] SLT";

// The parts' settings, in the order of the document's show* variables and of the status area (board 1,
// left to right). The bell (board 2) stands before them while cards wait (no setting: it is there only
// then); the chat chip (task 15) joins at the front.
struct Part
{
    const char* variable;
    const char* control;
    const char* label;   // the command surface's toggle
    const char* element; // its element in the document
};
const Part kParts[] = {
    { "showParcel", "UINewStatusParcel", "Parcel (rating, restrictions)", "st-parcel" },
    { "showNet", "UINewStatusNet", "Ping and packet loss", "st-net" },
    { "showBandwidth", "ShowNetStats", "Bandwidth", "st-bw" },
    { "showBalance", "UINewStatusBalance", "L$ balance", "st-money" },
    { "showPresets", "UINewStatusPresets", "Graphics and camera presets", "st-presets" }, // (camera's: showCamera)
    { "showGestures", "GestureSetsShowStatusBarIcon", "Gesture sets", "st-gestures" },
    { "showMedia", "UINewStatusMedia", "Media", "st-media" },
    { "showVolume", "UINewStatusVolume", "Volume", "st-volume" },
    { "showFps", "ShowStatusBarFPS", "Frame rate", "st-fps" },
    { "showTime", "UINewStatusTime", "Time", "st-time" },
};
constexpr size_t kPartCount = sizeof(kParts) / sizeof(kParts[0]);
// The parts that fold on a narrow window, in ssbar's folding order (decision 1: all but the clock and
// the L$; the off-by-default ones first, the frame rate last): their setting and their element. The
// camera and graphics presets share a setting and fold one by one.
struct Fold
{
    const char* control;
    const char* element;
};
constexpr Fold kFolds[ssbar::kParts] = { { "ShowNetStats", "st-bw" },
                                         { "UINewStatusNet", "st-net" },
                                         { "UINewStatusParcel", "st-parcel" },
                                         { "GestureSetsShowStatusBarIcon", "st-gestures" },
                                         { "UINewStatusPresets", "st-camera" },
                                         { "UINewStatusPresets", "st-presets" },
                                         { "UINewStatusMedia", "st-media" },
                                         { "UINewStatusVolume", "st-volume" },
                                         { "ShowStatusBarFPS", "st-fps" } };

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    bool                  show[kPartCount] = {};
    bool                  showCamera = false; // the camera presets (the presets' setting; they fold on their own)
    // values (strings as shown)
    std::string rating, health, fps, ping, loss, bandwidth, time, balance, menuOn;
    std::string popOn; // the popover open (ssnewuistatuspop.h nameOf), its icon lit
    std::string bell; // the cards waiting top right ("": none, no bell); never a note, a dialog or a request
    std::string chat, chatWhat; // the chat chip: unread conversations + requests ("": none, no chip), and what they are
    LLUUID      chatNewest;     // the unread conversation to open at (null: the chat as it was)
    std::string mediaIcon = "llimage(NewUI_Play_Icon solid)", volumeIcon = "llimage(NewUI_Volume_Icon solid)"; // valid before the first refresh
    int         fpsLevel = 0, pingLevel = 0, lossLevel = 0; // 0 none, 1 good, 2 warning, 3 bad, 5 best
    bool        noVoice = false, noFly = false, noPush = false, noBuild = false, noScripts = false, noSeeAvs = false, damage = false;
    bool        mediaUsable = false, mediaPlaying = false, muted = false;
    // tips: what the parts say about themselves (refreshed with the values)
    std::string tip, tipWhat, tipClick;
    std::string parcelWhat, fpsWhat, netWhat, dateWhat, balanceWhat;
    // placement and hover
    bool        shown = false;
    int         top = -1;
    int         bottom = 0; // the bar's bottom edge and a gap, dp (0 while hidden): the windows' top inset
    int         partsHidden = 0;             // the folded optional parts (ssbar's order), as the top bar asks
    int         style = -1;                  // the top bar's style as last applied (-1: not yet)
    int         dropLit = 0;                 // lit as the top bar is while a pin is dragged (task 11), as applied
    float       foldWidth[ssbar::kParts] = {}; // each folding part's width as last laid out (dp)
    std::string hovered;
    F64         hoverSince = 0, nextRefresh = 0;
    bool        changed = true;
};
State* gState = nullptr;

template <typename T> void set(State* s, T& field, const T& value, const char* variable)
{
    if (field == value)
        return;
    field = value;
    s->model.DirtyVariable(variable);
    s->changed = true;
}

void refreshParcel(State* s)
{
    LLViewerParcelMgr* vpm    = LLViewerParcelMgr::getInstance();
    LLViewerRegion*    region = gAgent.getRegion();
    LLParcel*          parcel = vpm->getAgentParcel();
    if (!region || !parcel)
    {
        set(s, s->rating, std::string(), "rating");
        for (auto [flag, name] : { std::pair<bool*, const char*>{ &s->noVoice, "noVoice" }, { &s->noFly, "noFly" }, { &s->noPush, "noPush" },
                                   { &s->noBuild, "noBuild" }, { &s->noScripts, "noScripts" }, { &s->noSeeAvs, "noSeeAvs" },
                                   { &s->damage, "damage" } })
            set(s, *flag, false, name);
        return;
    }
    // The selected parcel's properties when the agent is in it: the parcel manager refreshes
    // those more often (LLPanelTopInfoBar::updateParcelIcons).
    LLParcel* selected = vpm->getParcelSelection()->getParcel();
    if (selected && selected->getLocalID() == parcel->getLocalID() && vpm->getSelectionRegion() == region)
        parcel = selected;
    const U8 access = region->getSimAccess();
    set(s, s->rating, std::string(access == SIM_ACCESS_ADULT ? "A" : access == SIM_ACCESS_MATURE ? "M" : access == SIM_ACCESS_PG ? "G" : ""),
        "rating");
    const bool voice = vpm->allowAgentVoice(region, parcel), fly = vpm->allowAgentFly(region, parcel), push = vpm->allowAgentPush(region, parcel),
               build = vpm->allowAgentBuild(parcel), scripts = vpm->allowAgentScripts(region, parcel),
               dmg = vpm->allowAgentDamage(region, parcel), seeAvs = parcel->getSeeAVs();
    set(s, s->noVoice, !voice, "noVoice");
    set(s, s->noFly, !fly, "noFly");
    set(s, s->noPush, !push, "noPush");
    set(s, s->noBuild, !build, "noBuild");
    set(s, s->noScripts, !scripts, "noScripts");
    set(s, s->noSeeAvs, !seeAvs, "noSeeAvs");
    set(s, s->damage, dmg, "damage");
    set(s, s->health, std::to_string(gStatusBar ? gStatusBar->getHealth() : 100) + "%", "health");
    std::string what = access == SIM_ACCESS_ADULT ? "Adult" : access == SIM_ACCESS_MATURE ? "Moderate" : "General";
    what += " region.";
    std::string limits;
    for (auto [off, word] : { std::pair<bool, const char*>{ !voice, "voice" }, { !fly, "flying" }, { !push, "pushing" }, { !build, "building" },
                              { !scripts, "scripts" } })
        if (off)
            limits += (limits.empty() ? "" : ", ") + std::string(word);
    if (!limits.empty())
        what += " Not allowed here: " + limits + ".";
    if (!seeAvs)
        what += " Avatars on other parcels are hidden.";
    if (dmg)
        what += " Damage is on: health " + s->health + ".";
    s->parcelWhat = what;
}

void refreshFps(State* s)
{
    const F64  raw = LLTrace::get_frame_recording().getLastRecording().getMean(LLStatViewer::FPS_SAMPLE);
    const bool ok  = ssstatus::measured(raw); // no frame recorded yet: NaN reads "-"
    const F64  fps = ok ? raw : 0.0;
    // #1517 / #1594: while frame generation or VR space warp adds frames, the number is the frames on
    // screen and its colour that number's band: ONE scale, on the displayed rate (the owner, 2026-11-29:
    // frame generation is a valid way to more frames); the tip names both rates (ssnewuistatuslevels.h).
    const LLVKFrameGen&  fg   = LLVKFrameGen::instance();
    const S32            mult = (fg.directReady() && fg.multiplierOn()) ? llround(fg.shownPerRendered()) : 1;
    const LLVRSpaceWarp& warp = LLVRSpaceWarp::instance();
    const bool           warping = mult < 2 && warp.engaged() && warp.shownHz() > 0.5f;
    S32                  shown = llfloor(fps), rendered = shown;
    if (mult >= 2)
        shown = llfloor(fps * fg.shownPerRendered());
    else if (warping)
    {
        shown        = llfloor(warp.shownHz() + 0.5f);
        rendered     = llfloor(warp.realHz() + 0.5f);
    }
    s->fpsWhat = ssstatus::fpsWhat(shown, rendered, mult, warping);
    set(s, s->fps, ok ? std::to_string(std::max(0, shown)) : std::string("-"), "fps");
    set(s, s->fpsLevel, int(ssstatus::fpsLevel(ok ? F64(shown) : raw)), "fpsLevel");   // (the shown rate's band)
}

void refreshNet(State* s)
{
    LLTrace::PeriodicRecording& rec = LLTrace::get_frame_recording();
    const bool                  in  = gAgent.getRegion() != nullptr;
    // No periods yet: NaN, which reads "-" and takes no colour (ssstatus, tested under /fp:fast).
    const F64 ping = in ? F64Milliseconds(rec.getPeriodMean(LLStatViewer::SIM_PING, 32)).value() : -1.0;
    const F64 loss = in ? rec.getPeriodMean(LLStatViewer::PACKETS_LOST_PERCENT, 32).value() : -1.0;
    const F64 kbps = F64Kilobits(rec.getPeriodMeanPerSec(LLStatViewer::ACTIVE_MESSAGE_DATA_RECEIVED, 32)).value();
    set(s, s->ping, ssstatus::reading(ping, 0), "ping");
    set(s, s->pingLevel, int(ssstatus::pingLevel(ping)), "pingLevel");
    set(s, s->loss, ssstatus::reading(loss, 1), "loss");
    set(s, s->lossLevel, int(ssstatus::lossLevel(loss)), "lossLevel");
    set(s, s->bandwidth, ssstatus::reading(kbps, 0), "bandwidth");
    s->netWhat = "Ping to the region " + s->ping + " ms, packet loss " + s->loss + " %, receiving " + s->bandwidth + " kbps.";
}

void refreshTime(State* s)
{
    static LLCachedControl<bool> seconds(gSavedSettings, "SlipstreamSLTClockSeconds", false);
    static LLCachedControl<bool> h24(gSavedSettings, "SlipstreamSLTClock24Hour", false);
    // Formatted only when what it shows can have changed (the second or the minute, an option), as
    // the classic status bar does (#659).
    static time_t last  = 0;
    static int    shape = -1;
    const time_t  now   = time_corrected();
    const time_t  step  = seconds() ? now : now / 60;
    const int     form  = (seconds() ? 1 : 0) | (h24() ? 2 : 0);
    if (step == last && form == shape && !s->time.empty())
        return;
    last  = step;
    shape = form;
    LLSD sub;
    sub["datetime"] = (S32)now;
    // The classic strings end in the zone's name (PST / PDT); the status area says SLT, Second Life time.
    std::string text = h24() ? (seconds() ? kTime24Seconds : kTime24) : (seconds() ? kTime12Seconds : kTime12);
    LLStringUtil::format(text, sub);
    set(s, s->time, text, "time");
    std::string date = "[weekday, datetime, slt], [day, datetime, slt] [month, datetime, slt] [year, datetime, slt]";
    LLStringUtil::format(date, sub);
    s->dateWhat = "Second Life time (SLT, Pacific). " + date + ".";
}

void refreshBalance(State* s)
{
    if (!gStatusBar)
        return;
    const std::string amount = LLResMgr::getInstance()->getMonetaryString(gStatusBar->getBalance());
    // One run, the L$ written against the number (rule 4.6): L$1,250.
    set(s, s->balance, "L$" + (gSavedSettings.getBOOL("ObscureBalanceInStatusBar") ? std::string("****") : amount), "balance");
    s->balanceWhat = "L$" + amount + ".";
}

// The bell: the cards waiting top right, as the cards count them (SSNewUINotices::bellCount), never
// the classic notification well's count (it holds the notes too).
void refreshBell(State* s)
{
    const int n = SSNewUINotices::instance().active() ? SSNewUINotices::instance().bellCount() : 0;
    set(s, s->bell, n > 0 ? std::to_string(n) : std::string(), "bell");
}

// The chat chip: unread conversations plus waiting requests, from the chat through its one accessor.
void refreshChat(State* s)
{
    sschip::Waiting w;
    ssNewUIChatWaiting(w.conversations, w.requests, s->chatNewest);
    set(s, s->chat, sschip::label(w), "chat");
    s->chatWhat = sschip::waiting(w);
}

void refreshMedia(State* s)
{
    LLViewerMedia* media = LLViewerMedia::getInstance();
    static LLCachedControl<bool> music(gSavedSettings, "AudioStreamingMusic");
    static LLCachedControl<bool> video(gSavedSettings, "AudioStreamingMedia");
    // As the classic toggle: usable with media streaming on and something to play.
    const bool usable  = (music() || video()) && (media->hasInWorldMedia() || media->hasParcelMedia() || media->hasParcelAudio());
    const bool playing = media->isAnyMediaPlaying() || media->isParcelMediaPlaying() || media->isParcelAudioPlaying();
    const bool muted   = LLAppViewer::instance()->getMasterSystemAudioMute();
    set(s, s->mediaUsable, usable, "mediaUsable");
    s->mediaPlaying = playing;
    set(s, s->mediaIcon, std::string(playing ? "llimage(NewUI_Pause_Icon solid)" : "llimage(NewUI_Play_Icon solid)"), "mediaIcon");
    set(s, s->muted, muted, "muted");
    set(s, s->volumeIcon, std::string(muted ? "llimage(NewUI_VolumeMuted_Icon solid)" : "llimage(NewUI_Volume_Icon solid)"), "volumeIcon");
}

bool folded(const State* s, const char* element)
{
    for (int f = 0; f < s->partsHidden && f < ssbar::kParts; ++f)
        if (std::strcmp(kFolds[f].element, element) == 0)
            return true;
    return false;
}

void refreshShown(State* s)
{
    for (size_t i = 0; i < kPartCount; ++i)
    {
        const bool on = gSavedSettings.getBOOL(kParts[i].control) && !folded(s, kParts[i].element);
        if (on != s->show[i])
        {
            s->show[i] = on;
            s->model.DirtyVariable(kParts[i].variable);
            s->changed = true;
        }
    }
    // the camera presets: the graphics presets' setting, folded on their own
    const bool camera = gSavedSettings.getBOOL("UINewStatusPresets") && !folded(s, "st-camera");
    if (camera != s->showCamera)
    {
        s->showCamera = camera;
        s->model.DirtyVariable("showCamera");
        s->changed = true;
    }
}

void setTip(State* s, const std::string& tip, const std::string& what, const std::string& click)
{
    set(s, s->tip, tip, "tip");
    set(s, s->tipWhat, what, "tipWhat");
    set(s, s->tipClick, click, "tipClick");
}

// The hovered part: after a rest, its tip under it; the five popover icons are the popovers' (they
// open on their own rest, ssnewuistatuspopover.h).
void updateHover(State* s, float density)
{
    std::string id;
    Rml::Element* el = nullptr;
    if (s->shown)
        for (Rml::Element* e = s->context->GetHoverElement(); e && e->GetOwnerDocument() == s->doc; e = e->GetParentNode())
            if (e->GetId().rfind("st-", 0) == 0)
            {
                id = e->GetId();
                el = e;
                break;
            }
    if (SSNewUIMenus::instance().openPage() != SSNewUIMenus::Page::None)
        id.clear(); // a menu open: no tips over it
    const F64 now = LLTimer::getTotalSeconds();
    if (id != s->hovered)
    {
        s->hovered    = id;
        s->hoverSince = now;
        if (!id.empty())
            s->doc->PullToFront(); // its tip above a native window raised since (ssnewuiwindow.h)
    }
    if (id.empty() || now - s->hoverSince < kRestDelay)
    {
        setTip(s, std::string(), std::string(), std::string());
        if (!id.empty())
            s->changed = true; // keep capturing until the delay has run
        return;
    }
    if (sspop::kindOfPart(id) != sspop::Kind::None)
    {
        setTip(s, std::string(), std::string(), std::string());
        return;
    }
    if (id == "st-parcel")
        setTip(s, "This parcel", s->parcelWhat, "Click: About Land");
    else if (id == "st-fps")
        setTip(s, "Frame rate", s->fpsWhat, "Click: frame timings. Shift+click: statistics.");
    else if (id == "st-net" || id == "st-bw")
        setTip(s, "Network", s->netWhat, "Click: statistics");
    else if (id == "st-time")
        setTip(s, "Second Life time", s->dateWhat, std::string());
    else if (id == "st-money")
        setTip(s, "L$ balance", s->balanceWhat, "Click: Buy L$, Shop, refresh, hide");
    else if (id == "st-chat")
        setTip(s, "Waiting in Chat", s->chatWhat + ".", "Click: Chat, at the newest");
    else if (id == "st-bell")
        setTip(s, "Notifications", s->bell + " waiting top right.",
               SSNewUINotices::instance().hasList() ? "Click: the full list, at the end of the cards" : "Click: the cards to the front");
    Rml::Element* wrap = s->doc->GetElementById("stipwrap");
    if (!wrap || !el || density <= 0.f)
        return;
    const float rootW = float(s->context->GetDimensions().x) / density;
    const float cx    = (el->GetAbsoluteLeft() + el->GetOffsetWidth() * 0.5f) / density;
    const float below = (el->GetAbsoluteTop() + el->GetOffsetHeight()) / density + 8.f;
    const float left  = std::clamp(cx - kTipWidthDp / 2.f, 8.f, std::max(8.f, rootW - kTipWidthDp - 8.f));
    wrap->SetProperty("left", std::to_string(int(left)) + "dp");
    wrap->SetProperty("top", std::to_string(int(below)) + "dp");
}

void click(const std::string& part)
{
    State* s = gState;
    if (!s)
        return;
    const bool shift = gKeyboard && (gKeyboard->currentMask(true) & MASK_SHIFT);
    const float density = s->context->GetDensityIndependentPixelRatio();
    if (part == "chat")
    {
        // The chat at the newest unread conversation (nearby when only requests wait, as the chat files
        // them); the classic conversations window while the native windows are off.
        if (!ssNewUIShowConversation(s->chatNewest))
            LLFloaterReg::showInstance("im_container");
    }
    else if (part == "bell")
        SSNewUINotices::instance().toggleList(); // the list at the card column's end (board 2)
    else if (part == "parcel")
        LLFloaterReg::showInstance("about_land");
    else if (part == "fps")
    {
        if (shift)
            LLFloaterReg::showInstance("stats");
        else
            LLFloaterPerformance::showTimings();
    }
    else if (part == "net")
        LLFloaterReg::toggleInstanceOrBringToFront("stats");
    else if (part == "media")
    {
        if (s->mediaUsable)
            LLViewerMedia::getInstance()->setAllMediaPaused(s->mediaPlaying); // as the classic toggle
    }
    else if (part == "volume")
        LLAppViewer::instance()->setMasterSystemAudioMute(!LLAppViewer::instance()->getMasterSystemAudioMute());
    else if (part == "presets" || part == "camera" || part == "gestures")
        SSNewUIStatusPopover::instance().click(sspop::kindOfPart("st-" + part)); // its popover, kept
    else if (part == "balance")
    {
        // Under the bar, right-aligned with the L$ part.
        Rml::Element* stats = s->doc->GetElementById("stats");
        const int     top   = stats && density > 0.f ? int((stats->GetAbsoluteTop() + stats->GetOffsetHeight()) / density) + kGapDp : 40;
        int           right = kRightDp;
        if (Rml::Element* el = s->doc->GetElementById("st-money"); el && density > 0.f)
            right = std::max(kRightDp, int(float(s->context->GetDimensions().x) / density -
                                            (el->GetAbsoluteLeft() + el->GetOffsetWidth()) / density));
        SSNewUIMenus::instance().toggle(SSNewUIMenus::Page::Balance, right, top);
    }
    s->nextRefresh = 0; // the new state, now
    s->changed     = true;
}

// The command surface's toggles for the bar and its parts.
void registerCommands()
{
    auto toggle = [](const std::string& id, const std::string& label, const std::string& control)
    {
        LLCommandIndex::Entry e;
        e.id        = std::string(kIdPrefix) + ":" + id;
        e.label     = label;
        e.path      = "Interface \xe2\x80\xba Status bar";
        e.action    = [control]() { gSavedSettings.setBOOL(control, !gSavedSettings.getBOOL(control)); };
        e.isChecked = [control]() { return gSavedSettings.getBOOL(control); };
        LLCommandIndex::addCommand(std::move(e));
    };
    toggle("bar", "Status bar", "UINewStatusBar");
    for (const Part& p : kParts)
        toggle(p.control, std::string("Status bar: ") + p.label, p.control);
    LLCommandIndex::Entry menus;
    menus.id     = std::string(kIdPrefix) + ":menus";
    menus.label  = "Browse the classic menus";
    menus.path   = "Interface";
    menus.action = []()
    {
        SSNewUIMenus::instance().close();
        SSNewUI::instance().toggleMenu(); // the Menu is the classic menus, generated (board 3)
    };
    LLCommandIndex::addCommand(std::move(menus));
    // The popovers by their commands (decision 15): from the keyboard they open with the keyboard in them.
    for (const auto& [kind, label] : { std::pair<sspop::Kind, const char*>{ sspop::Kind::Volume, "Volume" },
                                       { sspop::Kind::Media, "Nearby media" },
                                       { sspop::Kind::Graphics, "Graphics presets" },
                                       { sspop::Kind::Camera, "Camera presets" },
                                       { sspop::Kind::Gestures, "Gesture sets" } })
    {
        LLCommandIndex::Entry e;
        e.id     = std::string(kIdPrefix) + ":pop:" + sspop::nameOf(kind);
        e.label  = label;
        e.path   = "Interface \xe2\x80\xba Status bar";
        const sspop::Kind k = kind;
        e.action = [k]() { SSNewUIStatusPopover::instance().command(k); };
        LLCommandIndex::addCommand(std::move(e));
    }
}
} // namespace

std::vector<SSNewUIStatus::Part> SSNewUIStatus::parts()
{
    std::vector<Part> out;
    out.push_back({ std::string(kIdPrefix) + ":bar", "UINewStatusBar", "Show the status bar" });
    for (const auto& p : kParts)
        out.push_back({ std::string(kIdPrefix) + ":" + p.control, p.control, p.label });
    return out;
}

SSNewUIStatus& SSNewUIStatus::instance()
{
    static SSNewUIStatus status;
    return status;
}

bool SSNewUIStatus::active() const { return gState != nullptr; }

int SSNewUIStatus::bottomDp() const { return gState && gState->shown ? gState->bottom : 0; }

bool SSNewUIStatus::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context                  = context;
        Rml::DataModelConstructor m = context->CreateDataModel("status");
        if (!m)
            throw std::bad_alloc();
        // (kParts' order; by name, so the newui-kit check sees the document's variables bound)
        m.Bind("showParcel", &s->show[0]);
        m.Bind("showNet", &s->show[1]);
        m.Bind("showBandwidth", &s->show[2]);
        m.Bind("showBalance", &s->show[3]);
        m.Bind("showPresets", &s->show[4]);
        m.Bind("showCamera", &s->showCamera);
        m.Bind("showGestures", &s->show[5]);
        m.Bind("showMedia", &s->show[6]);
        m.Bind("showVolume", &s->show[7]);
        m.Bind("showFps", &s->show[8]);
        m.Bind("showTime", &s->show[9]);
        static_assert(kPartCount == 10, "bind every part above");
        m.Bind("rating", &s->rating);
        m.Bind("health", &s->health);
        m.Bind("fps", &s->fps);
        m.Bind("fpsLevel", &s->fpsLevel);
        m.Bind("ping", &s->ping);
        m.Bind("pingLevel", &s->pingLevel);
        m.Bind("loss", &s->loss);
        m.Bind("lossLevel", &s->lossLevel);
        m.Bind("bandwidth", &s->bandwidth);
        m.Bind("time", &s->time);
        m.Bind("balance", &s->balance);
        m.Bind("mediaIcon", &s->mediaIcon);
        m.Bind("mediaUsable", &s->mediaUsable);
        m.Bind("volumeIcon", &s->volumeIcon);
        m.Bind("muted", &s->muted);
        m.Bind("menuOn", &s->menuOn);
        m.Bind("popOn", &s->popOn);
        m.Bind("bell", &s->bell);
        m.Bind("chat", &s->chat);
        m.Bind("noVoice", &s->noVoice);
        m.Bind("noFly", &s->noFly);
        m.Bind("noPush", &s->noPush);
        m.Bind("noBuild", &s->noBuild);
        m.Bind("noScripts", &s->noScripts);
        m.Bind("noSeeAvs", &s->noSeeAvs);
        m.Bind("damage", &s->damage);
        m.Bind("tip", &s->tip);
        m.Bind("tipWhat", &s->tipWhat);
        m.Bind("tipClick", &s->tipClick);
        m.BindEventCallback("click", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (!a.empty()) click(a[0].Get<Rml::String>()); });
        s->model = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        delete s;
        return false;
    }
    gState = s;
    s->doc = load(SSNewUIStatusDocs::kStatusRml, "newui-status.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    if (!SSNewUIMenus::instance().start(context, load))
        LL_WARNS("RmlUi") << "New interface: the status bar's menus could not start" << LL_ENDL;
    if (!SSNewUIStatusPopover::instance().start(context, load))
        LL_WARNS("RmlUi") << "New interface: the status bar's popovers could not start" << LL_ENDL;
    registerCommands();
    refreshShown(s);
    LL_INFOS("RmlUi") << "New interface: status bar ready" << LL_ENDL;
    return true;
}

bool SSNewUIStatus::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    SSNewUIMenus::instance().reload(load);
    SSNewUIStatusPopover::instance().reload(load);
    Rml::ElementDocument* fresh = load(SSNewUIStatusDocs::kStatusRml, "newui-status.rml");
    if (!fresh)
        return false; // keep the old look rather than lose the bar
    const bool shown = s->doc && s->doc->IsVisible();
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    if (shown)
        s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    s->top = -1;
    s->model.DirtyAllVariables();
    s->changed = true;
    return true;
}

void SSNewUIStatus::stop()
{
    State* s = gState;
    if (!s)
        return;
    LLCommandIndex::removeCommands(kIdPrefix);
    SSNewUIMenus::instance().stop(); // the classic row back
    SSNewUIStatusPopover::instance().stop();
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("status");
    delete s;
    gState = nullptr;
}

bool SSNewUIStatus::ownsDocument(const Rml::ElementDocument* doc) const
{
    return gState && doc && (doc == gState->doc || SSNewUIMenus::instance().ownsDocument(doc) ||
                             SSNewUIStatusPopover::instance().ownsDocument(doc));
}

SSNewUIStatus::Measure SSNewUIStatus::measure(float density) const
{
    Measure m;
    State*  s = gState;
    if (!s || !s->shown || !s->doc || density <= 0.f)
        return m;
    Rml::Element* stats = s->doc->GetElementById("stats");
    if (!stats)
        return m;
    m.width = stats->GetOffsetWidth() / density;
    for (int f = 0; f < ssbar::kParts; ++f)
    {
        if (!gSavedSettings.getBOOL(kFolds[f].control))
            continue; // off: no room, nothing to fold
        // (a folded part stays in the document, display: none by its data-if, keeping its old box)
        Rml::Element* el = s->doc->GetElementById(kFolds[f].element);
        if (el && el->IsVisible() && el->GetOffsetWidth() > 0.f)
            s->foldWidth[f] = el->GetOffsetWidth() / density; // shown: as laid out now
        else if (f < s->partsHidden)
            m.width += s->foldWidth[f]; // folded: as it was last laid out
        m.parts[f] = s->foldWidth[f];
    }
    return m;
}

bool SSNewUIStatus::sync(const Placement& at, float density)
{
    State* s = gState;
    if (!s)
        return false;
    bool changed = SSNewUIMenus::instance().sync();
    // In world, the bar on, not in mouselook (the classic status bar hides there too).
    const bool want = LLStartUp::getStartupState() >= STATE_STARTED && gSavedSettings.getBOOL("UINewStatusBar") &&
                      !gAgentCamera.cameraMouselook();
    if (want != s->shown)
    {
        s->shown = want;
        if (want)
            s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        else
        {
            s->doc->Hide();
            SSNewUIMenus::instance().close();
        }
        s->changed = true;
    }
    const F64 now = LLTimer::getTotalSeconds();
    if (s->shown && now >= s->nextRefresh)
    {
        s->nextRefresh = now + kRefreshPeriod;
        refreshShown(s);
        refreshParcel(s);
        refreshFps(s);
        refreshNet(s);
        refreshTime(s);
        refreshBalance(s);
        refreshMedia(s);
        refreshChat(s);
        refreshBell(s);
        const SSNewUIMenus::Page page = SSNewUIMenus::instance().openPage();
        set(s, s->menuOn, std::string(page == SSNewUIMenus::Page::Balance ? "balance" : ""),
            "menuOn");
    }
    // On the top bar's line at the window's right edge, or under it, as the top bar places it; the
    // optional parts it asks to fold, folded (at once: the layout depends on them).
    if (s->shown && density > 0.f)
    {
        const int hidden = std::clamp(at.partsHidden, 0, ssbar::kParts);
        if (hidden != s->partsHidden)
        {
            s->partsHidden = hidden;
            refreshShown(s);
        }
        if (at.style != s->style)
        {
            // Full width: the status area sits on the top bar's strip, no pill of its own (board 1b)
            s->style = at.style;
            if (Rml::Element* stats = s->doc->GetElementById("stats"))
                stats->SetClass("flat", at.style == 1);
            s->changed = true;
        }
        if (at.dropLit != s->dropLit)
        {
            // a pin dragged (task 11, board 5): the status pill lit with the rest of the top bar
            s->dropLit = at.dropLit;
            if (Rml::Element* stats = s->doc->GetElementById("stats"))
            {
                stats->SetClass("droplit", at.dropLit == 1);
                stats->SetClass("dropon", at.dropLit == 2);
            }
            s->changed = true;
        }
        if (at.topDp != s->top)
        {
            s->top = at.topDp;
            if (Rml::Element* wrap = s->doc->GetElementById("statwrap"))
                wrap->SetProperty("top", std::to_string(at.topDp) + "dp");
            s->changed = true;
        }
        updateHover(s, density);
        // (laid out last frame: a move settles a frame later)
        Rml::Element* stats = s->doc->GetElementById("stats");
        s->bottom = stats && !at.atBottom ? int(std::ceil((stats->GetAbsoluteTop() + stats->GetOffsetHeight()) / density)) + kGapDp : 0;
    }
    // The popovers (decision 15): under the status area, right-aligned to it, by the part pointed at.
    SSNewUIStatusPopover::Frame frame;
    frame.shown = s->shown && density > 0.f;
    frame.menu  = SSNewUIMenus::instance().openPage() != SSNewUIMenus::Page::None;
    frame.over  = s->hovered;
    if (Rml::Element* stats = s->doc->GetElementById("stats"); stats && frame.shown)
    {
        frame.left   = stats->GetAbsoluteLeft() / density;
        frame.top    = stats->GetAbsoluteTop() / density;
        frame.right  = (stats->GetAbsoluteLeft() + stats->GetOffsetWidth()) / density;
        frame.bottom = (stats->GetAbsoluteTop() + stats->GetOffsetHeight()) / density;
        frame.width  = float(s->context->GetDimensions().x) / density;
        frame.height = float(s->context->GetDimensions().y) / density;
    }
    // each popover under its own icon (owner, in-game 2026-11-29); a folded or hidden icon: none
    for (int k = 0; k < 6; ++k)
    {
        frame.centre[k] = std::numeric_limits<float>::quiet_NaN();
        Rml::Element* icon = k && frame.shown ? s->doc->GetElementById(sspop::partOf(sspop::Kind(k))) : nullptr;
        if (icon && icon->IsVisible(true) && icon->GetOffsetWidth() > 0.f)
            frame.centre[k] = (icon->GetAbsoluteLeft() + icon->GetOffsetWidth() * 0.5f) / density;
    }
    changed |= SSNewUIStatusPopover::instance().sync(frame);
    set(s, s->popOn, std::string(sspop::nameOf(SSNewUIStatusPopover::instance().open())), "popOn");
    changed |= s->changed;
    s->changed = false;
    return changed;
}

bool SSNewUIStatus::rightPress(Rml::Element* hover)
{
    return gState && SSNewUIStatusPopover::instance().rightPress(hover);
}

bool SSNewUIStatus::handleKey(KEY key, MASK mask)
{
    return gState && SSNewUIStatusPopover::instance().handleKey(key, mask);
}

bool SSNewUIStatus::classicRowHidden()
{
    return SSNewUIMenus::classicRowHidden();
}

void SSNewUIStatus::restoreClassic()
{
    SSNewUIMenus::hideClassicRow(false);
}
