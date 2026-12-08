/**
 * @file slfloaterfirstrun.cpp
 * @brief Welcome window (#132). See the header.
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

#include "llviewerprecompiledheaders.h"

#include "slfloaterfirstrun.h"

#include "llbutton.h"
#include "llcheckboxctrl.h"
#include "llfloaterreg.h"
#include "llnotificationsutil.h"
#include "lltextbox.h"
#include "llviewercontrol.h"
#include "llweb.h"
#include "slfloaterviewerimport.h"
#include "slviewerpresets.h"
#include "ssnewuilogin.h" // #703 sslogin::welcomeImport (the login card's step asks the same)

#include <algorithm>

namespace
{
const char* const HELP_URL = "https://slipstreamviewer.org/wiki/";

bool loggedIn()
{
    // Same test as the importer: per-account data (chat logs) exists once we know the account.
    return !gDirUtilp->getLindenUserDir().empty();
}

void saveSettings()
{
    gSavedSettings.saveToFile(gSavedSettings.getString("ClientSettingsFile"), true);
}
}

SLFloaterFirstRun::SLFloaterFirstRun(const LLSD& key)
:   LLFloater(key)
{
}

bool SLFloaterFirstRun::postBuild()
{
    mDescription = getChild<LLTextBox>("description");
    mImportText  = getChild<LLTextBox>("import_text");
    mImportCheck = getChild<LLCheckBoxCtrl>("import_check");
    mContinueBtn = getChild<LLButton>("continue_btn");

    for (const std::string& id : slpresets::presetIds())
    {
        getChild<LLUICtrl>("choice_" + id)->setCommitCallback([this, id](LLUICtrl*, const LLSD&) { onChoose(id); });
    }
    getChild<LLUICtrl>("help_btn")->setCommitCallback([](LLUICtrl*, const LLSD&) { openHelp(); });
    getChild<LLUICtrl>("skip_btn")->setCommitCallback([this](LLUICtrl*, const LLSD&) { closeFloater(); });
    mContinueBtn->setCommitCallback([this](LLUICtrl*, const LLSD&) { onContinue(); });
    return true;
}

void SLFloaterFirstRun::onOpen(const LLSD& key)
{
    findViewers();
    refresh();
}

void SLFloaterFirstRun::findViewers()
{
    // Look for other viewers' data once per opening (it reads a few directories).
    mFound.clear();
    for (const slimport::SourceViewer& viewer : SLFloaterViewerImport::findInstalledViewers())
    {
        mFound[viewer.id] = true;
    }
    // Re-opened from the menu: start from what was picked last time.
    mChoice = gSavedSettings.getString("FirstRunViewerChoice");
    const auto& ids = slpresets::presetIds();
    if (std::find(ids.begin(), ids.end(), mChoice) == ids.end()) mChoice.clear();
}

std::vector<SLFloaterFirstRun::Choice> SLFloaterFirstRun::choices() const
{
    std::vector<Choice> out;
    for (const std::string& id : slpresets::presetIds())
    {
        Choice c;
        c.id    = id;
        c.label = getChild<LLButton>("choice_" + id)->getLabelUnselected();
        c.desc  = getString("desc_" + id);
        const auto it = mFound.find(id);
        c.found = id != slpresets::defaultsId() && it != mFound.end() && it->second;
        out.push_back(c);
    }
    return out;
}

std::string SLFloaterFirstRun::importText(const std::string& id) const
{
    if (!importOffered(id)) return std::string();
    LLStringUtil::format_map_t args;
    args["[VIEWER]"] = viewerName(id);
    return getString(loggedIn() ? "import_found" : "import_found_login", args);
}

std::string SLFloaterFirstRun::controlLabel(const std::string& control) const
{
    if (const LLButton* b = findChild<LLButton>(control))
        return b->getLabelUnselected();
    if (const LLCheckBoxCtrl* c = findChild<LLCheckBoxCtrl>(control))
        return c->getLabel();
    return std::string();
}

// static
void SLFloaterFirstRun::openHelp()
{
    LLWeb::loadURLExternal(std::string(HELP_URL));
}

std::string SLFloaterFirstRun::viewerName(const std::string& id) const
{
    return getString("name_" + id);
}

bool SLFloaterFirstRun::importOffered(const std::string& id) const
{
    // (the login card's step asks the same: sslogin::welcomeImport)
    const auto it = mFound.find(id);
    return sslogin::welcomeImport(id, it != mFound.end() && it->second, slpresets::defaultsId());
}

void SLFloaterFirstRun::onChoose(const std::string& id)
{
    mChoice = id;
    refresh();
}

void SLFloaterFirstRun::refresh()
{
    for (const std::string& id : slpresets::presetIds())
    {
        getChild<LLButton>("choice_" + id)->setToggleState(id == mChoice);
    }
    mDescription->setText(getString(mChoice.empty() ? std::string("desc_none") : "desc_" + mChoice));

    const bool offer = importOffered(mChoice);
    if (offer)
    {
        mImportText->setText(importText(mChoice));
    }
    mImportText->setVisible(offer);
    mImportCheck->setVisible(offer);

    mContinueBtn->setEnabled(!mChoice.empty());
}

void SLFloaterFirstRun::onContinue()
{
    if (mChoice.empty()) return;
    continueWith(mChoice, importOffered(mChoice) && mImportCheck->get());
}

void SLFloaterFirstRun::continueWith(const std::string& id, bool import_wanted)
{
    if (id.empty()) return;
    const std::string choice = id;
    const bool import = importOffered(choice) && import_wanted;

    slpresets::Result result;
    if (!slpresets::apply(choice, result))
    {
        LL_WARNS("ViewerPresets") << "Could not apply viewer preset " << choice << LL_ENDL;
    }

    LLStringUtil::format_map_t what_args;
    what_args["[VIEWER]"] = viewerName(choice);
    LLSD args;
    args["WHAT"] = (choice == slpresets::defaultsId()) ? getString("applied_defaults") : getString("applied_viewer", what_args);
    args["RESTART"] = result.restart.empty() ? std::string() : " " + getString("restart_note");

    if (import)
    {
        // Settings, key bindings and the rest of the global data can be imported right away;
        // chat logs are per account, so before login we offer them again after the next login.
        if (!loggedIn())
        {
            gSavedSettings.setString("FirstRunImportPending", choice);
            saveSettings();
        }
        SLFloaterViewerImport::showForViewer(choice);
    }
    if (isInVisibleChain())
        closeFloater();
    LLNotificationsUtil::add("FirstRunPresetApplied", args);
}

// static
void SLFloaterFirstRun::undoPresets()
{
    if (!slpresets::hasBackup()) return;
    LLNotificationsUtil::add("FirstRunConfirmUndo", LLSD(), LLSD(), [](const LLSD& notification, const LLSD& response)
    {
        if (LLNotificationsUtil::getSelectedOption(notification, response) != 0) return false;
        slpresets::Result result;
        slpresets::undo(result);
        if (SLFloaterFirstRun* self = LLFloaterReg::findTypedInstance<SLFloaterFirstRun>("sl_first_run"))
        {
            self->mChoice.clear();
            self->refresh();
        }
        return false;
    });
}

// static
bool SLFloaterFirstRun::firstRunDue()
{
    return gSavedSettings.getBOOL("FirstLoginThisInstall") && !gSavedSettings.getBOOL("FirstRunChooserShown");
}

// static
void SLFloaterFirstRun::markShown()
{
    // Marked when shown, not on Continue: the login screen can come back (failed login), and
    // the window links the help pages, so the #420 "New to Slipstream?" notice is not needed.
    gSavedSettings.setBOOL("FirstRunChooserShown", true);
    gSavedSettings.setBOOL("HelpWelcomeShown", true);
    saveSettings();
}

// static
void SLFloaterFirstRun::showIfFirstRun()
{
    if (!firstRunDue())
    {
        return;
    }
    markShown();
    LLFloaterReg::showInstance("sl_first_run");
}

// static
void SLFloaterFirstRun::offerPendingImport()
{
    // #1389: each account that viewer knows is asked once (the setting stays), not just the
    // first one logged in, and only when that viewer has data for it.
    const std::string viewer_id = gSavedSettings.getString("FirstRunImportPending");
    if (viewer_id.empty() || !loggedIn() || gSavedPerAccountSettings.getBOOL("FirstRunImportOffered")) return;
    gSavedPerAccountSettings.setBOOL("FirstRunImportOffered", true);

    const std::string account = SLFloaterViewerImport::currentAccountName();
    std::string label;
    for (const slimport::SourceViewer& viewer : SLFloaterViewerImport::findInstalledViewers())
    {
        if (viewer.id != viewer_id) continue;
        for (const slimport::SourceAccount& source : slimport::findAccounts(viewer))
        {
            if (source.name == account)
            {
                label = viewer.label;
                break;
            }
        }
        break;
    }
    if (label.empty()) return;     // their data is gone, or they never used this account there

    LLSD args;
    args["VIEWER"] = label;
    LLNotificationsUtil::add("FirstRunImportChat", args, LLSD(), [viewer_id](const LLSD& notification, const LLSD& response)
    {
        if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
        {
            SLFloaterViewerImport::showForViewer(viewer_id);
        }
        return false;
    });
}
