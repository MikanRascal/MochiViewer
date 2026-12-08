/**
 * @file sscameralight.h
 * @brief Camera mode's Lighting section (#703, decision 9.4, boards 11 / 11b), the pure part, host-tested
 *        (scripts/check/test_camera_light.cpp): the rows of the classic Personal Lighting window in the
 *        board's order with the classic ranges, the mappings between what the window shows and what the
 *        sky stores (the glow, the colours' scales), value text, "changed", the greyed reason, and what
 *        leaving camera mode does to the sky (the lighting is kept; Photo Studio's own hold is released).
 *        Standard headers only; nothing here touches the viewer (sscameralight.cpp reads and writes the
 *        environment through LLEnvironment, as llfloaterenvironmentadjust.cpp does).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef SL_CAMERALIGHT_H
#define SL_CAMERALIGHT_H

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace sscamlight
{
// Finite without isfinite (the viewer builds with /fp:fast, where it may be folded away).
inline bool finite(double d)
{
    std::uint64_t b;
    std::memcpy(&b, &d, sizeof b);
    return ((b >> 52) & 0x7ffu) != 0x7ffu;
}

enum class Id
{
    Brightness, Ambient, SunColour, BlueHorizon, BlueDensity, CloudColour,
    SunAzimuth, SunElevation, SunScale, GlowFocus, GlowSize, StarBrightness, SunBeacon,
    MoonAzimuth, MoonElevation, MoonBeacon,
    CloudCoverage, CloudScale, ProbeAmbiance, HazeHorizon, HazeDensity,
    Count
};

// One row's range (the classic floater_adjust_environment.xml): `def` stands in for a value that is not a
// number; `step` is a wheel click and what a drag lands on.
struct Spec
{
    double lo, hi, step, def;
    int    decimals;
    bool   degrees;
};

inline const Spec& spec(Id id)
{
    static const Spec table[static_cast<std::size_t>(Id::Count)] = {
        /* Brightness     */ { 0.0, 20.0, 0.05, 1.0, 2, false },
        /* Ambient        */ { 0.0, 1.0, 0.01, 0.0, 2, false },
        /* SunColour      */ { 0.0, 1.0, 0.01, 0.0, 2, false },
        /* BlueHorizon    */ { 0.0, 1.0, 0.01, 0.0, 2, false },
        /* BlueDensity    */ { 0.0, 1.0, 0.01, 0.0, 2, false },
        /* CloudColour    */ { 0.0, 1.0, 0.01, 0.0, 2, false },
        /* SunAzimuth     */ { 0.0, 359.99, 1.0, 0.0, 0, true },
        /* SunElevation   */ { -90.0, 90.0, 1.0, 0.0, 0, true },
        /* SunScale       */ { 0.25, 20.0, 0.05, 1.0, 2, false },
        /* GlowFocus      */ { -2.0, 2.0, 0.05, 0.0, 2, false },
        /* GlowSize       */ { 0.0, 1.99, 0.05, 1.0, 2, false },
        /* StarBrightness */ { 0.0, 500.0, 5.0, 0.0, 0, false },
        /* SunBeacon      */ { 0.0, 1.0, 1.0, 0.0, 0, false },
        /* MoonAzimuth    */ { 0.0, 359.99, 1.0, 0.0, 0, true },
        /* MoonElevation  */ { -90.0, 90.0, 1.0, 0.0, 0, true },
        /* MoonBeacon     */ { 0.0, 1.0, 1.0, 0.0, 0, false },
        /* CloudCoverage  */ { 0.0, 1.0, 0.02, 0.0, 2, false },
        /* CloudScale     */ { 0.01, 3.0, 0.02, 0.42, 2, false },
        /* ProbeAmbiance  */ { 0.0, 10.0, 0.05, 0.0, 2, false },
        /* HazeHorizon    */ { 0.0, 5.0, 0.05, 0.19, 2, false },
        /* HazeDensity    */ { 0.0, 5.0, 0.05, 0.7, 2, false },
    };
    return table[static_cast<std::size_t>(id)];
}

