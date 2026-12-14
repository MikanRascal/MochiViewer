// Tests for indra/newview/sscamerafinderlayout.h: where camera mode puts the "Tilt n°" pill (#703).
// Right of the tilt knob while there is room; left of it when the Photo Studio rail (or another panel) is
// there, level with the knob, else under the "Looking up / down" pitch pill, else over it; never on the
// arc, the knob, the pitch pill, the value strip or a panel, and inside the window.
// Built and run by scripts/check/checks/camera_tilt_label.py.
#include "sscamerafinderlayout.h"

#include <cmath>
#include <cstdio>
#include <vector>

using sscamfinder::Arc;
using sscamfinder::Rect;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static const float kPi = 3.14159265f, kLim = 40.f * kPi / 180.f;
static const float kPillW = 43.f, kPillH = 16.f; // "Tilt 0°" in the 11 dp caption, 6 dp padding each side

// The view's arc for a frame (l, t, w, h) and the knob at `rollDeg` (sscameraview.cpp updateFinder).
struct Scene
{
    Arc   arc;
    float kx = 0.f, ky = 0.f;
};
static Scene scene(float l, float t, float w, float h, float rollDeg)
{
    Scene s;
    s.arc = { l + w * 0.5f, t + h * 0.5f, std::fmin(w, h) * 0.42f, kLim };
    const float a = rollDeg * kPi / 180.f;
    s.kx = s.arc.cx + s.arc.r * std::cos(a);
    s.ky = s.arc.cy - s.arc.r * std::sin(a);
    return s;
}
// The pitch pill as the view places it: right of the level line's end, level with the frame's centre.
static Rect pitchPill(float l, float t, float w, float h, float pillW = 109.f)
{
    const float half = std::fmin(w, h) * 0.18f;
    return { l + w * 0.5f + half + 22.f, t + h * 0.5f - 8.f, pillW, 16.f };
}
static Rect railRight(float W, float H) { return { W - 300.f, 70.f, 300.f, H - 170.f }; }
static Rect railLeft(float H) { return { 0.f, 70.f, 300.f, H - 170.f }; }
static Rect strip(float W, float H, bool top) { return { W * 0.5f - 330.f, top ? 94.f : H - 94.f - 52.f, 660.f, 52.f }; }

static bool clear(const Rect& p, const Scene& s, const Rect& pitch, const std::vector<Rect>& others, float W, float H)
{
    if (!sscamfinder::inside(p, W, H) || !sscamfinder::clearOfArc(p, s.arc, s.kx, s.ky))
        return false;
    if (sscamfinder::overlaps(p, pitch, 0.f))
        return false;
    for (const Rect& o : others)
        if (sscamfinder::overlaps(p, o, 0.f))
            return false;
    return true;
}

// No rail, no pitch pill: right of the knob, as before (14 dp from its centre, centred on it).
static void rightOfKnobWhenFree()
{
    const Scene s = scene(0, 0, 1280, 720, 0);
    const Rect  p = sscamfinder::placeTiltLabel(s.arc, s.kx, s.ky, kPillW, kPillH, Rect(), nullptr, 0, 1280, 720);
    CHECK(std::fabs(p.x - (s.kx + 14.f)) < 0.01f);
    CHECK(std::fabs(p.y - (s.ky - 8.f)) < 0.01f);
}

// The owner's case: 1280 x 720, level, the rail docked right from x 980, "Looking down" left of the knob.
static void leftOfKnobUnderThePitchPill()
{
    const Scene s     = scene(0, 0, 1280, 720, 0);
    const Rect  pitch = pitchPill(0, 0, 1280, 720);
    const Rect  rail  = railRight(1280, 720);
    CHECK(sscamfinder::overlaps({ s.kx + 14.f, s.ky - 8.f, kPillW, kPillH }, rail, 0.f)); // the bug
    const Rect p = sscamfinder::placeTiltLabel(s.arc, s.kx, s.ky, kPillW, kPillH, pitch, &rail, 1, 1280, 720);
    CHECK(p.x + p.w <= s.kx);                     // the knob's left
    CHECK(p.y >= pitch.y + pitch.h);              // under the pitch pill
    CHECK(clear(p, s, pitch, { rail }, 1280, 720));
}

// The rail there, no pitch pill: left of the knob, level with it.
static void leftOfKnobLevelWithoutPitch()
{
    const Scene s    = scene(0, 0, 1280, 720, 0);
    const Rect  rail = railRight(1280, 720);
    const Rect  p    = sscamfinder::placeTiltLabel(s.arc, s.kx, s.ky, kPillW, kPillH, Rect(), &rail, 1, 1280, 720);
    CHECK(std::fabs(p.x + p.w - (s.kx - 14.f)) < 0.01f);
    CHECK(std::fabs(p.y - (s.ky - 8.f)) < 0.01f);
}

