// #703 The status area's popovers (see ssnewuistatuspopover.h; the rules in ssnewuistatuspop.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuistatuspopover.h"
#include "ssnewuifieldfocus.h" // leaving a field as a click elsewhere does

#include "llappviewer.h"
#include "llaudioengine.h"
#include "llfloatercamera.h"
#include "llfloaterpreference.h"
#include "llfloaterreg.h"
#include "ssnewui.h"
#include "ssnewuisearchroute.h"
#include "ssnewuistatusdocs.h"
#include "ssnewuiwindow.h"
#include "llpanelnearbymedia.h"
#include "llpresetsmanager.h"
#include "llstatusbar.h"
#include "llstreamingaudio.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llviewermedia.h"
#include "llviewermediafocus.h"
#include "llviewerparcelmedia.h"
#include "llviewerwindow.h"
#include "slgesturesets.h"
#include "vkgfx/llvkneuralrecon.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

namespace
{
constexpr F64 kRefreshPeriod = 0.25; // the values while open, 4x a second
constexpr int kGapDp         = 4;    // under the status area

// The rows as the document binds them (strings as shown).
struct VolRow
{
    std::string label, text, tip, fill = "0%", icon = "llimage(NewUI_Volume_Icon solid)";
    float       level = 0.f;
    bool        muted = false, off = false;
};
struct MediaRow
{
    std::string name, full, kind, tip, zoom, text, fill = "0%", icon = "llimage(NewUI_Play_Icon solid)";
    float       level = 0.f;
    bool        playing = false, chosen = false, canZoom = false, canVolume = false;
};
struct OptRow
{
    std::string label, value;
    bool        on = false, first = false, off = false;
    bool operator==(const OptRow& o) const
    { return label == o.label && value == o.value && on == o.on && first == o.first && off == o.off; }
};

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    sspop::Popovers       pops;
    std::string           kind; // the document's `kind` (sspop::nameOf)
    bool                  scrim = false;
    std::string           linkLabel;
    // volume
    std::vector<VolRow> vol;
    // media
    std::vector<std::string> filters;
    int                      filter = 0;
    std::vector<MediaRow>    media;
    std::vector<std::string> mediaIds; // the rows' LLPanelNearByMedia ids
    std::string              chosen;   // the chosen row's id
    std::string              empty;
    bool                     canPlayAll = false, canStopAll = false;
    // graphics
    int                      quality = 0;
    std::string              qualityFill = "0%";
    std::vector<std::string> ticks;
    std::vector<OptRow>      presets, upscalers;
    float                    draw = 8.f, bright = 1.f;
    int                      arc = 101;
    std::string              drawText, drawFill = "0%", arcText, arcFill = "0%", brightText, brightFill = "0%";
    std::string              presetNow, upscalerNow; // what the selects show
    bool                     settingSelect = false;  // a select set by code: its change event is not a choice
    // A select whose options the model just rebuilt: RmlUi drops its selection and fires a change for the
    // first option ("Off (native)", the first preset) while it lays them out, at the context's next update,
    // outside setSelect. Those changes are not choices: ignored until syncSelects has set the value back
    // after that update (counted in ticks, so the update in between is covered).
    int                      selectsRebuilt = 0;
    // camera, gestures
    std::vector<OptRow>      camera, gestures;
    // timing
    F64                   nextRefresh = 0;
    bool                  wasDown = false, pressOnPop = false;
    LLFocusableElement*   keyboard = nullptr; // the keyboard focus it took (opened by a key)
    SSNewUIStatusPopover::Frame frame;
    bool                  changed = true;
};
State* gState = nullptr;

void dirty(State* s, const char* variable)
{
    s->model.DirtyVariable(variable);
    s->changed = true;
}

float number(const Rml::Variant& v)
{
    const Rml::String text = v.Get<Rml::String>();
    return text.empty() ? 0.f : std::strtof(text.c_str(), nullptr);
}

int argIndex(const Rml::VariantList& a)
{
    return a.empty() ? -1 : a[0].Get<int>();
}

LLPanelNearByMedia* nearbyMedia()
{
    return gStatusBar ? gStatusBar->getNearbyMediaPanel() : nullptr;
}

// ---- the values ---------------------------------------------------------------------------------
void refreshVolume(State* s)
{
    const bool all = gSavedSettings.getBOOL("MuteAudio");
    s->vol.resize(sspop::kChannelCount);
    for (int i = 0; i < sspop::kChannelCount; ++i)
    {
        const sspop::Channel& c = sspop::kChannels[i];
        VolRow&               r = s->vol[i];
        r.label = c.label;
        r.level = sspop::clampTo(gSavedSettings.getF32(c.level), sspop::kLevel);
        r.muted = gSavedSettings.getBOOL(c.mute);
        r.off   = i > 0 && all; // the classic pull-down greys the others while all is muted
        r.text  = sspop::volumeReading(r.level, r.muted);
        r.fill  = sspop::fill(r.level, sspop::kLevel);
        r.icon  = r.muted ? "llimage(NewUI_VolumeMuted_Icon solid)" : "llimage(NewUI_Volume_Icon solid)";
        r.tip   = std::string(r.muted ? "Unmute " : "Mute ") + (i == 0 ? "all sound" : c.label);
    }
    dirty(s, "vol");
}

