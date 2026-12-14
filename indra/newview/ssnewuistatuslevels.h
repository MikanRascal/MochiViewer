// #703 The status area's state colours and readings, pure and host-tested
// (scripts/check/test_newui_status_levels.cpp, the newui-status check).
//
// The number is always shown; the colour only adds to it (rule 6.1). The levels are the status
// document's classes (ssnewuistatusdocs.h: .good 1, .warn 2, .bad 3, .best 5):
//   - frame rate: from 60 best (blue, $best, not the accent: it shows off a smooth frame rate, the maintainer's
//     round-3 call), from 45 good (green), from 25 a warning (yellow), else bad (red); while frame generation or VR space warp
//     adds frames the number is the frames shown and the colour the RENDERED rate's (owner, in-game 2026-11-29:
//     a white "99 fps" hid a 50 fps render); the tip gives both rates
//   - ping: under 120 ms good, under 250 ms a warning, else bad
//   - packet loss: under 0.5 % good, under 2 % a warning, else bad
// Nothing measured yet (no periods: NaN, or a negative value): no colour and the reading is "-", never
// "nan". Finite is tested by the bits: the Windows build is /fp:fast, which folds std::isfinite to
// true (the check also runs the tests under -ffast-math). Standard headers only.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace ssstatus
{
enum Level : int
{
    None      = 0, // no colour
    Good      = 1,
    Warn      = 2,
    Bad       = 3,
    // (4 was "frames generated", a plain colour: the frame rate takes the shown rate's band now, one scale)
    Best      = 5, // the frame rate's top band (blue)
};

constexpr double kFpsBest = 60.0, kFpsGood = 45.0, kFpsWarn = 25.0; // frames per second
constexpr double kPingGood = 120.0, kPingWarn = 250.0; // ms
constexpr double kLossGood = 0.5, kLossWarn = 2.0;     // %

inline bool finiteBits(double v)
{
    std::uint64_t u;
    std::memcpy(&u, &v, sizeof u);
    return (u & 0x7ff0000000000000ull) != 0x7ff0000000000000ull;
}
inline bool measured(double v) { return finiteBits(v) && v >= 0.0; }

// A value as the status area shows it: `decimals` places, or "-" while nothing is measured.
inline std::string reading(double v, int decimals)
{
    if (!measured(v))
        return "-";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    return buf;
}

// The band of the RENDERED frame rate (with frames generated, not the number shown).
inline Level fpsLevel(double fps)
{
    if (!measured(fps))
        return None;
    return fps >= kFpsBest ? Best : fps >= kFpsGood ? Good : fps >= kFpsWarn ? Warn : Bad;
}

// The frame rate's tip: `shown` frames on screen, `rendered` of them rendered; `multiplier` frame
// generation's (2x, 3x ...; 1 none), `warp` VR space warp adding frames.
inline std::string fpsWhat(int shown, int rendered, int multiplier, bool warp)
{
    if (multiplier < 2 && !warp)
        return std::to_string(shown) + " frames per second (blue from 60, green from 45, yellow from 25).";
    return std::to_string(shown) + " fps shown, " + std::to_string(rendered) + " rendered; " +
           (multiplier >= 2 ? "frame generation " + std::to_string(multiplier) + "x" : std::string("VR space warp")) +
           ". The colour is the shown rate's (blue from 60, green from 45, yellow from 25).";
}

// A level's class in the status document, so its colour (ssnewuikitstyle.cpp): .best $best (blue),
// .good $good (green), .warn $warn (yellow), .bad $bad (red); "" none.
inline const char* levelClass(Level level)
{
    switch (level)
    {
        case Best: return "best";
        case Good: return "good";
        case Warn: return "warn";
        case Bad: return "bad";
        case None: break;
    }
    return "";
}

inline Level pingLevel(double ms)
{
    if (!measured(ms))
        return None;
    return ms < kPingGood ? Good : ms < kPingWarn ? Warn : Bad;
}

inline Level lossLevel(double percent)
{
    if (!measured(percent))
        return None;
    return percent < kLossGood ? Good : percent < kLossWarn ? Warn : Bad;
}
} // namespace ssstatus