// The pitch pill with no room under it (a short window, a strip right under): over it.
static void overThePitchPillWhenNoRoomUnder()
{
    const Scene s     = scene(0, 0, 1280, 720, 0);
    const Rect  pitch = pitchPill(0, 0, 1280, 720);
    const Rect  block = { 600.f, pitch.y + pitch.h, 400.f, 60.f };
    const Rect  others[] = { railRight(1280, 720), block };
    const Rect  p = sscamfinder::placeTiltLabel(s.arc, s.kx, s.ky, kPillW, kPillH, pitch, others, 2, 1280, 720);
    CHECK(p.x + p.w <= s.kx);
    CHECK(p.y + p.h <= pitch.y);
    CHECK(clear(p, s, pitch, { others[0], others[1] }, 1280, 720));
}

// The rail on the left: nothing in the way, right of the knob.
static void railOnTheLeftChangesNothing()
{
    const Scene s    = scene(0, 0, 1280, 720, 0);
    const Rect  rail = railLeft(720);
    const Rect  p    = sscamfinder::placeTiltLabel(s.arc, s.kx, s.ky, kPillW, kPillH, pitchPill(0, 0, 1280, 720), &rail, 1, 1280, 720);
    CHECK(std::fabs(p.x - (s.kx + 14.f)) < 0.01f);
}

// Every roll, window (16:9 and 21:9, UI scale 1 and 1.5 = the dp sizes), a 16:9 crop in a 21:9 window,
// rail either side or none, pitch pill or none, strip at the bottom, the top or none: always clear of everything.
static void clearEverywhere()
{
    struct Win { float W, H; bool crop; };
    // 16:9 at UI scale 1 and 1.5 (1920 x 1080 and 1280 x 720 windows), 21:9 likewise, in dp.
    const Win wins[] = { { 1920, 1080, false }, { 1280, 720, false }, { 853, 480, false },
                         { 2520, 1080, false }, { 1680, 720, false }, { 1120, 480, false },
                         { 2520, 1080, true }, { 1680, 720, true }, { 1120, 480, true } };
    int placed = 0, covered = 0;
    for (const Win& win : wins)
    {
        const float fw = win.crop ? win.H * 16.f / 9.f : win.W, fl = (win.W - fw) * 0.5f;
        for (int rail = 0; rail < 3; ++rail)
            for (int pitchOn = 0; pitchOn < 2; ++pitchOn)
                for (int stripOn = 0; stripOn < 3; ++stripOn)
                    for (int roll = -40; roll <= 40; ++roll)
                    {
                        const Scene s     = scene(fl, 0, fw, win.H, (float)roll);
                        const Rect  pitch = pitchOn ? pitchPill(fl, 0, fw, win.H) : Rect();
                        std::vector<Rect> others;
                        if (rail == 1)
                            others.push_back(railRight(win.W, win.H));
                        if (rail == 2)
                            others.push_back(railLeft(win.H));
                        if (stripOn)
                            others.push_back(strip(win.W, win.H, stripOn == 2));
                        const Rect p = sscamfinder::placeTiltLabel(s.arc, s.kx, s.ky, kPillW, kPillH, pitch, others.data(),
                                                                   others.size(), win.W, win.H);
                        // A window so small that a panel covers the knob itself (853 x 480: the rail covers the
                        // whole arc): nothing beside the knob need be clear (it goes where it always was).
                        bool knobCovered = false;
                        for (const Rect& o : others)
                            knobCovered |= sscamfinder::overlaps({ s.kx - 9.f, s.ky - 9.f, 18.f, 18.f }, o, 0.f);
                        if (knobCovered)
                        {
                            ++covered;
                            continue;
                        }
                        const bool ok = clear(p, s, pitch, others, win.W, win.H);
                        if (!ok)
                            std::printf("  not clear: %gx%g crop %d rail %d pitch %d strip %d roll %d -> %g,%g\n", win.W, win.H,
                                        (int)win.crop, rail, pitchOn, stripOn, roll, p.x, p.y);
                        CHECK(ok);
                        placed += ok;
                    }
    }
    CHECK(placed > 0);
    CHECK(covered < placed / 5); // the exception stays an exception
    std::printf("%d placed clear, %d with the knob itself covered\n", placed, covered);
}

int main()
{
    rightOfKnobWhenFree();
    leftOfKnobUnderThePitchPill();
    leftOfKnobLevelWithoutPitch();
    overThePitchPillWhenNoRoomUnder();
    railOnTheLeftChangesNothing();
    clearEverywhere();
    if (failures)
        std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