std::string streamName()
{
    // the station's name the stream announces, as the music ticker shows it
    if (gAudiop && gAudiop->getStreamingAudioImpl() && gAudiop->getStreamingAudioImpl()->supportsMetaData())
    {
        const LLSD meta = gAudiop->getStreamingAudioImpl()->getMetadata();
        const std::string station = meta.has("TRSN") ? meta["TRSN"].asString() : meta.has("icy-name") ? meta["icy-name"].asString() : "";
        if (!station.empty())
            return station;
    }
    return "Streaming music";
}

void refreshMedia(State* s)
{
    LLViewerMedia* mi    = LLViewerMedia::getInstance();
    const bool     music = gSavedSettings.getBOOL("AudioStreamingMusic"), video = gSavedSettings.getBOOL("AudioStreamingMedia");
    std::vector<sspop::Media> all;
    std::vector<float>        levels;
    std::vector<bool>         zoomable;
    // the parcel's media and music first (the classic panel's own rows)
    if (video && mi->hasParcelMedia())
    {
        LLViewerMediaImpl* impl = LLViewerParcelMedia::getInstance()->getParcelMedia();
        sspop::Media       m;
        m.id        = LLPanelNearByMedia::parcelMediaRowId().asString();
        m.source    = sspop::Source::ParcelMedia;
        m.name      = LLViewerParcelMedia::getInstance()->getName();
        if (m.name.empty())
            m.name = "Streaming media";
        m.url       = LLViewerParcelMedia::getInstance()->getURL();
        m.playing   = mi->isParcelMediaPlaying();
        m.timeBased = impl && impl->isMediaTimeBased();
        m.rank      = -2;
        all.push_back(m);
    }
    if (music && mi->hasParcelAudio())
    {
        sspop::Media m;
        m.id        = LLPanelNearByMedia::parcelAudioRowId().asString();
        m.source    = sspop::Source::ParcelMusic;
        m.name      = streamName();
        m.url       = mi->getParcelAudioURL();
        m.playing   = mi->isParcelAudioPlaying();
        m.timeBased = true;
        m.rank      = -1;
        all.push_back(m);
    }
    U32 disabled = 0;
    for (LLViewerMediaImpl* impl : mi->getPriorityList())
    {
        if (!impl || impl->isParcelMedia())
            continue;
        if (impl->isMediaDisabled())
            ++disabled;
        if (impl->getProximity() < 0)
            continue;
        sspop::Media m;
        m.id = impl->getMediaTextureID().asString();
        // its title (a page's, a stream's) where it has one, else its address without the scheme
        std::string named;
        LLPanelNearByMedia::getNameAndUrlHelper(impl, named, m.url, "");
        m.name = sspop::mediaLabel(impl->getName(), m.url);
        m.source    = impl->isAttachedToAnotherAvatar() ? sspop::Source::Avatar : sspop::Source::Object;
        m.inParcel  = impl->isInAgentParcel();
        m.timeBased = impl->isMediaTimeBased();
        m.playing   = m.timeBased ? impl->isMediaPlaying() : (impl->hasMedia() && !impl->isMediaDisabled());
        m.distance  = std::sqrt(std::max(0.0, impl->getProximityDistance()));
        m.rank      = impl->getProximity();
        all.push_back(m);
    }
    // Play all / Stop all: as the classic panel enables them (LLPanelNearByMedia::refreshList)
    s->canStopAll = (music || video) && (mi->isAnyMediaShowing() || mi->isParcelMediaPlaying() || mi->isParcelAudioPlaying());
    s->canPlayAll = (music || video) && (disabled > 0 || (mi->hasParcelMedia() && !mi->isParcelMediaPlaying()) ||
                                         (mi->hasParcelAudio() && !mi->isParcelAudioPlaying()));
    const std::vector<sspop::Media> shown = sspop::arrange(all, sspop::filterOf(s->filter));
    s->media.clear();
    s->mediaIds.clear();
    for (const sspop::Media& m : shown)
    {
        MediaRow r;
        r.name    = m.name;
        r.full    = sspop::mediaTip(m.name, m.url);
        r.kind    = sspop::kindText(m);
        r.playing = m.playing;
        r.chosen  = m.id == s->chosen;
        const sspop::Act act = sspop::rowAct(m);
        r.icon = act == sspop::Act::Play ? "llimage(NewUI_Play_Icon solid)" : "llimage(NewUI_Pause_Icon solid)";
        r.tip  = act == sspop::Act::Play ? "Play" : act == sspop::Act::Pause ? "Pause" : "Stop";
        const LLUUID id(m.id);
        if (m.source == sspop::Source::ParcelMusic)
        {
            r.level     = gSavedSettings.getF32("AudioLevelMusic");
            r.canVolume = true;
        }
        else
        {
            LLViewerMediaImpl* impl = m.source == sspop::Source::ParcelMedia ? LLViewerParcelMedia::getInstance()->getParcelMedia().get()
                                                                             : mi->getMediaImplFromTextureID(id);
            r.canVolume = impl != nullptr && video;
            r.level     = impl ? impl->getVolume() : 0.f;
            r.canZoom   = impl != nullptr && m.source != sspop::Source::ParcelMedia;
            r.zoom      = LLViewerMediaFocus::getInstance()->isZoomedOnMedia(id) ? "Zoom out" : "Zoom in";
        }
        r.level = sspop::clampTo(r.level, sspop::kLevel);
        r.text  = sspop::percent(r.level);
        r.fill  = sspop::fill(r.level, sspop::kLevel);
        s->media.push_back(r);
        s->mediaIds.push_back(m.id);
    }
    s->empty = (music || video) ? "Nothing plays nearby." : "Streaming music and media are off.";
    for (const char* v : { "media", "empty", "canPlayAll", "canStopAll", "filter" })
        dirty(s, v);
}