enum class Kind { Slider, Colour, Beacon };
enum class Section { Lighting, Haze };

// The rows, in the board's order. Decision 9.4: the sun's and the moon's rows carry their name; Reflection
// probe ambiance ends Lighting; the haze pair joins Haze under Haze start and Haze opacity.
struct Entry
{
    Kind        kind;
    Id          id;
    Section     section;
    const char* label;
    const char* tip; // the tooltip's name in strings.xml: CameraModeTipRail<tip>Title / What / Low / High
};

inline const Entry* entries()
{
    static const Entry table[] = {
        { Kind::Slider, Id::Brightness, Section::Lighting, "Brightness", "LightBrightness" },
        { Kind::Colour, Id::Ambient, Section::Lighting, "Ambient", "LightAmbient" },
        { Kind::Colour, Id::SunColour, Section::Lighting, "Sun colour", "LightSunColour" },
        { Kind::Colour, Id::BlueHorizon, Section::Lighting, "Blue horizon", "LightBlueHorizon" },
        { Kind::Colour, Id::BlueDensity, Section::Lighting, "Blue density", "LightBlueDensity" },
        { Kind::Colour, Id::CloudColour, Section::Lighting, "Cloud colour", "LightCloudColour" },
        { Kind::Slider, Id::SunAzimuth, Section::Lighting, "Sun azimuth", "LightSunAzimuth" },
        { Kind::Slider, Id::SunElevation, Section::Lighting, "Sun elevation", "LightSunElevation" },
        { Kind::Slider, Id::SunScale, Section::Lighting, "Sun scale", "LightSunScale" },
        { Kind::Slider, Id::GlowFocus, Section::Lighting, "Glow focus", "LightGlowFocus" },
        { Kind::Slider, Id::GlowSize, Section::Lighting, "Glow size", "LightGlowSize" },
        { Kind::Slider, Id::StarBrightness, Section::Lighting, "Star brightness", "LightStarBrightness" },
        { Kind::Beacon, Id::SunBeacon, Section::Lighting, "Show sun beacon", "LightSunBeacon" },
        { Kind::Slider, Id::MoonAzimuth, Section::Lighting, "Moon azimuth", "LightMoonAzimuth" },
        { Kind::Slider, Id::MoonElevation, Section::Lighting, "Moon elevation", "LightMoonElevation" },
        { Kind::Beacon, Id::MoonBeacon, Section::Lighting, "Show moon beacon", "LightMoonBeacon" },
        { Kind::Slider, Id::CloudCoverage, Section::Lighting, "Cloud coverage", "LightCloudCoverage" },
        { Kind::Slider, Id::CloudScale, Section::Lighting, "Cloud scale", "LightCloudScale" },
        { Kind::Slider, Id::ProbeAmbiance, Section::Lighting, "Reflection probe ambiance", "LightProbeAmbiance" },
        { Kind::Slider, Id::HazeHorizon, Section::Haze, "Haze horizon", "LightHazeHorizon" },
        { Kind::Slider, Id::HazeDensity, Section::Haze, "Haze density", "LightHazeDensity" },
    };
    return table;
}
inline std::size_t entryCount() { return 21; }

// ---- values ----

// Inside the row's range; a value that is not a number is the row's default.
inline double clampValue(Id id, double v)
{
    const Spec& s = spec(id);
    if (!finite(v))
        return s.def;
    return v < s.lo ? s.lo : v > s.hi ? s.hi : v;
}

// Where a value sits along its track, 0..1.
inline double fraction(Id id, double v)
{
    const Spec& s = spec(id);
    if (!finite(v))
        return 0.0;
    const double f = (v - s.lo) / (s.hi - s.lo);
    return f < 0.0 ? 0.0 : f > 1.0 ? 1.0 : f;
}

