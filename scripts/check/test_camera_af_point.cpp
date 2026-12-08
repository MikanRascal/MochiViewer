// Tests for indra/newview/sscamerafocusmark.h: camera mode's AF point (#703, decision 9, boards 11 / 11b).
// One neutral look at rest, focused or not, still or moving; heavier with "AF-L" only while focus is locked
// (not in MF); dimmed at the frame's edge while what is in focus is outside the frame. While a focus is held
// the box sits where the focused point is now, so it shows what the depth of field keeps sharp. B focuses at
// the pointer when the pointer is on the picture inside the frame, else at the AF point.
// Built and run by scripts/check/checks/camera_af_point.py.
#include "sscamerafocusmark.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using namespace sscamaf;

static bool near(float a, float b, float e = 1e-4f) { return std::fabs(a - b) < e; }
static bool onEdge(const Spot& s)
{
    return near(s.x, 0.f) || near(s.x, 1.f) || near(s.y, 0.f) || near(s.y, 1.f);
}

int main()
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const float tanV = std::tan(0.5f * 1.0471976f); // a 60 degree vertical field of view
    const float aspect = 16.f / 9.f;

    // ---- the look: focused or not, moving or still, it is the same neutral box
    {
        const Look rest = look(false, false, true);
        CHECK(!rest.heavy && !rest.lockLabel && !rest.dim);
        // Locked: heavier, "AF-L" under it.
        const Look lk = look(true, false, true);
        CHECK(lk.heavy && lk.lockLabel && !lk.dim);
        // MF has no lock to show (the ring is the focus; the readout says "MF").
        const Look mf = look(true, true, true);
        CHECK(!mf.heavy && !mf.lockLabel);
        // What is in focus is outside the frame: the box waits at the edge, dimmed.
        const Look off = look(false, false, false);
        CHECK(off.dim && !off.heavy);
        const Look offLocked = look(true, false, false);
        CHECK(offLocked.dim && offLocked.heavy && offLocked.lockLabel);
    }

    // ---- when the box follows the focused point
    {
        CHECK(tracks(false, true, false));   // AF-S / AF-C holding a point
        CHECK(!tracks(false, false, false)); // nothing focused yet: the box stays where it was put
        CHECK(!tracks(true, true, false));   // MF: a distance, not a point
        CHECK(!tracks(false, true, true));   // being dragged: it follows the pointer instead
    }

    // ---- where the focused point is in the frame
    {
        Spot s;
        // Straight ahead: the centre.
        CHECK(project(0.f, 0.f, 10.f, tanV, aspect, 1.f, 1.f, s));
        CHECK(near(s.x, 0.5f) && near(s.y, 0.5f) && s.inFrame);
        // The window's right edge, the frame the whole window.
        CHECK(project(10.f * tanV * aspect, 0.f, 10.f, tanV, aspect, 1.f, 1.f, s));
        CHECK(near(s.x, 1.f) && near(s.y, 0.5f) && s.inFrame);
        // Up is up (the AF point counts from the frame's bottom).
        CHECK(project(0.f, 5.f * tanV, 10.f, tanV, aspect, 1.f, 1.f, s));
        CHECK(near(s.x, 0.5f) && near(s.y, 0.75f) && s.inFrame);
        // A frame half the window's width: the window's 1/4 right of centre is the frame's right edge ...
        CHECK(project(0.5f * 10.f * tanV * aspect, 0.f, 10.f, tanV, aspect, 0.5f, 1.f, s));
        CHECK(near(s.x, 1.f) && s.inFrame);
        // ... and 1/8 is halfway out to it.
        CHECK(project(0.25f * 10.f * tanV * aspect, 0.f, 10.f, tanV, aspect, 0.5f, 1.f, s));
        CHECK(near(s.x, 0.75f) && s.inFrame);
        // Distance does not matter, the direction does.
        Spot a, b;
        CHECK(project(1.f, 0.5f, 4.f, tanV, aspect, 0.8f, 0.9f, a));
        CHECK(project(10.f, 5.f, 40.f, tanV, aspect, 0.8f, 0.9f, b));
        CHECK(near(a.x, b.x) && near(a.y, b.y) && a.inFrame == b.inFrame);
        // Outside the frame: on its edge, in the point's direction from the centre.
        CHECK(project(30.f, 3.f, 10.f, tanV, aspect, 1.f, 1.f, s));
        CHECK(!s.inFrame && near(s.x, 1.f) && s.y > 0.5f && s.y < 1.f);
        CHECK(project(-30.f, -3.f, 10.f, tanV, aspect, 1.f, 1.f, s));
        CHECK(!s.inFrame && near(s.x, 0.f) && s.y < 0.5f && s.y > 0.f);
        CHECK(project(0.f, -50.f, 10.f, tanV, aspect, 1.f, 1.f, s));
        CHECK(!s.inFrame && near(s.y, 0.f) && near(s.x, 0.5f));
        // Behind the camera: the edge it is nearer to turning towards.
        CHECK(project(2.f, 0.f, -5.f, tanV, aspect, 1.f, 1.f, s));
        CHECK(!s.inFrame && near(s.x, 1.f) && near(s.y, 0.5f));
        CHECK(project(0.f, 2.f, -5.f, tanV, aspect, 1.f, 1.f, s));
        CHECK(!s.inFrame && near(s.y, 1.f));
        // Right behind, or on the camera's plane: somewhere on the edge, never NaN.
        CHECK(project(0.f, 0.f, -5.f, tanV, aspect, 1.f, 1.f, s));
        CHECK(!s.inFrame && onEdge(s) && s.x >= 0.f && s.x <= 1.f && s.y >= 0.f && s.y <= 1.f);
        CHECK(project(1.f, 0.f, 0.f, tanV, aspect, 1.f, 1.f, s));
        CHECK(!s.inFrame && near(s.x, 1.f));
        // Always inside 0..1.
        for (float r = -50.f; r <= 50.f; r += 7.3f)
            for (float u = -50.f; u <= 50.f; u += 6.1f)
                for (float d : { -20.f, -0.001f, 0.f, 0.5f, 3.f, 100.f })
                    if (project(r, u, d, tanV, aspect, 0.7f, 0.95f, s))
                        CHECK(s.x >= 0.f && s.x <= 1.f && s.y >= 0.f && s.y <= 1.f && (s.inFrame || onEdge(s)));
        // Nothing to go by: no answer (the box stays where it is).
        Spot keep;
        keep.x = 0.3f;
        CHECK(!project(nan, 0.f, 10.f, tanV, aspect, 1.f, 1.f, keep));
        CHECK(!project(0.f, inf, 10.f, tanV, aspect, 1.f, 1.f, keep));
        CHECK(!project(0.f, 0.f, 10.f, 0.f, aspect, 1.f, 1.f, keep));
        CHECK(!project(0.f, 0.f, 10.f, tanV, 0.f, 1.f, 1.f, keep));
        CHECK(!project(0.f, 0.f, 10.f, tanV, aspect, 0.f, 1.f, keep));
        CHECK(!project(0.f, 0.f, 10.f, tanV, aspect, 1.f, nan, keep));
        CHECK(near(keep.x, 0.3f));
    }

    // ---- B (AF-ON): at the pointer when it is on the picture inside the frame, else at the AF point
    {
        CHECK(afOnTarget(true, true, false) == AfOn::AtPointer);
        CHECK(afOnTarget(true, true, true) == AfOn::AtAfPoint);   // over the camera bar, a popover, a panel
        CHECK(afOnTarget(true, false, false) == AfOn::AtAfPoint); // over the dimmed crop
        CHECK(afOnTarget(false, true, false) == AfOn::AtAfPoint); // the pointer is outside the window
    }

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("camera AF point: all tests pass\n");
    return 0;
}
