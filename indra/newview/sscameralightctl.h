/**
 * @file sscameralightctl.h
 * @brief Camera mode's Lighting section (#703, decision 9.4): reads and writes the personal (local)
 *        environment the way the classic Personal Lighting window does (llfloaterenvironmentadjust.cpp), so
 *        the two stay in step. The rules are in sscameralight.h (tested).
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

#ifndef SL_CAMERALIGHTCTL_H
#define SL_CAMERALIGHTCTL_H

#include "sscameralight.h"

namespace SSCameraLight
{
// @setenv does not forbid changing the environment (the classic window's menu item is greyed otherwise).
bool canChange();
// A slider row's value as the window shows it (the live sky, or the personal one once edited).
double get(sscamlight::Id id);
// Sets a slider row, as the window's commit callbacks do (the first edit makes a personal copy of the sky).
void set(sscamlight::Id id, double value);
// A colour row, in the swatch's 0..1 (the stored colour over the window's scale).
void colour(sscamlight::Id id, double rgb[3]);
void setColourChannel(sscamlight::Id id, int channel, double fraction);
// The whole colour at once (the popover's hex field), in the swatch's 0..1.
void setColour(sscamlight::Id id, const double rgb[3]);
// The row differs from the shared environment (a personal one exists and this row is not what it shares).
bool changed(sscamlight::Id id);
// One row back to the shared environment's value.
void resetRow(sscamlight::Id id);
// The window's Reset: the personal environment is dropped and the shared one is selected; Photo Studio's hold goes
// with it. Camera mode's note says so with an Undo (undoReset), for the rest of camera mode.
void reset();
void undoReset();
// The personal sky shown now is Lighting's (made or edited in camera mode): leaving camera mode keeps it.
bool lightingLive();
// Leaving camera mode: the lighting stays; Lighting's own state and its environment listener go.
void leave();
} // namespace SSCameraLight

#endif // SL_CAMERALIGHTCTL_H