// The value at a position along the track, on the row's step.
inline double valueAt(Id id, double f)
{
    const Spec& s = spec(id);
    if (!finite(f))
        return s.def;
    f = f < 0.0 ? 0.0 : f > 1.0 ? 1.0 : f;
    double v = s.lo + (s.hi - s.lo) * f;
    if (s.step > 0.0)
    {
        const double n = (v - s.lo) / s.step;
        v = s.lo + static_cast<double>(static_cast<long long>(n + 0.5)) * s.step;
    }
    return clampValue(id, v);
}

// One wheel click either way.
inline double stepped(Id id, double v, int dir)
{
    return clampValue(id, clampValue(id, v) + spec(id).step * (dir < 0 ? -1.0 : 1.0));
}

// The azimuth is a compass: it wraps, and the slider ends at 359.99 (the window's range).
inline double wrapAzimuth(double deg)
{
    if (!finite(deg))
        return 0.0;
    if (deg >= 360.0 || deg < 0.0)
    {
        long long turns = static_cast<long long>(deg / 360.0);
        deg -= static_cast<double>(turns) * 360.0;
        if (deg < 0.0)
            deg += 360.0;
        if (deg >= 360.0)
            deg = 0.0;
    }
    return deg > 359.99 ? 359.99 : deg;
}

// ---- the glow: the window shows size 0..1.99 and focus -2..2; the sky stores 40..0.2 and 10..-10 ----
constexpr double kGlowScaleR = 20.0;
constexpr double kGlowScaleB = -5.0;
inline double glowSizeToUi(double stored)
{
    return finite(stored) ? clampValue(Id::GlowSize, 2.0 - stored / kGlowScaleR) : spec(Id::GlowSize).def;
}
inline double glowSizeFromUi(double ui)
{
    return (2.0 - clampValue(Id::GlowSize, ui)) * kGlowScaleR;
}
inline double glowFocusToUi(double stored)
{
    return finite(stored) ? clampValue(Id::GlowFocus, stored / kGlowScaleB) : spec(Id::GlowFocus).def;
}
inline double glowFocusFromUi(double ui)
{
    return clampValue(Id::GlowFocus, ui) * kGlowScaleB;
}