// A select's value set by code: its change event is not someone's choice.
void setSelect(State* s, const char* id, const std::string& value)
{
    auto* select = s->doc ? dynamic_cast<Rml::ElementFormControlSelect*>(s->doc->GetElementById(id)) : nullptr;
    if (!select || select->GetValue() == value)
        return;
    s->settingSelect = true;
    select->SetValue(value);
    s->settingSelect = false;
}

void listPresets(State* s)
{
    // (a directory listing: on opening and after a choice, never per frame)
    LLPresetsManager::preset_name_list_t names;
    LLPresetsManager::getInstance()->loadPresetNamesFromDir(PRESETS_GRAPHIC, names, DEFAULT_TOP);
    std::string active = gSavedSettings.getString("PresetGraphicActive");
    if (active == PRESETS_DEFAULT)
        active = LLTrans::getString(PRESETS_DEFAULT);
    s->presets.clear();
    bool found = false;
    for (const std::string& n : names)
    {
        OptRow o;
        o.label = o.value = n;
        o.on              = n == active;
        found |= o.on;
        s->presets.push_back(o);
    }
    if (!found) // values changed by hand since the last preset: no preset in force
        s->presets.insert(s->presets.begin(), OptRow{ "None", "", true, false, false });
    s->presetNow = found ? active : std::string();
    s->selectsRebuilt = 2;   // (its change for the first preset is not a choice: it would load that preset)
    dirty(s, "presets");
}

void refreshGraphics(State* s)
{
    s->quality     = sspop::qualityStop(float(gSavedSettings.getU32("RenderQualityPerformance")));
    s->qualityFill = sspop::fill(float(s->quality), sspop::kQuality);
    s->draw        = sspop::clampTo(gSavedSettings.getF32("RenderFarClip"), sspop::kDrawDistance);
    s->drawText    = sspop::metres(s->draw);
    s->drawFill    = sspop::fill(s->draw, sspop::kDrawDistance);
    s->arc         = int(sspop::clampTo(float(gSavedSettings.getU32("IndirectMaxComplexity")), sspop::kComplexity));
    s->arcText     = sspop::complexityText(s->arc);
    s->arcFill     = sspop::fill(float(s->arc), sspop::kComplexity);
    s->bright      = sspop::clampTo(gSavedSettings.getF32("RenderExposure"), sspop::kBrightness);
    s->brightText  = sspop::tenths(s->bright);
    s->brightFill  = sspop::fill(s->bright, sspop::kBrightness);
    const bool dlss = LLVKNeuralRecon::instance().available();
    std::vector<OptRow> upscalers;
    for (const sspop::Upscaler& u : sspop::kUpscalers)
        upscalers.push_back({ u.label, std::to_string(u.value), false, false, sspop::upscalerNeedsDlss(u.value) && !dlss });
    s->upscalerNow = std::to_string(gSavedSettings.getU32("RenderVKUpscaler"));
    // (the list only when it changed: every rebuild drops the select's choice, see selectsRebuilt -- the periodic
    // refresh rebuilt it, and its "Off (native)" change turned upscaling off while the popover was open)
    if (upscalers != s->upscalers)
    {
        s->upscalers = std::move(upscalers);
        s->selectsRebuilt = 2;
        dirty(s, "upscalers");
    }
    for (const char* v : { "quality", "qualityFill", "draw", "drawText", "drawFill", "arc", "arcText", "arcFill", "bright", "brightText",
                           "brightFill" })
        dirty(s, v);
}

void listCamera(State* s)
{
    LLPresetsManager::preset_name_list_t names;
    LLPresetsManager::getInstance()->loadPresetNamesFromDir(PRESETS_CAMERA, names, DEFAULT_BOTTOM);
    const std::vector<sspop::Preset> rows =
        sspop::cameraRows(std::vector<std::string>(names.begin(), names.end()), gSavedSettings.getString("PresetCameraActive"));
    s->camera.clear();
    bool saved = false;
    for (const sspop::Preset& p : rows)
    {
        OptRow o;
        o.label = p.label;
        o.value = p.name;
        o.on    = p.on;
        o.first = !p.view && !saved && rows.front().view; // the line and "Saved" under the views
        saved |= !p.view;
        s->camera.push_back(o);
    }
    dirty(s, "camera");
}

