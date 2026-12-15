/**
 * @file slupdatechecker.h
 * @brief Update check (#293): reads the selected lane's update feed (Stable / Matcha),
 *        presents the changelog with Update / Later (defer) / Skip actions, and hands
 *        signed delta manifests to SLUpdater.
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

#ifndef SL_SLUPDATECHECKER_H
#define SL_SLUPDATECHECKER_H

#include <string>

namespace SLUpdateChecker
{
    constexpr double FIRST_CHECK_DELAY = 20.0;
    constexpr double CHECK_INTERVAL = 24.0 * 60.0 * 60.0;

    void idle();
    void checkNow();
    void showReleaseNotes();

    bool isReleaseBuild();

    // Effective update lane: "stable" or "matcha".
    std::string selectedLane();

    // Defers automatic update notifications for `hours` hours.
    void deferUpdates(unsigned int hours = 24);

    // Feed key of the full installer fallback ("windows_setup" / "linux_tarball"), or nullptr.
    const char* installArtifactKey();

    // True when this install is a Windows NSIS or portable ZIP install (both support delta patching).
    bool isPatchableWindowsInstall();

    // Closed usage-statistics enum; never an install path or package label.
    const char* installKindName();
}

#endif // SL_SLUPDATECHECKER_H