// ---- colours: the swatch shows the stored colour over the window's scale, 0..1 ----
constexpr double kAmbientScale = 3.0; // ambient and sun colour
constexpr double kBlueScale    = 2.0; // blue horizon and blue density (cloud colour has none: 1)
inline double swatchOf(double raw, double scale)
{
    if (!finite(raw) || !(scale > 0.0))
        return 0.0;
    const double f = raw / scale;
    return f < 0.0 ? 0.0 : f > 1.0 ? 1.0 : f;
}
inline double rawOf(double swatch, double scale)
{
    if (!finite(swatch))
        return 0.0;
    return (swatch < 0.0 ? 0.0 : swatch > 1.0 ? 1.0 : swatch) * scale;
}
inline int byteOf(double f)
{
    if (!finite(f))
        return 0;
    f = f < 0.0 ? 0.0 : f > 1.0 ? 1.0 : f;
    return static_cast<int>(f * 255.0 + 0.5);
}
inline double fractionOfByte(int b)
{
    return (b < 0 ? 0 : b > 255 ? 255 : b) / 255.0;
}
inline std::string hexOf(int r, int g, int b)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "#%02x%02x%02x", r < 0 ? 0 : r > 255 ? 255 : r, g < 0 ? 0 : g > 255 ? 255 : g,
                  b < 0 ? 0 : b > 255 ? 255 : b);
    return buf;
}
// The colour popover's hex field. A colour typed as "#RRGGBB" or "#RGB", with or without the '#', either case,
// spaces around it ignored. False (rgb untouched) for anything else.
inline bool parseHex(const std::string& text, int rgb[3])
{
    std::size_t a = 0, b = text.size();
    while (a < b && (text[a] == ' ' || text[a] == '\t' || text[a] == '\n' || text[a] == '\r'))
        ++a;
    while (b > a && (text[b - 1] == ' ' || text[b - 1] == '\t' || text[b - 1] == '\n' || text[b - 1] == '\r'))
        --b;
    if (a < b && text[a] == '#')
        ++a;
    const std::size_t n = b - a;
    if (n != 3 && n != 6)
        return false;
    int d[6];
    for (std::size_t i = 0; i < n; ++i)
    {
        const char ch = text[a + i];
        if (ch >= '0' && ch <= '9')
            d[i] = ch - '0';
        else if (ch >= 'a' && ch <= 'f')
            d[i] = ch - 'a' + 10;
        else if (ch >= 'A' && ch <= 'F')
            d[i] = ch - 'A' + 10;
        else
            return false;
    }
    for (int c = 0; c < 3; ++c)
        rgb[c] = n == 3 ? d[c] * 17 : d[2 * c] * 16 + d[2 * c + 1];
    return true;
}
// The field's text for a colour: "#RRGGBB", upper case, as the design writes colours.
inline std::string hexText(int r, int g, int b)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "#%02X%02X%02X", r < 0 ? 0 : r > 255 ? 255 : r, g < 0 ? 0 : g > 255 ? 255 : g,
                  b < 0 ? 0 : b > 255 ? 255 : b);
    return buf;
}
struct HexField
{
    std::string text;   // what the field shows (as typed, while typed)
    std::string shown;  // the colour it last read (hexText)
    bool error = false; // the text is not a colour: the field says so; the colour stays the last good one
};
enum class HexCommit { None, Apply, Error };
// The colour as it is now (a channel dragged, the wheel, another row): the field reads it, unless it is being
// typed in. An error keeps its text until the colour changes some other way.
inline void hexFollow(HexField& f, int r, int g, int b, bool typing)
{
    if (typing)
        return;
    const std::string now = hexText(r, g, b);
    if (f.error && now == f.shown)
        return;
    f.shown = now;
    f.text = now;
    f.error = false;
}
// Enter, or leaving the field: Apply (rgb is the colour typed; the field reads it), None (it is the colour
// already), Error (not a colour: the text stays as typed, rgb untouched; rule 4.9).
inline HexCommit hexCommit(HexField& f, int rgb[3])
{
    int c[3];
    if (!parseHex(f.text, c))
    {
        f.error = true;
        return HexCommit::Error;
    }
    const std::string now = hexText(c[0], c[1], c[2]);
    f.text = now;
    f.error = false;
    if (now == f.shown)
        return HexCommit::None;
    f.shown = now;
    rgb[0] = c[0];
    rgb[1] = c[1];
    rgb[2] = c[2];
    return HexCommit::Apply;
}
// Esc: the field reads the colour again.
inline void hexCancel(HexField& f)
{
    f.text = f.shown;
    f.error = false;
}
inline void setChannel(double c[3], int channel, double f)
{
    if (channel < 0 || channel > 2)
        return;
    c[channel] = !finite(f) ? 0.0 : f < 0.0 ? 0.0 : f > 1.0 ? 1.0 : f;
}
inline const char* channelName(int channel)
{
    return channel == 0 ? "Red" : channel == 1 ? "Green" : "Blue";
}

// ---- text, changed, greyed ----

// The value after a slider: degrees whole, the others with the row's decimals; never "nan", never "-0".
inline std::string text(Id id, double v)
{
    const Spec& s = spec(id);
    v = clampValue(id, v);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.*f", s.decimals, v);
    std::string out = buf;
    if (out.size() > 1 && out[0] == '-')
    {
        bool zero = true;
        for (char ch : out)
            if (ch >= '1' && ch <= '9')
                zero = false;
        if (zero)
            out.erase(0, 1);
    }
    if (s.degrees)
        out += "\xC2\xB0";
    return out;
}