void refreshGestures(State* s)
{
    const SLGestureSets& sets = SLGestureSets::instance();
    s->gestures.clear();
    for (const auto& entry : sets.getSets())
        s->gestures.push_back({ entry.first, entry.first, entry.first == sets.getLastApplied(), false, false });
    s->empty = "No sets yet. Make one in Manage gesture sets.";
    dirty(s, "gestures");
    dirty(s, "empty");
}

// What the open popover shows, now; `opening`: the lists read from disk too.
void refresh(State* s, bool opening)
{
    switch (s->pops.open)
    {
        case sspop::Kind::Volume: refreshVolume(s); break;
        case sspop::Kind::Media: refreshMedia(s); break;
        case sspop::Kind::Graphics:
            if (opening)
                listPresets(s);
            refreshGraphics(s);
            break;
        case sspop::Kind::Camera:
            if (opening)
                listCamera(s);
            break;
        case sspop::Kind::Gestures: refreshGestures(s); break;
        default: break;
    }
}

// The selects after the document laid them out (their options come from the model).
void syncSelects(State* s)
{
    if (s->pops.open != sspop::Kind::Graphics)
        return;
    setSelect(s, "sp-preset", s->presetNow);
    setSelect(s, "sp-upscaler", s->upscalerNow);
    if (s->selectsRebuilt > 0)
        --s->selectsRebuilt;
}

// ---- placement ----------------------------------------------------------------------------------
void place(State* s)
{
    Rml::Element* pop = s->doc ? s->doc->GetElementById("pop") : nullptr;
    if (!pop)
        return;
    const SSNewUIStatusPopover::Frame& f = s->frame;
    // centred under its icon where it fits, shifted only as far as the window's edge needs (sspop::centredLeft)
    const sspop::Kind k     = s->pops.open;
    const float       left  = sspop::centredLeft(f.centre[int(k)], sspop::widthOf(k), f.width);
    pop->SetProperty("right", "auto");
    pop->SetProperty("left", std::to_string(int(std::lround(left))) + "dp");
    // under the status area, or above it while it is in the window's lower half (the top bar at the bottom)
    if (sspop::opensAbove(f.top, f.bottom, f.height))
    {
        pop->SetProperty("top", "auto");
        pop->SetProperty("bottom", std::to_string(int(std::lround(f.height - f.top)) + kGapDp) + "dp");
    }
    else
    {
        pop->SetProperty("bottom", "auto");
        pop->SetProperty("top", std::to_string(int(std::lround(f.bottom)) + kGapDp) + "dp");
    }
}

// ---- open, close --------------------------------------------------------------------------------
void releaseKeyboard(State* s)
{
    if (s->keyboard && gFocusMgr.getKeyboardFocus() == s->keyboard)
        gFocusMgr.setKeyboardFocus(nullptr);
    s->keyboard = nullptr;
    if (s->context)
        if (Rml::Element* focus = s->context->GetFocusElement(); focus && focus->GetOwnerDocument() == s->doc)
            ssnewui::leaveField(focus);
}

// The document after the rules changed what is open.
void applyOpen(State* s, bool opened)
{
    const std::string kind = sspop::nameOf(s->pops.open);
    if (kind != s->kind)
    {
        s->kind = kind;
        dirty(s, "kind");
        s->chosen.clear();
    }
    if (s->scrim != s->pops.scrim())
    {
        s->scrim = s->pops.scrim();
        dirty(s, "scrim");
    }
    s->linkLabel = sspop::linkOf(s->pops.open).label;
    dirty(s, "linkLabel");
    if (s->pops.open == sspop::Kind::None)
    {
        releaseKeyboard(s);
        s->pressOnPop = false;
        return;
    }
    if (opened)
    {
        s->doc->PullToFront(); // over the status area and a window raised since
        refresh(s, true);
        s->nextRefresh = LLTimer::getTotalSeconds() + kRefreshPeriod;
    }
    place(s);
    if (!s->pops.takesFocus())
        releaseKeyboard(s);
}

// The first control, with the keyboard (opened by its command from the keyboard).
void takeKeyboard(State* s)
{
    if (!s->pops.takesFocus() || s->keyboard)
        return;
    s->context->Update(); // the popover's rows laid out
    syncSelects(s);
    Rml::Element* pop = s->doc->GetElementById("pop");
    Rml::Element* first = nullptr;
    if (pop)
    {
        Rml::ElementList found;
        for (const char* tag : { "input", "select" })
        {
            pop->GetElementsByTagName(found, tag);
            if (!found.empty())
                break;
        }
        if (!found.empty())
            first = found.front();
        else
        {
            pop->QuerySelectorAll(found, ".sp-opt, .seg, .sp-link");
            if (!found.empty())
                first = found.front();
        }
    }
    if (first && SSNewUI::instance().takeKeyboard(first))
        s->keyboard = gFocusMgr.getKeyboardFocus();
}

