// #703 decision 16: the default interface size, "Automatic". std-only; host-tested by
// scripts/check/test_newui_interface_size.cpp.
//
// One setting sizes both interfaces: UIScaleFactor, multiplied by the scale the system reports.
// UIScaleMode says who chose it: Automatic (the default) or by hand. Automatic is 100% when the
// system already scales the screen (its choice stands); otherwise the largest of 100-200% in steps
// of 25% that leaves at least 1440 dp of the SCREEN's height (not the window's: a maximized window
// loses its title and task bars, and 4K must still get 150%). Choosing a size by hand ends it; a
// saved size that is not the default is kept as chosen by hand when this version first starts.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace uisize
{
// UIScaleMode values. kUnset is the setting's default: this version has not started yet.
inline constexpr int kUnset = -1;
inline constexpr int kByHand = 0;
inline constexpr int kAutomatic = 1;

inline constexpr float kSteps[] = {1.f, 1.25f, 1.5f, 1.75f, 2.f};
inline constexpr float kMinHeightDp = 1440.f;
// Above this the system already scales the screen (1.005 is rounding noise, not a choice).
inline constexpr float kSystemScaled = 1.01f;
// The classic slider's range; a saved size outside it (or not a number) is garbage.
inline constexpr float kMinScale = 0.75f;
inline constexpr float kMaxScale = 4.f;

// NaN / infinity by its bits: a float compare against NaN is not reliable under /fp:fast or -ffast-math.
inline bool finite(float v)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}

inline bool systemScales(float systemScale) { return finite(systemScale) && systemScale > kSystemScaled; }

inline bool sameScale(float a, float b) { return std::fabs(a - b) < 0.001f; }

// The interface's own scale (on top of the system's) Automatic picks for a screen of this height in
// pixels. Always one of kSteps: never NaN, whatever the inputs.
inline float automaticScale(int screenHeightPx, float systemScale)
{
    if (systemScales(systemScale) || screenHeightPx <= 0) return 1.f;
    float best = 1.f;
    for (float step : kSteps)
        if (float(screenHeightPx) >= kMinHeightDp * step - 0.5f) best = step;
    return best;
}

inline bool validScale(float scale) { return finite(scale) && scale >= kMinScale && scale <= kMaxScale; }

// The mode for a saved UIScaleMode / UIScaleFactor pair. kUnset (or garbage) is the first start of
// this version: the default size becomes Automatic, any other valid size is kept as chosen by hand,
// and a garbage size loads the default.
inline int resolveMode(int savedMode, float savedScale)
{
    if (savedMode == kByHand || savedMode == kAutomatic) return savedMode;
    if (!validScale(savedScale) || sameScale(savedScale, 1.f)) return kAutomatic;
    return kByHand;
}

// A size set while Automatic is on that is not Automatic's own pick is a size chosen by hand (the
// Advanced slider, the debug settings, an imported setting): it ends Automatic. A preferences Cancel
// putting Automatic's value back is not one.
inline bool endsAutomatic(int mode, float newScale, float automaticPick)
{
    return mode == kAutomatic && !sameScale(newScale, automaticPick);
}

// The Advanced "UI size" slider row (UIScaleFactor): its default is Automatic, i.e. Automatic's pick
// on this screen, not the declared 1.0. Automatic itself is never "Changed"; a size by hand is when it
// differs from that pick. Its reset returns to Automatic (through the Interface size row).
inline bool sliderRowModified(int mode, float value, float automaticPick)
{
    return mode != kAutomatic && !sameScale(value, automaticPick);
}

inline std::string percent(float scale)
{
    return std::to_string(int(std::lround(double(scale) * 100.0))) + "%";
}

inline std::string value(float scale)
{
    char text[16];
    std::snprintf(text, sizeof(text), "%.2f", double(scale));
    return text;
}

struct Choice
{
    std::string label, value;
    bool automatic = false, selected = false;
};

// The Settings row: "Automatic (150%)", then 100% to 200% in steps of 25%. A size the Advanced
// slider set off the steps gets its own entry, in order, so the row always shows the real size.
inline std::vector<Choice> choices(float automaticPick, float current, bool automatic)
{
    std::vector<Choice> list;
    list.push_back({"Automatic (" + percent(automaticPick) + ")", "auto", true, automatic});
    bool onStep = false;
    for (float step : kSteps) onStep = onStep || sameScale(step, current);
    bool placed = automatic || onStep || !validScale(current);
    for (float step : kSteps)
    {
        if (!placed && current < step)
        {
            list.push_back({percent(current), value(current), false, true});
            placed = true;
        }
        list.push_back({percent(step), value(step), false, !automatic && sameScale(step, current)});
    }
    if (!placed) list.push_back({percent(current), value(current), false, true});
    return list;
}

// A chosen entry's value back: Automatic, or a valid size by hand.
inline bool parseChoice(const std::string& text, bool& automatic, float& scale)
{
    if (text == "auto")
    {
        automatic = true;
        return true;
    }
    if (text.empty()) return false;
    for (char c : text)
        if (!((c >= '0' && c <= '9') || c == '.')) return false;
    const float parsed = std::strtof(text.c_str(), nullptr);
    if (!validScale(parsed)) return false;
    automatic = false;
    scale = parsed;
    return true;
}

// The row's caption (board 16), for the screen the window is on.
inline std::string caption(int screenWidthPx, int screenHeightPx, float systemScale)
{
    const std::string byHand = "By hand: 100% to 200%, in steps of 25%.";
    if (systemScales(systemScale))
        return "Your system already scales this screen (" + percent(systemScale) +
               "), so Automatic adds nothing: 100%. " + byHand;
    std::string text = "Automatic picks the largest size that leaves at least 1440 dp of height";
    if (screenWidthPx > 0 && screenHeightPx > 0)
        text += ": " + percent(automaticScale(screenHeightPx, systemScale)) + " on this " + std::to_string(screenWidthPx) +
                " \xC3\x97 " + std::to_string(screenHeightPx) + " screen";
    return text + ". " + byHand;
}
} // namespace uisize