// A row differs from the shared environment (a hair is not a change). Not a number: not changed.
inline bool changed(Id id, double value, double shared)
{
    if (!finite(value) || !finite(shared))
        return false;
    double d = value - shared;
    d = d < 0.0 ? -d : d;
    if (id == Id::SunAzimuth || id == Id::MoonAzimuth)
        d = d > 180.0 ? 360.0 - d : d;
    return d > (spec(id).degrees ? 1e-2 : 1e-3);
}
inline bool changedColour(double r0, double g0, double b0, double r1, double g1, double b1)
{
    const double v[6] = { r0, g0, b0, r1, g1, b1 };
    for (double d : v)
        if (!finite(d))
            return false;
    auto apart = [](double a, double b) { return (a - b > 1e-3) || (b - a > 1e-3); };
    return apart(r0, r1) || apart(g0, g1) || apart(b0, b1);
}

enum class Block { None, Restricted };
// @setenv: the window is greyed while the environment cannot be changed.
inline Block blocked(bool canChange)
{
    return canChange ? Block::None : Block::Restricted;
}

// ---- the rail's saved open sections (SLCameraModeRailSections) ----
// A section's bit does not follow its place on screen: the six sections that existed keep theirs, and Lighting,
// shown third, has the next one. Display order: Look, Sky and time, Lighting, Haze, Effects, Scene, Camera presets.
inline unsigned railBit(std::size_t displayIndex)
{
    static const unsigned bits[7] = { 0, 1, 6, 2, 3, 4, 5 };
    return displayIndex < 7 ? bits[displayIndex] : 31u;
}
inline std::uint32_t railMask(std::size_t displayIndex)
{
    return displayIndex < 7 ? (1u << railBit(displayIndex)) : 0u;
}
inline bool railOpen(std::uint32_t saved, std::size_t displayIndex)
{
    return (saved & railMask(displayIndex)) != 0;
}

// ---- the personal environment on leaving camera mode ----
// Lighting writes the same personal (local) environment as the classic window, and it is kept when camera mode
// ends, as the classic Personal Lighting window keeps it (the controller's ruling; the personal environment lasts
// the session only). The sky rows of the rail (Hold the sky, the time of day, its shortcuts) are Photo Studio's
// hold, and that is what leaving puts back: released (Photo Studio gives back what it covered: the person's day,
// fixed sky or lighting), or held again where Photo Studio held it before camera mode. Never over the person's
// lighting, never over an environment something else set meanwhile, never under @setenv.
enum class SkyLeave { Keep, Thaw, HoldAgain };
struct LeaveIn
{
    bool canChange    = true;  // @setenv allows changing the environment
    bool foreign      = false; // something else replaced the personal environment during camera mode (Watch)
    bool lightingLive = false; // the personal sky shown now is Lighting's (made or edited in camera mode)
    bool skyTouched   = false; // the rail's sky rows or a camera preset changed the sky
    bool heldAtEntry  = false; // Photo Studio's own hold was in place when camera mode opened
    bool holdingNow   = false; // Photo Studio's own hold is in place now
};
inline SkyLeave skyOnLeave(const LeaveIn& in)
{
    if (!in.canChange || in.foreign || in.lightingLive || !in.skyTouched)
        return SkyLeave::Keep;
    if (in.heldAtEntry)
        return SkyLeave::HoldAgain;
    return in.holdingNow ? SkyLeave::Thaw : SkyLeave::Keep;
}

// Which changes of the personal environment were camera mode's own: its writes run between begin() and end();
// a change outside them was made by something else (a script under RLVa, another window), and leaving leaves it.
class Watch
{
public:
    void start()
    {
        mDepth   = 0;
        mForeign = false;
    }
    void begin() { ++mDepth; }
    void end()
    {
        if (mDepth > 0)
            --mDepth;
    }
    void localChanged()
    {
        if (mDepth == 0)
            mForeign = true;
    }
    bool foreign() const { return mForeign; }

private:
    int  mDepth   = 0;
    bool mForeign = false;
};
} // namespace sscamlight

#endif // SL_CAMERALIGHT_H