void openSettingsAt(const sspop::Link& link)
{
    if (link.classic)
    {
        LLFloaterReg::showInstance(link.floater);
        return;
    }
    if (!LLFloaterReg::canShowInstance("preferences", LLSD()))
        return; // (RLVa: as the Settings command would be refused)
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active())
    {
        LLFloaterReg::showInstance("preferences"); // the classic interface's own
        return;
    }
    SSNewUIWindow* window = windows.open("preferences");
    if (!window)
        return;
    const int row = sssearch::placementOf(link.floater, link.control, link.setting);
    if (row >= 0)
        window->reveal("row:" + std::to_string(row));
    else if (const char* area = ssprefs::settingsDestination(link.floater); area && *area)
        window->reveal(area);
}

// ---- the document's events ----------------------------------------------------------------------
void bindEvents(Rml::DataModelConstructor& m)
{
    m.BindEventCallback("close", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                        { SSNewUIStatusPopover::instance().close(); });
    m.BindEventCallback("link", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                        {
                            State* s = gState;
                            if (!s)
                                return;
                            const sspop::Link link = sspop::linkOf(s->pops.open);
                            SSNewUIStatusPopover::instance().close();
                            openSettingsAt(link);
                        });
    // volume: a row's mute switch, its level (the classic slider unmutes its channel, Vol.setControlFalse)
    m.BindEventCallback("mute", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            const int i = argIndex(a);
                            if (!s || i < 0 || i >= sspop::kChannelCount || (i > 0 && gSavedSettings.getBOOL("MuteAudio")))
                                return;
                            const char* mute = sspop::kChannels[i].mute;
                            gSavedSettings.setBOOL(mute, !gSavedSettings.getBOOL(mute));
                            refreshVolume(s);
                        });
    m.BindEventCallback("level", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            const int i = argIndex(a);
                            if (!s || i < 0 || i >= sspop::kChannelCount || a.size() < 2)
                                return;
                            const sspop::Channel& c = sspop::kChannels[i];
                            const float v = sspop::snap(number(a[1]), sspop::kLevel);
                            if (std::fabs(gSavedSettings.getF32(c.level) - v) < 1e-4f)
                                return; // (the document setting the value it shows)
                            if (i > 0 && gSavedSettings.getBOOL("MuteAudio"))
                                return;
                            gSavedSettings.setF32(c.level, v);
                            gSavedSettings.setBOOL(c.mute, false);
                            refreshVolume(s);
                        });
    // media
    m.BindEventCallback("filter", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            if (!s)
                                return;
                            s->filter = int(sspop::filterOf(argIndex(a)));
                            refreshMedia(s);
                        });
    m.BindEventCallback("choose", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            const int i = argIndex(a);
                            if (!s || i < 0 || size_t(i) >= s->mediaIds.size())
                                return;
                            s->chosen = s->chosen == s->mediaIds[i] ? std::string() : s->mediaIds[i];
                            refreshMedia(s);
                        });
    m.BindEventCallback("act", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& a)
                        {
                            ev.StopPropagation(); // the button, not the row's choice
                            State* s = gState;
                            const int i = argIndex(a);
                            LLPanelNearByMedia* panel = nearbyMedia();
                            if (!s || !panel || i < 0 || size_t(i) >= s->media.size())
                                return;
                            const LLUUID id(s->mediaIds[i]);
                            const MediaRow& r = s->media[i];
                            if (!r.playing)
                                panel->playRow(id);
                            else if (r.tip == "Pause")
                                panel->pauseRow(id);
                            else
                                panel->stopRow(id);
                            refreshMedia(s);
                        });
    m.BindEventCallback("mediaLevel", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            const int i = argIndex(a);
                            LLPanelNearByMedia* panel = nearbyMedia();
                            if (!s || !panel || i < 0 || size_t(i) >= s->media.size() || a.size() < 2)
                                return;
                            const float v = sspop::snap(number(a[1]), sspop::kLevel);
                            if (std::fabs(s->media[i].level - v) < 1e-4f)
                                return;
                            panel->setRowVolume(LLUUID(s->mediaIds[i]), v);
                            refreshMedia(s);
                        });
    m.BindEventCallback("zoom", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            const int i = argIndex(a);
                            LLPanelNearByMedia* panel = nearbyMedia();
                            if (!s || !panel || i < 0 || size_t(i) >= s->media.size())
                                return;
                            const LLUUID id(s->mediaIds[i]);
                            if (LLViewerMediaFocus::getInstance()->isZoomedOnMedia(id))
                                panel->unzoom();
                            else
                                panel->zoomRow(id);
                            refreshMedia(s);
                        });
    m.BindEventCallback("playAll", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                        {
                            State* s = gState;
                            if (LLPanelNearByMedia* panel = nearbyMedia(); s && panel && s->canPlayAll)
                            {
                                panel->enableAll();
                                refreshMedia(s);
                            }
                        });
    m.BindEventCallback("stopAll", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                        {
                            State* s = gState;
                            if (LLPanelNearByMedia* panel = nearbyMedia(); s && panel && s->canStopAll)
                            {
                                panel->disableAll();
                                refreshMedia(s);
                            }
                        });
    // graphics
    m.BindEventCallback("quality", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            if (!s || a.empty())
                                return;
                            const U32 last  = gSavedSettings.getU32("RenderQualityPerformance");
                            const U32 level = U32(sspop::qualityStop(number(a[0])));
                            if (level == last)
                                return;
                            gSavedSettings.setU32("RenderQualityPerformance", level); // (the classic slider's control)
                            LLFloaterPreference::changeQuality(level, last, [](U32) { if (gState) refreshGraphics(gState); });
                        });
    m.BindEventCallback("preset", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            if (!s || a.empty() || s->settingSelect || s->selectsRebuilt > 0
                                || s->pops.open != sspop::Kind::Graphics)   // (a closed popover's select is no choice)
                                return;
                            const std::string name = a[0].Get<Rml::String>();
                            if (name.empty() || name == s->presetNow)
                                return;
                            LLPresetsManager::getInstance()->loadPreset(PRESETS_GRAPHIC, name);
                            listPresets(s);
                            refreshGraphics(s);
                        });
    m.BindEventCallback("draw", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            if (!s || a.empty())
                                return;
                            const float v = sspop::snap(number(a[0]), sspop::kDrawDistance);
                            if (std::fabs(gSavedSettings.getF32("RenderFarClip") - v) < 0.5f)
                                return;
                            gSavedSettings.setF32("RenderFarClip", v);
                            refreshGraphics(s);
                        });
    m.BindEventCallback("arc", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            if (!s || a.empty())
                                return;
                            const U32 v = U32(sspop::snap(number(a[0]), sspop::kComplexity));
                            if (gSavedSettings.getU32("IndirectMaxComplexity") == v)
                                return;
                            gSavedSettings.setU32("IndirectMaxComplexity", v);
                            LLAvatarComplexityControls::setMaxComplexity(v);
                            refreshGraphics(s);
                        });
    m.BindEventCallback("bright", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            if (!s || a.empty())
                                return;
                            const float v = sspop::snap(number(a[0]), sspop::kBrightness);
                            if (std::fabs(gSavedSettings.getF32("RenderExposure") - v) < 1e-3f)
                                return;
                            gSavedSettings.setF32("RenderExposure", v);
                            refreshGraphics(s);
                        });
    m.BindEventCallback("upscaler", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            if (!s || a.empty() || s->settingSelect || s->selectsRebuilt > 0
                                || s->pops.open != sspop::Kind::Graphics)   // (a closed popover's select is no choice)
                                return;
                            const std::string value = a[0].Get<Rml::String>();
                            const int v = std::atoi(value.c_str());
                            if (value.empty() || value == s->upscalerNow || v < 0 || v >= sspop::kUpscalerCount)
                                return;
                            if (sspop::upscalerNeedsDlss(v) && !LLVKNeuralRecon::instance().available())
                                return;
                            gSavedSettings.setU32("RenderVKUpscaler", U32(v));
                            refreshGraphics(s);
                        });
    // camera, gestures: a choice ends the popover (as the classic pull-downs)
    m.BindEventCallback("pick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        {
                            State* s = gState;
                            const int i = argIndex(a);
                            if (!s || i < 0)
                                return;
                            if (s->pops.open == sspop::Kind::Camera && size_t(i) < s->camera.size())
                            {
                                const std::string name = s->camera[i].value;
                                SSNewUIStatusPopover::instance().close();
                                LLFloaterCamera::switchToPreset(name);
                            }
                            else if (s->pops.open == sspop::Kind::Gestures && size_t(i) < s->gestures.size())
                            {
                                const std::string name = s->gestures[i].value;
                                SSNewUIStatusPopover::instance().close();
                                SLGestureSets::instance().applySet(name);
                            }
                        });
}
} // namespace

