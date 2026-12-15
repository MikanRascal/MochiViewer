/**
 * @file slupdater.h
 * @brief Auto-updater (#421): delta patching (ZIP range + MZDIFF1 binary diff) and full
 *        installer fallback, signed with Ed25519, with atomic apply and crash rollback.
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

#ifndef SL_SLUPDATER_H
#define SL_SLUPDATER_H

#include <string>

namespace SLUpdater
{
    // True when this build/install can self-update (compiled Ed25519 key + writable install).
    bool supported();

    // True when a signed manifest/signature from the feed is valid, newer than current_build,
    // permitted by `lane` ("stable" or "matcha"), not marked bad-build, and has a usable patch
    // or full artifact for this installation.
    bool canHandleManifest(const std::string& manifest, const std::string& signature,
                           const std::string& feed_build, const std::string& current_build,
                           const std::string& lane);

    // The feed key of the full installer fallback ("linux_tarball" / "windows_setup"), or nullptr.
    const char* artifactKey();

    // Platform patch key ("windows_x64" / "linux_x86_64"), or nullptr.
    const char* patchPlatformKey();

    // Offered by the update check when UpdateAutoInstall is on. Returns true when handled.
    bool onFeedUpdate(const std::string& manifest, const std::string& signature,
                      const std::string& feed_build, const std::string& current_build,
                      const std::string& lane, const std::string& notes_url,
                      const std::string& changelog);

    // Interactive start triggered when the user clicks "Update" in the update dialog (works
    // even when UpdateAutoInstall is off). Runs at full speed with progress/failure notices.
    bool startManualUpdate(const std::string& manifest, const std::string& signature,
                           const std::string& feed_build, const std::string& current_build,
                           const std::string& lane, const std::string& notes_url,
                           const std::string& changelog);

    // Cancels any pending apply pointer and defers update prompts for `hours` hours while
    // retaining already-downloaded cache files.
    void deferPending(unsigned int hours = 24);

    // Called once the login screen is reached: confirms the running build is healthy,
    // removes update-unconfirmed and any Windows rollback backup folder.
    void confirmStartup();

    // Windows only, called first thing in WinMain:
    //  - Rolls back an unconfirmed crashed update if .mochi_rollback exists, OR
    //  - Launches mochi_updater.exe (or legacy NSIS installer) for a verified staged update.
    // Returns true when the caller must exit immediately.
    bool applyPendingAtStartup();

    // Windows only, called right before WinMain exits if the user chose "Restart and update".
    bool applyPendingOnExit();
}

#endif // SL_SLUPDATER_H
