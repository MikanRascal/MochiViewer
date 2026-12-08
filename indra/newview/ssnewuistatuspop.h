// #703 The status area's popovers (decision 15, option A of board 15): the rules, in standard C++ only
// (scripts/check/test_newui_status_pop.cpp). The controller (ssnewuistatuspopover.cpp) shows them in the
// kit (ssnewuistatusdocs.h kStatusPopRml) and acts through the classic code; nothing here touches the
// viewer.
//
// Five icons of the status area open a popover under the status area, right-aligned to it: volume,
// media, graphics presets, camera presets, gestures (the classic pull-downs' jobs).
//  - Pointing: a rest of 0.3 s on the icon opens it (as the build did for the pull-downs); it takes no
//    focus and leaves 0.3 s after the pointer is off both the icon and the popover (the pins' grace,
//    rule 2.3), never while a press made on it is held (a slider dragged off it, rule 2.5). Resting on
//    the next icon swaps it. Nothing opens while a mouse button is held, in mouselook or with a menu open.
//  - Pressed: a right-click on the icon (rule 7.8), or a click on the graphics, camera and gestures
//    icons, opens it at once and keeps it until a press outside it (its clear scrim), Esc, a choice that
//    ends it, or the same press again. A click keeps its job on the other two: volume mutes all, media
//    plays or pauses all.
//  - Keyboard: its command (Ctrl+K) opens it with the keyboard in it; only then does it take focus.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace sspop
{
enum class Kind
{
    None,
    Volume,
    Media,
    Graphics, // graphics presets
    Camera,   // camera presets
    Gestures  // gesture sets
};

// The status area's part (ssnewuistatusdocs.h) and the popover it opens.
inline Kind kindOfPart(const std::string& id)
{
    if (id == "st-volume") return Kind::Volume;
    if (id == "st-media") return Kind::Media;
    if (id == "st-presets") return Kind::Graphics;
    if (id == "st-camera") return Kind::Camera;
    if (id == "st-gestures") return Kind::Gestures;
    return Kind::None;
}
inline const char* partOf(Kind k)
{
    switch (k)
    {
        case Kind::Volume: return "st-volume";
        case Kind::Media: return "st-media";
        case Kind::Graphics: return "st-presets";
        case Kind::Camera: return "st-camera";
        case Kind::Gestures: return "st-gestures";
        default: return "";
    }
}
// The document's name for it (the data model's `kind`, the commands' ids).
inline const char* nameOf(Kind k)
{
    switch (k)
    {
        case Kind::Volume: return "volume";
        case Kind::Media: return "media";
        case Kind::Graphics: return "graphics";
        case Kind::Camera: return "camera";
        case Kind::Gestures: return "gestures";
        default: return "";
    }
}
inline Kind kindOfName(const std::string& name)
{
    for (Kind k : { Kind::Volume, Kind::Media, Kind::Graphics, Kind::Camera, Kind::Gestures })
        if (name == nameOf(k))
            return k;
    return Kind::None;
}

// What a left click on the icon does.
enum class Click
{
    MuteAll,      // volume: all sound off / on (MuteAudio)
    PlayPauseAll, // media: every stream paused / played
    Open          // the popover, kept
};
inline Click clickOf(Kind k)
{
    return k == Kind::Volume ? Click::MuteAll : k == Kind::Media ? Click::PlayPauseAll : Click::Open;
}

enum class How
{
    Pointing, // a rest on the icon: no focus, leaves with the pointer
    Pressed,  // a right-click or a click: kept, no focus
    Keyboard  // its command: kept, the keyboard in it
};

// What the pointer does this frame.
struct In
{
    Kind over        = Kind::None; // the icon under the pointer
    bool overPopover = false;      // the pointer is on the open popover
    bool held        = false;      // a press made on the popover is still held (a slider dragged)
    bool buttonDown  = false;      // a mouse button is held
    bool mouselook   = false;      // or the status area hidden
    bool menu        = false;      // a menu of the status area or the Menu is open
};

struct Popovers
{
    static constexpr double kRestSec  = 0.3;
    static constexpr double kGraceSec = 0.3;
    static constexpr double kSlack    = 1e-6; // a frame time of exactly 300 ms counts

    Kind   open      = Kind::None;
    How    how       = How::Pointing;
    Kind   resting   = Kind::None; // the icon the pointer rests on (not the open one)
    double restSince = -1.0;
    double leftAt    = -1.0;       // the pointer left the icon and the popover (-1: on them)

    bool takesFocus() const { return open != Kind::None && how == How::Keyboard; }
    bool scrim() const { return open != Kind::None && how != How::Pointing; }

    bool close()
    {
        const bool was = open != Kind::None;
        open      = Kind::None;
        how       = How::Pointing;
        resting   = Kind::None;
        restSince = leftAt = -1.0;
        return was;
    }

    // A right-click, a click that opens, a key: open `k` kept; open by a press already, it closes
    // (a key on one a press opened gives it the keyboard). True when it changed.
    bool press(Kind k, How h)
    {
        if (k == Kind::None)
            return false;
        if (open == k && how != How::Pointing)
        {
            if (h == How::Keyboard && how != How::Keyboard)
            {
                how = How::Keyboard;
                return true;
            }
            return close();
        }
        open      = k;
        how       = h == How::Pointing ? How::Pressed : h;
        resting   = Kind::None;
        restSince = leftAt = -1.0;
        return true;
    }

    // Once a frame; true when the open popover changed.
    bool update(const In& in, double now)
    {
        if (in.mouselook || in.menu)
            return close();
        if (open != Kind::None && how != How::Pointing)
        {
            resting   = Kind::None;
            restSince = leftAt = -1.0;
            return false;
        }
        if (open != Kind::None && (in.held || in.over == open || in.overPopover))
        {
            leftAt    = -1.0;
            resting   = Kind::None;
            restSince = -1.0;
            return false;
        }
        // a rest on an icon (the first, or the next one: the popover swaps)
        if (in.over != Kind::None && in.over != open && !in.buttonDown)
        {
            if (resting != in.over)
            {
                resting   = in.over;
                restSince = now;
            }
            if (now - restSince >= kRestSec - kSlack)
            {
                open      = in.over;
                how       = How::Pointing;
                resting   = Kind::None;
                restSince = leftAt = -1.0;
                return true;
            }
        }
        else
        {
            resting   = Kind::None;
            restSince = -1.0;
        }
        if (open != Kind::None)
        {
            if (leftAt < 0.0)
                leftAt = now;
            else if (now - leftAt >= kGraceSec - kSlack)
                return close();
        }
        return false;
    }
};

// ---- sliders -------------------------------------------------------------------------------------
// Finite by the bits: the Windows build is /fp:fast, which folds std::isfinite and NaN comparisons
// away (as ssstatus::finiteBits; the check runs the tests under -ffast-math too).
inline bool finite(double v)
{
    std::uint64_t u = 0;
    std::memcpy(&u, &v, sizeof u);
    return (u & 0x7ff0000000000000ull) != 0x7ff0000000000000ull;
}
struct Range
{
    float min, max, step;
};
inline float clampTo(float v, const Range& r)
{
    if (!finite(v) || v < r.min)
        return r.min;
    return v > r.max ? r.max : v;
}
// To the slider's step from its start.
inline float snap(float v, const Range& r)
{
    const float c = clampTo(v, r);
    if (r.step <= 0.f)
        return c;
    const long  n = std::lround((c - r.min) / r.step);
    return clampTo(r.min + float(n) * r.step, r);
}
// How far the slider's fill runs ("62.5%"): to the thumb's centre (the document offsets it by half a
// thumb, ssnewuistatusdocs.h .sp-fill).
inline std::string fill(float v, const Range& r)
{
    const float span = r.max - r.min;
    const float p    = span > 0.f ? (clampTo(v, r) - r.min) / span * 100.f : 0.f;
    char        buf[24];
    std::snprintf(buf, sizeof(buf), "%.2f", double(p));
    std::string s = buf;
    while (!s.empty() && s.back() == '0')
        s.pop_back();
    if (!s.empty() && s.back() == '.')
        s.pop_back();
    return s + "%";
}

// ---- volume --------------------------------------------------------------------------------------
// The classic volume pull-down's sliders and mute buttons (panel_volume_pulldown.xml), in board 15's
// order: All first, then by how often each is changed.
struct Channel
{
    const char* label;
    const char* level; // F32 0..1
    const char* mute;  // BOOL
};
inline constexpr Channel kChannels[] = {
    { "All", "AudioLevelMaster", "MuteAudio" },  { "Voice", "AudioLevelVoice", "MuteVoice" },
    { "Music", "AudioLevelMusic", "MuteMusic" }, { "Media", "AudioLevelMedia", "MuteMedia" },
    { "Sounds", "AudioLevelSFX", "MuteSounds" }, { "Ambient", "AudioLevelAmbient", "MuteAmbient" },
    { "Interface", "AudioLevelUI", "MuteUI" }, // the classic "Buttons" (rule 4.1)
};
inline constexpr int   kChannelCount = int(sizeof(kChannels) / sizeof(kChannels[0]));
inline constexpr Range kLevel        = { 0.f, 1.f, 0.025f }; // the classic sliders' increment

inline std::string percent(float v)
{
    return std::to_string(int(std::lround(clampTo(v, kLevel) * 100.f))) + "%";
}
// Muted, the row reads "Off" (and shows the crossed speaker).
inline std::string volumeReading(float v, bool muted) { return muted ? std::string("Off") : percent(v); }

// ---- media ---------------------------------------------------------------------------------------
// The classic Show list (All, In this parcel, Outside this parcel, On other avatars) as a segmented choice.
enum class Filter
{
    All,
    ThisParcel,
    Elsewhere,
    OnAvatars
};
inline constexpr const char* kFilterLabels[] = { "All", "This parcel", "Elsewhere", "On avatars" };
inline int classicShowValue(Filter f)
{
    switch (f)
    {
        case Filter::ThisParcel: return 2;
        case Filter::Elsewhere: return 3;
        case Filter::OnAvatars: return 4;
        default: return 0;
    }
}
inline Filter filterOf(int index) { return index >= 0 && index < 4 ? Filter(index) : Filter::All; }

enum class Source
{
    ParcelMedia,
    ParcelMusic,
    Object, // in-world media, on an object or on one's own attachment
    Avatar  // on another avatar
};
struct Media
{
    std::string id, name, url; // url: its address (the row's tip)
    Source      source    = Source::Object;
    bool        inParcel  = true;
    bool        playing   = false;
    bool        timeBased = false; // a stream that pauses (music, video), not a page
    double      distance  = -1.0;  // metres (<0: not known)
    int         rank      = 0;     // the classic list's order: parcel media -2, parcel music -1, then nearest
};
// The classic panel's filter (LLPanelNearByMedia::shouldShow, refreshParcelItems): the parcel's media
// and music only under All and This parcel.
inline bool shows(Filter f, const Media& m)
{
    const bool parcel = m.source == Source::ParcelMedia || m.source == Source::ParcelMusic;
    switch (f)
    {
        case Filter::ThisParcel: return parcel || m.inParcel;
        case Filter::Elsewhere: return !parcel && !m.inParcel;
        case Filter::OnAvatars: return m.source == Source::Avatar;
        default: return true;
    }
}
// What plays first, each part in the classic order.
inline std::vector<Media> arrange(std::vector<Media> all, Filter f)
{
    all.erase(std::remove_if(all.begin(), all.end(), [f](const Media& m) { return !shows(f, m); }), all.end());
    std::stable_sort(all.begin(), all.end(), [](const Media& a, const Media& b)
                     { return a.playing != b.playing ? a.playing : a.rank < b.rank; });
    return all;
}
// Its kind and distance, on the right of the row.
inline std::string kindText(const Media& m)
{
    std::string kind;
    switch (m.source)
    {
        case Source::ParcelMedia: return "Parcel media";
        case Source::ParcelMusic: return "Parcel music";
        case Source::Avatar: kind = "On an avatar"; break;
        default: kind = "Object"; break;
    }
    if (finite(m.distance) && m.distance >= 0.0 && m.distance < 1e7)
        kind += " \xc2\xb7 " + std::to_string(long(std::lround(m.distance))) + " m";
    return kind;
}
// The row's button (the classic panel's Play, Pause and Stop for the selected row).
enum class Act
{
    Play,
    Pause,
    Stop
};
inline Act rowAct(const Media& m) { return m.playing ? (m.timeBased ? Act::Pause : Act::Stop) : Act::Play; }

// ---- camera presets ------------------------------------------------------------------------------
struct Preset
{
    std::string name, label;
    bool        view = false; // one of the three views (Rear, Front, Side)
    bool        on   = false;
};
// The classic list (LLPresetsManager, PRESETS_CAMERA): the three views first, in that order and in
// sentence case, then the saved presets as they come; `active` ticked (PresetCameraActive).
inline std::vector<Preset> cameraRows(const std::vector<std::string>& names, const std::string& active)
{
    static const char* const kViews[][2] = { { "Rear View", "Rear view" }, { "Front View", "Front view" }, { "Side View", "Side view" } };
    std::vector<Preset> out;
    for (const auto& v : kViews)
        if (std::find(names.begin(), names.end(), v[0]) != names.end())
            out.push_back({ v[0], v[1], true, active == v[0] });
    for (const std::string& n : names)
    {
        bool view = false;
        for (const auto& v : kViews)
            view |= n == v[0];
        if (!view)
            out.push_back({ n, n, false, active == n });
    }
    return out;
}
inline int savedCount(const std::vector<Preset>& rows)
{
    return int(std::count_if(rows.begin(), rows.end(), [](const Preset& p) { return !p.view; }));
}

// ---- graphics presets (decision 8.2: the Graphics page's lead rows) --------------------------------
inline constexpr int kQualityStops = 7; // RenderQualityPerformance 0..6
inline const char*   qualityName(int stop)
{
    switch (stop)
    {
        case 0: return "Low";
        case 2: return "Mid";
        case 4: return "High";
        case 6: return "Ultra";
        default: return "";
    }
}
inline int qualityStop(float v)
{
    if (!finite(v) || v < 0.f)
        return 0;
    return std::min(kQualityStops - 1, int(std::lround(std::min(v, 100.f))));
}
inline constexpr Range kQuality      = { 0.f, 6.f, 1.f };
inline constexpr Range kDrawDistance = { 8.f, 4096.f, 8.f };  // DrawDistance (RenderFarClip), panel_preferences_graphics1.xml
inline constexpr Range kComplexity   = { 1.f, 101.f, 1.f };   // IndirectMaxComplexity: 101 = no limit
inline constexpr Range kBrightness   = { 0.5f, 4.f, 0.1f };   // RenderExposure
inline std::string     metres(float v) { return std::to_string(long(std::lround(clampTo(v, kDrawDistance)))) + " m"; }
// LLAvatarComplexityControls' log scale, 20,000 to 350,000 (llfloaterpreference.cpp), short as "350K".
inline std::string complexityText(int index)
{
    if (index >= 101)
        return "No limit";
    const double lo = std::log(20000.0), hi = std::log(350000.0);
    const double arc = std::exp(lo + (std::max(index, 1) - 1) * (hi - lo) / 99.0);
    return std::to_string(long(std::lround(arc)) / 1000) + "K";
}
inline std::string tenths(float v)
{
    const float c = finite(v) && v >= -1e6f && v <= 1e6f ? v : 0.f;
    char        buf[24];
    std::snprintf(buf, sizeof(buf), "%.1f", double(std::lround(c * 10.f)) / 10.0);
    return buf;
}
// The classic Upscaling list (floater_preferences_graphics_advanced.xml UpscaleMode, RenderVKUpscaler);
// the newui-status-pop check holds this table to it.
struct Upscaler
{
    int         value;
    const char* label;
};
inline constexpr Upscaler kUpscalers[] = {
    { 0, "Off (native)" },
    { 1, "FSR Native AA (1x)" },
    { 2, "FSR Quality (1.5x)" },
    { 3, "FSR Balanced (1.7x)" },
    { 4, "FSR Performance (2x)" },
    { 5, "FSR Ultra Performance (3x)" },
    { 6, "FSR Custom (RenderVKRenderScale)" },
    { 7, "DLSS DLAA (1x)" },
    { 8, "DLSS Quality (1.5x)" },
    { 9, "DLSS Balanced (1.7x)" },
    { 10, "DLSS Performance (2x)" },
    { 11, "DLSS Ultra Performance (3x)" },
    { 12, "Spatial Quality (1.5x)" },
    { 13, "Spatial Balanced (1.7x)" },
    { 14, "Spatial Performance (2x)" },
    { 15, "Spatial Ultra Performance (3x)" },
    { 16, "Spatial Custom (RenderVKRenderScale)" },
};
inline constexpr int kUpscalerCount = int(sizeof(kUpscalers) / sizeof(kUpscalers[0]));
// The DLSS choices need the DLSS add-on (greyed without it, as the classic list greys them).
inline bool upscalerNeedsDlss(int value) { return value >= 7 && value <= 11; }

// ---- placement ----------------------------------------------------------------------------------
// Each popover's width (dp), as the document sets it (ssnewuistatusdocs.h #pop.k-*; the check holds
// the two together).
inline float widthOf(Kind k)
{
    switch (k)
    {
        case Kind::Volume: return 292.f;
        case Kind::Media: return 340.f;
        case Kind::Graphics: return 364.f;
        case Kind::Camera:
        case Kind::Gestures: return 224.f;
        default: return 0.f;
    }
}
inline constexpr float kEdgeDp = 4.f; // kept this far inside the window
// Its left edge: centred under its icon (`centre`, dp from the window's left) where it fits, shifted
// only as far as the window's edge needs (owner, in-game 2026-11-29); without an icon box (folded, or
// opened by its command with the status area hidden) at the right edge.
inline float centredLeft(float centre, float width, float view)
{
    float left = finite(centre) ? centre - width * 0.5f : view - kEdgeDp - width;
    left       = std::min(left, view - kEdgeDp - width);
    return std::max(left, kEdgeDp);
}
// Above the status area while it is in the window's lower half (the top bar at the bottom edge).
inline bool opensAbove(float top, float bottom, float view) { return (top + bottom) * 0.5f > view * 0.5f; }

// ---- media names ----------------------------------------------------------------------------------
// A media row's name: its title where it has one (LLViewerMediaImpl::getName, a page's or a stream's),
// else its address without the scheme ("suppon.itch.io/spolous"); the row's tip has both in full.
inline std::string withoutScheme(const std::string& url)
{
    std::string out = url;
    const size_t at = out.find("://");
    if (at != std::string::npos && at < 12)
        out = out.substr(at + 3);
    while (!out.empty() && out.back() == '/')
        out.pop_back();
    return out;
}
inline std::string mediaLabel(const std::string& title, const std::string& url)
{
    if (!title.empty() && title != url)
        return title;
    const std::string bare = withoutScheme(url);
    return bare.empty() ? std::string("Untitled media") : bare;
}
inline std::string mediaTip(const std::string& title, const std::string& url)
{
    if (title.empty() || title == url)
        return url;
    return url.empty() ? title : title + "\n" + url;
}

// ---- the links -----------------------------------------------------------------------------------
// The last row of each popover: where its settings live (rule 1.5). Settings opens at the row of
// `floater`'s `control` / `setting` (sssearch::placementOf, the "row:" reveal Ctrl+K uses); `classic`:
// a window of its own (the gesture sets' manager).
struct Link
{
    const char* label;
    const char* floater;
    const char* control;
    const char* setting;
    bool        classic;
};
inline Link linkOf(Kind k)
{
    switch (k)
    {
        // the switches for streaming music, streaming media, voice chat and gesture sounds start there
        case Kind::Volume: return { "Sound and media settings", "preferences", "enable_music", "AudioStreamingMusic", false };
        case Kind::Media: return { "Media settings", "preferences", "enable_media", "AudioStreamingMedia", false };
        case Kind::Graphics: return { "Graphics settings", "preferences", "QualityPerformanceSelection", "RenderQualityPerformance", false };
        case Kind::Camera: return { "Camera position settings", "prefs_view_advanced", "camera_x", "", false };
        case Kind::Gestures: return { "Manage gesture sets", "gesture_sets", "", "", true };
        default: return { "", "", "", "", true };
    }
}
} // namespace sspop