SSNewUIStatusPopover& SSNewUIStatusPopover::instance()
{
    static SSNewUIStatusPopover popover;
    return popover;
}

bool SSNewUIStatusPopover::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context = context;
        for (const char* f : sspop::kFilterLabels)
            s->filters.push_back(f);
        for (int t = 0; t < sspop::kQualityStops; ++t)
            s->ticks.push_back(sspop::fill(float(t), sspop::kQuality));
        Rml::DataModelConstructor m = context->CreateDataModel("spop");
        if (!m)
            throw std::bad_alloc();
        if (auto r = m.RegisterStruct<VolRow>())
        {
            r.RegisterMember("label", &VolRow::label);
            r.RegisterMember("text", &VolRow::text);
            r.RegisterMember("tip", &VolRow::tip);
            r.RegisterMember("fill", &VolRow::fill);
            r.RegisterMember("icon", &VolRow::icon);
            r.RegisterMember("level", &VolRow::level);
            r.RegisterMember("muted", &VolRow::muted);
            r.RegisterMember("off", &VolRow::off);
        }
        m.RegisterArray<std::vector<VolRow>>();
        if (auto r = m.RegisterStruct<MediaRow>())
        {
            r.RegisterMember("name", &MediaRow::name);
            r.RegisterMember("full", &MediaRow::full);
            r.RegisterMember("kind", &MediaRow::kind);
            r.RegisterMember("tip", &MediaRow::tip);
            r.RegisterMember("zoom", &MediaRow::zoom);
            r.RegisterMember("text", &MediaRow::text);
            r.RegisterMember("fill", &MediaRow::fill);
            r.RegisterMember("icon", &MediaRow::icon);
            r.RegisterMember("level", &MediaRow::level);
            r.RegisterMember("playing", &MediaRow::playing);
            r.RegisterMember("chosen", &MediaRow::chosen);
            r.RegisterMember("canZoom", &MediaRow::canZoom);
            r.RegisterMember("canVolume", &MediaRow::canVolume);
        }
        m.RegisterArray<std::vector<MediaRow>>();
        if (auto r = m.RegisterStruct<OptRow>())
        {
            r.RegisterMember("label", &OptRow::label);
            r.RegisterMember("value", &OptRow::value);
            r.RegisterMember("on", &OptRow::on);
            r.RegisterMember("first", &OptRow::first);
            r.RegisterMember("off", &OptRow::off);
        }
        m.RegisterArray<std::vector<OptRow>>();
        m.RegisterArray<std::vector<std::string>>();
        m.Bind("kind", &s->kind);
        m.Bind("scrim", &s->scrim);
        m.Bind("linkLabel", &s->linkLabel);
        m.Bind("vol", &s->vol);
        m.Bind("filters", &s->filters);
        m.Bind("filter", &s->filter);
        m.Bind("media", &s->media);
        m.Bind("empty", &s->empty);
        m.Bind("canPlayAll", &s->canPlayAll);
        m.Bind("canStopAll", &s->canStopAll);
        m.Bind("quality", &s->quality);
        m.Bind("qualityFill", &s->qualityFill);
        m.Bind("ticks", &s->ticks);
        m.Bind("presets", &s->presets);
        m.Bind("upscalers", &s->upscalers);
        m.Bind("draw", &s->draw);
        m.Bind("drawText", &s->drawText);
        m.Bind("drawFill", &s->drawFill);
        m.Bind("arc", &s->arc);
        m.Bind("arcText", &s->arcText);
        m.Bind("arcFill", &s->arcFill);
        m.Bind("bright", &s->bright);
        m.Bind("brightText", &s->brightText);
        m.Bind("brightFill", &s->brightFill);
        m.Bind("camera", &s->camera);
        m.Bind("gestures", &s->gestures);
        bindEvents(m);
        s->model = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        delete s;
        return false;
    }
    gState = s;
    s->doc = load(SSNewUIStatusDocs::kStatusPopRml, "newui-statuspop.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    return true;
}

