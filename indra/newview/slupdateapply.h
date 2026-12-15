/**
 * @file slupdateapply.h
 * @brief Auto-updater (#421): signed manifest parsing (schema 1 full artifacts + schema 2
 *        delta patches) and Linux atomic apply step.
 *
 * Free of viewer headers (std, Boost.JSON, OpenSSL, zlib) so it also runs as a tiny
 * command-line mode of the viewer binary and is tested standalone.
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

#ifndef SL_SLUPDATEAPPLY_H
#define SL_SLUPDATEAPPLY_H

#include "slupdatepatch.h"
#include "slupdateverify.h"

#include <map>
#include <string>
#include <vector>

namespace SLUpdateApply
{
    struct Artifact
    {
        std::string        name;
        std::string        url;
        std::string        sha256;
        unsigned long long size = 0;
    };

    struct PatchTarget
    {
        std::string                            archive_url;
        std::string                            archive_sha256;
        unsigned long long                     archive_size = 0;
        std::string                            files_url;
        std::string                            files_sha256;
        unsigned long long                     files_size = 0;
        std::vector<SLUpdatePatch::DeltaEntry> deltas;
    };

    struct Manifest
    {
        int                                 schema = 1; // 1 = full installer, 2 = full + delta patch metadata
        std::string                         version;    // 1.9.1
        std::string                         build;      // 1.9.1.1
        std::string                         channel;    // stable / matcha / release / beta / jetstream
        std::string                         notes_url;  // optional https release notes URL
        std::string                         changelog;  // optional plain-text changelog summary
        std::map<std::string, Artifact>     artifacts;  // linux_tarball, windows_setup, windows_zip, ...
        std::map<std::string, PatchTarget>  patches;    // windows_x64, linux_x86_64
    };

    // Jetstream builds only ever take jetstream manifests; normal builds take stable/matcha/release/beta.
    bool isJetstreamBuild();
    bool channelAllowed(const std::string& manifest_channel);

    // True when manifest_channel is permitted for a user on the requested lane ("stable" or "matcha").
    // Stable lane only accepts stable/release; Matcha lane accepts matcha/beta as well as stable/release.
    bool laneAllowsChannel(const std::string& lane, const std::string& manifest_channel);

    // Hosts a manifest may point downloads at (https only).
    bool urlAllowed(const std::string& url);

    // "1.2.0.3" vs "1.2.0.4": -1, 0, 1; 2 when either is not a four-part number.
    int compareBuild(const std::string& a, const std::string& b);

    // Verifies the Ed25519 signature FIRST, then parses and validates the manifest text.
    // Supports schema 1 (full artifacts) and schema 2 (full artifacts + per-platform delta patches).
    bool parseManifest(const std::string& manifest, const std::string& signature_b64, Manifest& out,
                       std::string& error, const char* pubkey_hex = nullptr);

    // $XDG_STATE_HOME/slipstream-update or ~/.local/state/slipstream-update.
    std::string stateDir();

    // Exit codes of the apply step (also the launcher's contract).
    enum ApplyCode { APPLIED = 0, NOTHING = 10, FAILED = 11 };

    // Linux apply step supporting both full linux_tarball and staged delta patch trees.
    int applyStaged(const std::string& staged_json, const std::string& root, const std::string& state_dir,
                    std::string& message, const char* pubkey_hex = nullptr);

    // Entry for `--slipstream-apply-update ROOT`. Returns an ApplyCode. Linux only.
    int cliMain(int argc, char** argv);
}

#endif // SL_SLUPDATEAPPLY_H
