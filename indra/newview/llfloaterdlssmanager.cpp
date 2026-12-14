/**
 * @file llfloaterdlssmanager.cpp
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

#include "llviewerprecompiledheaders.h"

#include "llfloaterdlssmanager.h"

#include "llbutton.h"
#include "llcheckboxctrl.h"
#include "llclipboard.h"
#include "llcombobox.h"
#include "lldirpicker.h"
#include "llfilepicker.h"
#include "lltextbox.h"
#include "llviewermenufile.h"
#include "llweb.h"

namespace
{
    std::string formatLibLine(const SLDlssManager::LibraryState& st)
    {
        if (!st.present) return "Not installed";
        std::string line = st.version.empty() ? st.filename : (st.version + " (" + st.filename + ")");
        if (st.isDevBuild)
        {
            line += " [dev watermark build]";
        }
        else if (!st.signatureValid)
        {
            line += " [signature invalid: " + (st.signatureDetail.empty() ? std::string("untrusted") : st.signatureDetail) + "]";
        }
        return line;
    }

    std::string joinList(const std::vector<std::string>& items)
    {
        std::string out;
        for (const std::string& s : items)
        {
            if (!out.empty()) out += ", ";
            out += s;
        }
        return out;
    }
}

LLFloaterDlssManager::LLFloaterDlssManager(const LLSD& key)
    : LLFloater(key)
{
}

bool LLFloaterDlssManager::postBuild()
{
    getChild<LLButton>("open_folder_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onOpenFolder(); });
    getChild<LLButton>("copy_build_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onCopyBuildCmd(); });
    getChild<LLButton>("refresh_releases_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onRefreshReleases(); });
    getChild<LLButton>("view_license_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onViewLicense(); });
    getChild<LLButton>("download_stage_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onDownloadStage(); });
    getChild<LLButton>("cancel_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onCancelDownload(); });
    getChild<LLButton>("import_files_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onImportFiles(); });
    getChild<LLButton>("import_folder_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onImportFolder(); });
    getChild<LLButton>("rollback_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onRollback(); });
    getChild<LLButton>("clear_pending_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { onClearPending(); });

    getChild<LLComboBox>("release_combo")->setCommitCallback([this](LLUICtrl*, const LLSD&) { updateButtonStates(); });
    getChild<LLCheckBoxCtrl>("accept_license_chk")->setCommitCallback([this](LLUICtrl*, const LLSD&) { updateButtonStates(); });
    getChild<LLCheckBoxCtrl>("dl_sr_chk")->setCommitCallback([this](LLUICtrl*, const LLSD&) { updateButtonStates(); });
    getChild<LLCheckBoxCtrl>("dl_rr_chk")->setCommitCallback([this](LLUICtrl*, const LLSD&) { updateButtonStates(); });
    getChild<LLCheckBoxCtrl>("dl_fg_chk")->setCommitCallback([this](LLUICtrl*, const LLSD&) { updateButtonStates(); });

    return true;
}

void LLFloaterDlssManager::onOpen(const LLSD&)
{
    refreshStatus();
    if (!mReleasesLoaded && !SLDlssManager::isBusy())
    {
        onRefreshReleases();
    }
}

void LLFloaterDlssManager::refreshStatus()
{
    const SLDlssManager::Status st = SLDlssManager::inspect();
    mHasPending = !st.pendingFiles.empty();
    mHasBackup = !st.backupFiles.empty();

    getChild<LLTextBox>("dlss_dir_value")->setText(st.dir);

    std::string shim_line;
    if (!st.shimPresent && !st.shimLoaded)
    {
        shim_line = "Not installed (required to enable DLSS)";
    }
    else
    {
        shim_line = st.shimVersion.empty() ? st.shimFilename : (st.shimVersion + " (" + st.shimFilename + ")");
        if (!st.shimLoaded) shim_line += " [loads on next restart]";
    }
    getChild<LLTextBox>("shim_value")->setText(shim_line);
    getChild<LLTextBox>("sr_value")->setText(formatLibLine(st.sr));
    getChild<LLTextBox>("rr_value")->setText(formatLibLine(st.rr));
    getChild<LLTextBox>("fg_value")->setText(formatLibLine(st.fg));

    if (mHasPending)
    {
        std::string p = "Pending on next restart";
        if (!st.pendingTag.empty()) p += " (" + st.pendingTag + ")";
        p += ": " + joinList(st.pendingFiles);
        getChild<LLTextBox>("pending_status")->setText(p);
    }
    else if (!st.lastApplyNote.empty())
    {
        getChild<LLTextBox>("pending_status")->setText(st.lastApplyNote);
    }
    else
    {
        getChild<LLTextBox>("pending_status")->setText(std::string("No pending update."));
    }

    getChild<LLButton>("copy_build_btn")->setVisible(!st.shimPresent && !st.shimLoaded);
    updateButtonStates();
}

void LLFloaterDlssManager::updateButtonStates()
{
    const bool busy = SLDlssManager::isBusy();
    const bool accepted = getChild<LLCheckBoxCtrl>("accept_license_chk")->get();
    const bool any_sel = getChild<LLCheckBoxCtrl>("dl_sr_chk")->get()
                      || getChild<LLCheckBoxCtrl>("dl_rr_chk")->get()
                      || getChild<LLCheckBoxCtrl>("dl_fg_chk")->get();
    const bool has_tag = !getChild<LLComboBox>("release_combo")->getSelectedValue().asString().empty();

    getChild<LLButton>("refresh_releases_btn")->setEnabled(!busy);
    getChild<LLButton>("download_stage_btn")->setEnabled(!busy && accepted && any_sel && has_tag);
    getChild<LLButton>("cancel_btn")->setEnabled(busy);
    getChild<LLButton>("import_files_btn")->setEnabled(!busy);
    getChild<LLButton>("import_folder_btn")->setEnabled(!busy);
    getChild<LLButton>("rollback_btn")->setEnabled(!busy && mHasBackup);
    getChild<LLButton>("clear_pending_btn")->setEnabled(!busy && mHasPending);
}

void LLFloaterDlssManager::setActivityText(const std::string& text)
{
    getChild<LLTextBox>("activity_text")->setText(text);
}

void LLFloaterDlssManager::onRefreshReleases()
{
    setActivityText("Fetching official NVIDIA/DLSS releases...");

    LLHandle<LLFloater> handle = getHandle();
    SLDlssManager::fetchReleases([handle](bool ok, const std::vector<SLDlssManager::ReleaseInfo>& releases, const std::string& msg)
    {
        auto* self = dynamic_cast<LLFloaterDlssManager*>(handle.get());
        if (!self) return;

        if (ok)
        {
            LLComboBox* combo = self->getChild<LLComboBox>("release_combo");
            combo->removeall();
            for (const auto& r : releases)
            {
                std::string label = r.tag;
                if (!r.publishedAt.empty()) label += " (" + r.publishedAt + ")";
                combo->add(label, LLSD(r.tag));
            }
            if (!releases.empty()) combo->selectFirstItem();
            self->mReleasesLoaded = true;
        }
        self->setActivityText(msg);
        self->updateButtonStates();
    });
    updateButtonStates();
}

void LLFloaterDlssManager::onDownloadStage()
{
    const std::string tag = getChild<LLComboBox>("release_combo")->getSelectedValue().asString();
    if (tag.empty()) return;

    SLDlssManager::StageSelection sel;
    sel.wantSr = getChild<LLCheckBoxCtrl>("dl_sr_chk")->get();
    sel.wantRr = getChild<LLCheckBoxCtrl>("dl_rr_chk")->get();
    sel.wantFg = getChild<LLCheckBoxCtrl>("dl_fg_chk")->get();

    setActivityText("Starting download for " + tag + "...");
    LLHandle<LLFloater> handle = getHandle();
    SLDlssManager::stageRelease(
        tag, sel,
        [handle](const std::string& stage, double)
        {
            auto* self = dynamic_cast<LLFloaterDlssManager*>(handle.get());
            if (self) self->setActivityText(stage);
        },
        [handle](bool, const std::string& msg)
        {
            auto* self = dynamic_cast<LLFloaterDlssManager*>(handle.get());
            if (!self) return;
            self->setActivityText(msg);
            self->refreshStatus();
        });
    updateButtonStates();
}

void LLFloaterDlssManager::onCancelDownload()
{
    SLDlssManager::cancelActive();
    setActivityText("Cancelling download...");
}

void LLFloaterDlssManager::onImportFiles()
{
    LLHandle<LLFloater> handle = getHandle();
    LLFilePickerReplyThread::startPicker(
        [handle](const std::vector<std::string>& filenames, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
        {
            auto* self = dynamic_cast<LLFloaterDlssManager*>(handle.get());
            if (!self || filenames.empty()) return;
            self->setActivityText("Verifying selected files...");
            SLDlssManager::stageLocalPaths(filenames, [handle](bool, const std::string& msg)
            {
                auto* s = dynamic_cast<LLFloaterDlssManager*>(handle.get());
                if (!s) return;
                s->setActivityText(msg);
                s->refreshStatus();
            });
            self->updateButtonStates();
        },
        LLFilePicker::FFLOAD_ALL, true);
}

void LLFloaterDlssManager::onImportFolder()
{
    LLHandle<LLFloater> handle = getHandle();
    (new LLDirPickerThread(
        [handle](const std::vector<std::string>& dirs, std::string)
        {
            auto* self = dynamic_cast<LLFloaterDlssManager*>(handle.get());
            if (!self || dirs.empty()) return;
            self->setActivityText("Scanning and verifying folder...");
            SLDlssManager::stageLocalPaths(dirs, [handle](bool, const std::string& msg)
            {
                auto* s = dynamic_cast<LLFloaterDlssManager*>(handle.get());
                if (!s) return;
                s->setActivityText(msg);
                s->refreshStatus();
            });
            self->updateButtonStates();
        },
        std::string()))->getFile();
}

void LLFloaterDlssManager::onRollback()
{
    std::string msg;
    SLDlssManager::stageRollback(msg);
    setActivityText(msg);
    refreshStatus();
}

void LLFloaterDlssManager::onClearPending()
{
    std::string msg;
    SLDlssManager::clearPending(msg);
    setActivityText(msg);
    refreshStatus();
}

void LLFloaterDlssManager::onOpenFolder()
{
    if (!SLDlssManager::openDlssFolder())
    {
        setActivityText("Could not open DLSS folder.");
    }
}

void LLFloaterDlssManager::onViewLicense()
{
    LLWeb::loadURLExternal(SLDlssManager::kNvidiaLicenseUrl);
}

void LLFloaterDlssManager::onCopyBuildCmd()
{
    const std::string cmd = SLDlssManager::buildShimCommand();
    LLClipboard::instance().copyToClipboard(utf8str_to_wstring(cmd), 0, static_cast<S32>(cmd.size()));
    setActivityText("Copied local shim build command to clipboard.");
}