bool SSNewUIStatusPopover::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    Rml::ElementDocument* fresh = load(SSNewUIStatusDocs::kStatusPopRml, "newui-statuspop.rml");
    if (!fresh)
        return false;
    releaseKeyboard(s);
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    s->model.DirtyAllVariables();
    s->selectsRebuilt = 2;   // (the fresh document's selects are built again: their first-option changes are no choice)
    if (s->pops.open != sspop::Kind::None)
        place(s);
    s->changed = true;
    return true;
}

void SSNewUIStatusPopover::stop()
{
    State* s = gState;
    if (!s)
        return;
    releaseKeyboard(s);
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("spop");
    delete s;
    gState = nullptr;
}

bool SSNewUIStatusPopover::ownsDocument(const Rml::ElementDocument* doc) const
{
    return gState && doc && doc == gState->doc;
}

sspop::Kind SSNewUIStatusPopover::open() const
{
    return gState ? gState->pops.open : sspop::Kind::None;
}

void SSNewUIStatusPopover::close()
{
    State* s = gState;
    if (s && s->pops.close())
        applyOpen(s, false);
}

void SSNewUIStatusPopover::click(sspop::Kind kind)
{
    State* s = gState;
    if (!s || !s->frame.shown || sspop::clickOf(kind) != sspop::Click::Open)
        return;
    const sspop::Kind before = s->pops.open;
    if (s->pops.press(kind, sspop::How::Pressed))
        applyOpen(s, s->pops.open != before);
}

void SSNewUIStatusPopover::command(sspop::Kind kind)
{
    State* s = gState;
    if (!s || !s->frame.shown)
        return;
    // Enter chose it on the command surface: the keyboard goes in; a pin clicked is a press
    const bool key = gKeyboard && gKeyboard->getKeyDown(KEY_RETURN);
    const sspop::Kind before = s->pops.open;
    if (s->pops.press(kind, key ? sspop::How::Keyboard : sspop::How::Pressed))
    {
        applyOpen(s, s->pops.open != before);
        takeKeyboard(s);
    }
}

