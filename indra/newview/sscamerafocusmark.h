/**
 * @file sscamerafocusmark.h
 * @brief Camera mode's AF point (#703, decision 9, boards 11 / 11b), the pure part, host-tested
 *        (scripts/check/test_camera_af_point.cpp).
 *
 * The box shows where the focus is. One neutral look (the finder's own tokens, rule 10.5) whether anything
 * is focused yet or not and whether the camera moves or not; heavier, with "AF-L" under it, only while focus
 * is locked (decision 9; not in MF, where the ring is the focus). While AF-S or AF-C holds a point, the box
 * sits where that point is in the frame now, so what it shows is what the depth of field keeps sharp; when
 * the point is outside the frame (or behind the camera) the box waits on the frame's edge towards it, dimmed.
 * B (AF-ON) focuses at the pointer when the pointer is on the picture inside the frame, as a click does,
 * without a click; anywhere else it focuses again at the box. Standard headers only.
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

#ifndef SL_CAMERAFOCUSMARK_H
#define SL_CAMERAFOCUSMARK_H

#include <cmath>
#include <cstdint>
#include <cstring>

namespace sscamaf
{
// Finite without isfinite (the viewer builds with /fp:fast, where it may be folded away).
inline bool finite(float f)
{
    std::uint32_t b;
    std::memcpy(&b, &f, sizeof b);
    return ((b >> 23) & 0xffu) != 0xffu;
}

// How the box is drawn. Focused or not is not a look of its own: the focus readout says "focus 4.2 m" or
// "not focused", and the box is where the focus is either way.
struct Look
{
    bool heavy = false;     // 3 dp instead of 2, the dark edge further out
    bool lockLabel = false; // "AF-L" under it
    bool dim = false;       // what is in focus is outside the frame: the box waits on its edge
};

inline Look look(bool locked, bool manual, bool inFrame)
{
    Look l;
    l.heavy = l.lockLabel = locked && !manual;
    l.dim = !inFrame;
    return l;
}

// The box follows the held focus: AF-S or AF-C holding a point, the box not being dragged (then it follows
// the pointer, focusing as it goes).
inline bool tracks(bool manual, bool held, bool dragging)
{
    return !manual && held && !dragging;
}

// A place in the frame, 0..1 from its left and its bottom (the AF point's units).
struct Spot
{
    float x = 0.5f, y = 0.5f;
    bool  inFrame = true;
};

// Where a point is in the frame: the point relative to the camera along its right, up and view axes; the
// tangent of half the vertical field of view; the view's aspect (width / height); the frame (centred) as a
// fraction of the window's width and height. Outside the frame, or behind the camera: on the frame's edge in
// the point's direction from the centre. False (out untouched) when there is nothing to go by.
inline bool project(float right, float up, float ahead, float tanHalfV, float aspect, float frameW, float frameH, Spot& out)
{
    if (!finite(right) || !finite(up) || !finite(ahead) || !finite(tanHalfV) || !finite(aspect) || !finite(frameW)
        || !finite(frameH) || tanHalfV <= 0.f || aspect <= 0.f || frameW <= 0.f || frameH <= 0.f)
        return false;
    // In frame half-widths and half-heights, times the distance ahead.
    float u = right / (tanHalfV * aspect * frameW);
    float v = up / (tanHalfV * frameH);
    const float plane = 1e-3f * (std::fabs(right) + std::fabs(up) + std::fabs(ahead)) + 1e-6f;
    Spot s;
    if (ahead > plane)
    {
        u /= ahead;
        v /= ahead;
        if (!finite(u) || !finite(v))
            return false;
        s.inFrame = std::fabs(u) <= 1.f && std::fabs(v) <= 1.f;
    }
    else
    {
        // Behind the camera or level with it: only the direction counts (right behind: below the centre).
        s.inFrame = false;
        if (std::fabs(u) < 1e-6f && std::fabs(v) < 1e-6f)
            v = -1.f;
    }
    if (!s.inFrame)
    {
        const float m = std::fmax(std::fabs(u), std::fabs(v));
        u /= m;
        v /= m;
    }
    s.x = std::fmin(1.f, std::fmax(0.f, 0.5f + 0.5f * u));
    s.y = std::fmin(1.f, std::fmax(0.f, 0.5f + 0.5f * v));
    out = s;
    return true;
}

// What B (AF-ON) focuses at.
enum class AfOn
{
    AtPointer, // the pointer, as a click there would (the box moves there)
    AtAfPoint  // the box, where it is
};

inline AfOn afOnTarget(bool pointerInWindow, bool pointerInFrame, bool pointerOverUi)
{
    return pointerInWindow && pointerInFrame && !pointerOverUi ? AfOn::AtPointer : AfOn::AtAfPoint;
}
} // namespace sscamaf

#endif // SL_CAMERAFOCUSMARK_H
