/**
 * @file llfloaterdlssmanager.h
 * @brief Floater for inspecting, updating, importing, and rolling back DLSS runtime libraries.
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

#ifndef LL_LLFLOATERDLSSMANAGER_H
#define LL_LLFLOATERDLSSMANAGER_H

#include "llfloater.h"
#include "sldlssmanager.h"

class LLFloaterDlssManager final : public LLFloater
{
public:
    explicit LLFloaterDlssManager(const LLSD& key);
    bool postBuild() override;
    void onOpen(const LLSD& key) override;

private:
    void refreshStatus();
    void updateButtonStates();
    void onRefreshReleases();
    void onDownloadStage();
    void onCancelDownload();
    void onImportFiles();
    void onImportFolder();
    void onRollback();
    void onClearPending();
    void onOpenFolder();
    void onViewLicense();
    void onCopyBuildCmd();
    void setActivityText(const std::string& text);

    bool mReleasesLoaded = false;
    bool mHasPending = false;
    bool mHasBackup = false;
};

#endif // LL_LLFLOATERDLSSMANAGER_H