bool SSNewUIStatusPopover::rightPress(Rml::Element* hover)
{
    State* s = gState;
    if (!s || !hover)
        return false;
    if (hover->GetOwnerDocument() == s->doc)
    {
        if (hover->GetId() == "pscrim")
            close(); // outside it: closed, as a left press there
        return true; // on it: kept, no menu through it (rule 7.13)
    }
    for (Rml::Element* e = hover; e && e != hover->GetOwnerDocument(); e = e->GetParentNode())
        if (const sspop::Kind k = sspop::kindOfPart(e->GetId()); k != sspop::Kind::None)
        {
            const sspop::Kind before = s->pops.open;
            if (s->pops.press(k, sspop::How::Pressed))
                applyOpen(s, s->pops.open != before);
            return true;
        }
    return false;
}

bool SSNewUIStatusPopover::handleKey(KEY key, MASK mask)
{
    State* s = gState;
    if (!s || s->pops.open == sspop::Kind::None)
        return false;
    if (key == KEY_ESCAPE)
    {
        close(); // rule 2.7: the popover first
        return true;
    }
    if (!s->pops.takesFocus() || !s->keyboard || gFocusMgr.getKeyboardFocus() != s->keyboard)
        return false;
    const int mods = (mask & MASK_SHIFT) ? Rml::Input::KM_SHIFT : 0;
    Rml::Element* focus = s->context->GetFocusElement();
    const bool    inSelect = focus && dynamic_cast<Rml::ElementFormControlSelect*>(focus);
    if (inSelect && (key == KEY_UP || key == KEY_DOWN || key == KEY_RETURN || key == ' '))
    {
        auto* select = static_cast<Rml::ElementFormControlSelect*>(focus);
        if (key == KEY_RETURN || key == ' ')
        {
            if (select->IsSelectBoxVisible())
                select->HideSelectBox();
            else
                select->ShowSelectBox();
        }
        else
        {
            int next = select->GetSelection() + (key == KEY_UP ? -1 : 1);
            while (next >= 0 && next < select->GetNumOptions())
            {
                if (Rml::Element* o = select->GetOption(next); o && !o->HasAttribute("disabled"))
                {
                    select->SetSelection(next);
                    break;
                }
                next += key == KEY_UP ? -1 : 1;
            }
        }
    }
    else if (key == KEY_TAB || key == KEY_DOWN)
        s->context->ProcessKeyDown(Rml::Input::KI_TAB, key == KEY_TAB ? mods : 0);
    else if (key == KEY_UP)
        s->context->ProcessKeyDown(Rml::Input::KI_TAB, Rml::Input::KM_SHIFT);
    else if (key == KEY_LEFT || key == KEY_RIGHT)
        s->context->ProcessKeyDown(key == KEY_LEFT ? Rml::Input::KI_LEFT : Rml::Input::KI_RIGHT, mods);
    else if ((key == KEY_RETURN || key == ' ') && focus && focus->GetOwnerDocument() == s->doc)
        focus->Click();
    s->changed = true;
    return true; // its keys while it holds the keyboard: none reach the world
}

bool SSNewUIStatusPopover::sync(const Frame& frame)
{
    State* s = gState;
    if (!s || !s->doc)
        return false;
    bool moved = frame.right != s->frame.right || frame.top != s->frame.top || frame.bottom != s->frame.bottom ||
                       frame.width != s->frame.width || frame.height != s->frame.height;
    for (int k = 0; k < 6; ++k)
        moved |= std::fabs(frame.centre[k] - s->frame.centre[k]) > 0.25f || sspop::finite(frame.centre[k]) != sspop::finite(s->frame.centre[k]);
    s->frame = frame;
    // the pointer on the popover (not its scrim), and a press made there still held (a slider dragged)
    Rml::Element* hover = s->context->GetHoverElement();
    const bool onPop = hover && hover->GetOwnerDocument() == s->doc && hover != s->doc && hover->GetId() != "pscrim";
    const bool down  = gViewerWindow && (gViewerWindow->getLeftMouseDown() || gViewerWindow->getRightMouseDown());
    if (down && !s->wasDown)
        s->pressOnPop = onPop;
    else if (!down)
        s->pressOnPop = false;
    s->wasDown = down;
    sspop::In in;
    in.over        = sspop::kindOfPart(frame.over);
    in.overPopover = onPop;
    in.held        = down && s->pressOnPop;
    in.buttonDown  = down;
    in.mouselook   = !frame.shown;
    in.menu        = frame.menu;
    const sspop::Kind before = s->pops.open;
    const F64         now    = LLTimer::getTotalSeconds();
    if (s->pops.update(in, now))
        applyOpen(s, s->pops.open != before && s->pops.open != sspop::Kind::None);
    else if (moved && s->pops.open != sspop::Kind::None)
        place(s);
    if (s->pops.open != sspop::Kind::None)
    {
        if (now >= s->nextRefresh)
        {
            s->nextRefresh = now + kRefreshPeriod;
            refresh(s, false);
        }
        syncSelects(s);
    }
    // a rest or a grace running: frames until it ends
    if (s->pops.resting != sspop::Kind::None || s->pops.leftAt >= 0.0)
        s->changed = true;
    const bool changed = s->changed;
    s->changed = false;
    return changed;
}
