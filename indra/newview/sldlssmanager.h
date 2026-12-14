/**
 * @file sldlssmanager.h
 * @brief License-clean DLSS runtime manager: inspects installed DLSS binaries, fetches
 *        official NVIDIA/DLSS releases directly to the user's machine after explicit
 *        license acceptance, verifies Authenticode signatures (Windows) and sizes, stages
 *        updates into <dlss_dir>/pending, and atomically swaps them at startup before
 *        LLVKNeuralRecon loads the shim. Contains zero NVIDIA headers, code, or binaries.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Mochi Viewer Source Code
 * Copyright (C) 2026, Mochi Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#ifndef SL_SLDLSSMANAGER_H
#define SL_SLDLSSMANAGER_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace SLDlssManager
{
    inline constexpr const char* kNvidiaLicenseUrl = "https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt";
    inline constexpr const char* kNvidiaReleasesApi = "https://api.github.com/repos/NVIDIA/DLSS/releases?per_page=15";
    inline constexpr const char* kNvidiaRawPrefix = "https://raw.githubusercontent.com/NVIDIA/DLSS/";

    enum class Component
    {
        Unknown = 0,
        Shim,
        SuperResolution,
        RayReconstruction,
        FrameGeneration
    };

    struct LibraryState
    {
        bool        present = false;
        std::string filename;
        std::string version;
        bool        signatureValid = false;   // Windows: WinVerifyTrust + NVIDIA Corporation signer
        bool        isDevBuild = false;       // Windows: VS_FF_DEBUG or dev watermark build
        std::string signatureDetail;
    };

    struct Status
    {
        std::string  dir;
        bool         shimPresent = false;
        bool         shimLoaded = false;
        std::string  shimVersion;
        std::string  shimFilename;
        LibraryState sr;
        LibraryState rr;
        LibraryState fg;
        std::vector<std::string> pendingFiles;
        std::string  pendingTag;
        std::vector<std::string> backupFiles;
        std::string  lastApplyNote;
    };

    struct ReleaseInfo
    {
        std::string tag;
        std::string name;
        std::string publishedAt;
        std::string htmlUrl;
    };

    struct StageSelection
    {
        bool wantSr = true;
        bool wantRr = true;
        bool wantFg = true;
    };

    using ReleasesCallback = std::function<void(bool ok, const std::vector<ReleaseInfo>& releases, const std::string& message)>;
    using ProgressCallback = std::function<void(const std::string& stageText, double fraction)>;
    using DoneCallback     = std::function<void(bool ok, const std::string& message)>;

    // Pure helpers (also unit-testable without viewer state).
    bool        isValidReleaseTag(const std::string& tag);
    bool        isAllowedRawDownloadUrl(const std::string& url);
    Component   classifyFilename(const std::string& filename);
    std::string extractSoVersion(const std::string& filename);

    // Resolves the DLSS folder using RenderVKDlssShimPath (folder or file path) and default_dir.
    std::string resolveDir(const std::string& configured_path, const std::string& default_dir);

    // Active DLSS folder for the running viewer.
    std::string activeDir();

    // Startup hook: runs BEFORE LLVKNeuralRecon::load(). Re-verifies staged files in
    // <dlss_dir>/pending, backs up replaced files into <dlss_dir>/backup, and atomically
    // swaps them into <dlss_dir>. Returns number of files applied.
    int applyPendingAtStartup(const std::string& dlss_dir);

    // Human-readable result of the startup swap (empty if nothing was pending).
    std::string lastApplyNote();

    // Inspects installed, pending, and backup DLSS libraries on disk.
    Status inspect();

    // True while a release query, download, or local verification is running.
    bool isBusy();

    // Requests cancellation of any active download.
    void cancelActive();

    // Fetches official release tags from github.com/NVIDIA/DLSS (non-blocking coroutine).
    void fetchReleases(ReleasesCallback cb);

    // Downloads and verifies official rel/ libraries for `tag` directly from github.com/NVIDIA/DLSS
    // into <dlss_dir>/pending. Caller must have obtained explicit user acceptance of kNvidiaLicenseUrl.
    void stageRelease(const std::string& tag, StageSelection sel, ProgressCallback progress_cb, DoneCallback done_cb);

    // Verifies and stages one or more user-selected local DLL/SO files or directories into <dlss_dir>/pending.
    void stageLocalPaths(const std::vector<std::string>& paths, DoneCallback done_cb);

    // Stages <dlss_dir>/backup/* into <dlss_dir>/pending so the next restart restores the previous files.
    bool stageRollback(std::string& message_out);

    // Removes all staged files in <dlss_dir>/pending.
    bool clearPending(std::string& message_out);

    // Opens the DLSS directory in the OS file manager (creating it first if missing).
    bool openDlssFolder();

    // Returns the local build command for slipstream_ngx on this platform.
    std::string buildShimCommand();
}

#endif // SL_SLDLSSMANAGER_H
