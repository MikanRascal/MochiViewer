/**
* @file llfloaterhoverheight.cpp
* @brief Controller for self avatar hover height
* @author vir@lindenlab.com
*
* $LicenseInfo:firstyear=2014&license=viewerlgpl$
* Second Life Viewer Source Code
* Copyright (C) 2014, Linden Research, Inc.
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
*
* Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
* $/LicenseInfo$
*/

#include "llviewerprecompiledheaders.h"

#include "llfloaterhoverheight.h"
#include "llcheckboxctrl.h"
#include "llsliderctrl.h"
#include "llviewercontrol.h"
#include "llsdserialize.h"
#include "llagent.h"
#include "llviewerregion.h"
#include "llvoavatarself.h"

LLFloaterHoverHeight::LLFloaterHoverHeight(const LLSD& key) : LLFloater(key)
{
}

void LLFloaterHoverHeight::syncFromPreferenceSetting(void *user_data, bool update_offset)
{
    F32 value = gSavedPerAccountSettings.getF32("AvatarHoverOffsetZ");

    LLFloaterHoverHeight *self = static_cast<LLFloaterHoverHeight*>(user_data);
    LLSliderCtrl* sldrCtrl = self->getChild<LLSliderCtrl>("HoverHeightSlider");
    sldrCtrl->setValue(value,false);

    if (isAgentAvatarValid() && update_offset)
    {
        LLVector3 offset(0.0, 0.0, llclamp(value,MIN_HOVER_Z,MAX_HOVER_Z));
        LL_INFOS("Avatar") << "setting hover from preference setting " << offset[2] << LL_ENDL;
        gAgentAvatarp->setHoverOffset(offset);
        //gAgentAvatarp->sendHoverHeight();
    }
}

bool LLFloaterHoverHeight::postBuild()
{
    LLSliderCtrl* sldrCtrl = getChild<LLSliderCtrl>("HoverHeightSlider");
    sldrCtrl->setMinValue(MIN_HOVER_Z);
    sldrCtrl->setMaxValue(MAX_HOVER_Z);
    sldrCtrl->setSliderMouseUpCallback(boost::bind(&LLFloaterHoverHeight::onFinalCommit,this));
    sldrCtrl->setSliderEditorCommitCallback(boost::bind(&LLFloaterHoverHeight::onFinalCommit,this));
    childSetCommitCallback("HoverHeightSlider", &LLFloaterHoverHeight::onSliderMoved, NULL);
    childSetAction("ResetButton", boost::bind(&LLFloaterHoverHeight::onResetButtonClicked, this));

    if (LLCheckBoxCtrl* auto_check = findChild<LLCheckBoxCtrl>("AutoHoverCheck"))
    {
        auto_check->setCommitCallback([this](LLUICtrl*, const LLSD&) { onAutoHoverToggled(); });
    }
    if (LLCheckBoxCtrl* sit_check = findChild<LLCheckBoxCtrl>("AutoHoverSitResetCheck"))
    {
        sit_check->setCommitCallback([this](LLUICtrl*, const LLSD&) { onAutoHoverSitResetToggled(); });
    }
    if (LLCheckBoxCtrl* ground_check = findChild<LLCheckBoxCtrl>("AutoHoverGroundPosesCheck"))
    {
        ground_check->setCommitCallback([this](LLUICtrl*, const LLSD&) { onAutoHoverGroundPosesToggled(); });
    }
    if (LLCheckBoxCtrl* float_check = findChild<LLCheckBoxCtrl>("AutoHoverKeepFloatingCheck"))
    {
        float_check->setCommitCallback([this](LLUICtrl*, const LLSD&) { onAutoHoverKeepFloatingToggled(); });
    }
    if (LLSliderCtrl* bias_sldr = findChild<LLSliderCtrl>("AutoHoverBiasSlider"))
    {
        bias_sldr->setCommitCallback([this](LLUICtrl*, const LLSD&) { onAutoHoverBiasChanged(); });
        bias_sldr->setSliderEditorCommitCallback([this](LLUICtrl*, const LLSD&) { onAutoHoverBiasChanged(); });
    }
    if (LLUICtrl* down_btn = findChild<LLUICtrl>("AutoHoverBiasDownBtn"))
    {
        down_btn->setCommitCallback([this](LLUICtrl*, const LLSD&) { onAutoHoverBiasNudge(-0.005f); });
    }
    if (LLUICtrl* up_btn = findChild<LLUICtrl>("AutoHoverBiasUpBtn"))
    {
        up_btn->setCommitCallback([this](LLUICtrl*, const LLSD&) { onAutoHoverBiasNudge(0.005f); });
    }
    if (LLUICtrl* zero_btn = findChild<LLUICtrl>("AutoHoverBiasResetBtn"))
    {
        zero_btn->setCommitCallback([this](LLUICtrl*, const LLSD&) { onAutoHoverBiasReset(); });
    }

    // Initialize slider from pref setting.
    syncFromPreferenceSetting(this);
    syncAutoHoverChecks();
    // Update slider on future pref changes.
    if (gSavedPerAccountSettings.getControl("AvatarHoverOffsetZ"))
    {
        mHoverPrefConn = gSavedPerAccountSettings.getControl("AvatarHoverOffsetZ")->getCommitSignal()->connect(boost::bind(&syncFromPreferenceSetting, this, false));
    }
    else
    {
        LL_WARNS() << "Control not found for AvatarHoverOffsetZ" << LL_ENDL;
    }
    if (LLControlVariablePtr ctrl = gSavedPerAccountSettings.getControl("AvatarAutoHoverHeight"))
    {
        mAutoHoverPrefConn = ctrl->getCommitSignal()->connect([this](LLControlVariable*, const LLSD&, const LLSD&) { syncAutoHoverChecks(); });
    }
    if (LLControlVariablePtr ctrl = gSavedPerAccountSettings.getControl("AvatarAutoHoverResetOnSit"))
    {
        mAutoHoverSitPrefConn = ctrl->getCommitSignal()->connect([this](LLControlVariable*, const LLSD&, const LLSD&) { syncAutoHoverChecks(); });
    }
    if (LLControlVariablePtr ctrl = gSavedPerAccountSettings.getControl("AvatarAutoHoverGroundPoses"))
    {
        mAutoHoverGroundPrefConn = ctrl->getCommitSignal()->connect([this](LLControlVariable*, const LLSD&, const LLSD&) { syncAutoHoverChecks(); });
    }
    if (LLControlVariablePtr ctrl = gSavedPerAccountSettings.getControl("AvatarAutoHoverKeepFloating"))
    {
        mAutoHoverFloatPrefConn = ctrl->getCommitSignal()->connect([this](LLControlVariable*, const LLSD&, const LLSD&) { syncAutoHoverChecks(); });
    }
    if (LLControlVariablePtr ctrl = gSavedPerAccountSettings.getControl("AvatarAutoHoverBias"))
    {
        mAutoHoverBiasPrefConn = ctrl->getCommitSignal()->connect([this](LLControlVariable*, const LLSD&, const LLSD&) { syncAutoHoverChecks(); });
    }

    updateEditEnabled();

    if (!mRegionChangedSlot.connected())
    {
        mRegionChangedSlot = gAgent.addRegionChangedCallback(boost::bind(&LLFloaterHoverHeight::onRegionChanged,this));
    }
    // Set up based on initial region.
    onRegionChanged();

    return true;
}

void LLFloaterHoverHeight::onOpen(const LLSD& key)
{
    LLFloater::onOpen(key);
    if (!mRegionChangedSlot.connected())
    {
        mRegionChangedSlot = gAgent.addRegionChangedCallback(boost::bind(&LLFloaterHoverHeight::onRegionChanged, this));
    }
    onRegionChanged();
    syncAutoHoverChecks();
}

void LLFloaterHoverHeight::onClose(bool app_quitting)
{
    if (mRegionChangedSlot.connected())
    {
        mRegionChangedSlot.disconnect();
    }
}

// static
void LLFloaterHoverHeight::onSliderMoved(LLUICtrl* ctrl, void* userData)
{
    if (isAgentAvatarValid())
    {
        LLSliderCtrl* sldrCtrl = static_cast<LLSliderCtrl*>(ctrl);
        F32 value = sldrCtrl->getValueF32();
        LLVector3 offset(0.0, 0.0, llclamp(value, MIN_HOVER_Z, MAX_HOVER_Z));
        LL_INFOS("Avatar") << "setting hover from slider moved" << offset[2] << LL_ENDL;
        gAgentAvatarp->noteExternalHoverChange(offset[2]);
        gAgentAvatarp->setHoverOffset(offset, false);
    }
}

void LLFloaterHoverHeight::syncAutoHoverChecks()
{
    const bool auto_on = gSavedPerAccountSettings.getBOOL("AvatarAutoHoverHeight");
    if (LLCheckBoxCtrl* auto_check = findChild<LLCheckBoxCtrl>("AutoHoverCheck"))
    {
        auto_check->setValue(auto_on);
    }
    if (LLCheckBoxCtrl* sit_check = findChild<LLCheckBoxCtrl>("AutoHoverSitResetCheck"))
    {
        sit_check->setValue(gSavedPerAccountSettings.getBOOL("AvatarAutoHoverResetOnSit"));
    }
    if (LLCheckBoxCtrl* ground_check = findChild<LLCheckBoxCtrl>("AutoHoverGroundPosesCheck"))
    {
        ground_check->setValue(gSavedPerAccountSettings.getBOOL("AvatarAutoHoverGroundPoses"));
        ground_check->setEnabled(auto_on);
    }
    if (LLCheckBoxCtrl* float_check = findChild<LLCheckBoxCtrl>("AutoHoverKeepFloatingCheck"))
    {
        float_check->setValue(gSavedPerAccountSettings.getBOOL("AvatarAutoHoverKeepFloating"));
        float_check->setEnabled(auto_on);
    }
    if (LLSliderCtrl* bias_sldr = findChild<LLSliderCtrl>("AutoHoverBiasSlider"))
    {
        bias_sldr->setValue(gSavedPerAccountSettings.getF32("AvatarAutoHoverBias"), false);
        bias_sldr->setEnabled(auto_on);
    }
    if (LLUICtrl* down_btn = findChild<LLUICtrl>("AutoHoverBiasDownBtn"))
    {
        down_btn->setEnabled(auto_on);
    }
    if (LLUICtrl* up_btn = findChild<LLUICtrl>("AutoHoverBiasUpBtn"))
    {
        up_btn->setEnabled(auto_on);
    }
    if (LLUICtrl* zero_btn = findChild<LLUICtrl>("AutoHoverBiasResetBtn"))
    {
        zero_btn->setEnabled(auto_on);
    }
}

void LLFloaterHoverHeight::onAutoHoverToggled()
{
    if (LLCheckBoxCtrl* auto_check = findChild<LLCheckBoxCtrl>("AutoHoverCheck"))
    {
        gSavedPerAccountSettings.setBOOL("AvatarAutoHoverHeight", auto_check->get());
    }
}

void LLFloaterHoverHeight::onAutoHoverSitResetToggled()
{
    if (LLCheckBoxCtrl* sit_check = findChild<LLCheckBoxCtrl>("AutoHoverSitResetCheck"))
    {
        gSavedPerAccountSettings.setBOOL("AvatarAutoHoverResetOnSit", sit_check->get());
    }
}

void LLFloaterHoverHeight::onAutoHoverGroundPosesToggled()
{
    if (LLCheckBoxCtrl* ground_check = findChild<LLCheckBoxCtrl>("AutoHoverGroundPosesCheck"))
    {
        gSavedPerAccountSettings.setBOOL("AvatarAutoHoverGroundPoses", ground_check->get());
    }
}

void LLFloaterHoverHeight::onAutoHoverKeepFloatingToggled()
{
    if (LLCheckBoxCtrl* float_check = findChild<LLCheckBoxCtrl>("AutoHoverKeepFloatingCheck"))
    {
        gSavedPerAccountSettings.setBOOL("AvatarAutoHoverKeepFloating", float_check->get());
    }
}

void LLFloaterHoverHeight::onAutoHoverBiasChanged()
{
    if (LLSliderCtrl* bias_sldr = findChild<LLSliderCtrl>("AutoHoverBiasSlider"))
    {
        F32 val = llclamp(bias_sldr->getValueF32(), -0.25f, 0.25f);
        val = std::round(val * 1000.0f) * 0.001f;
        gSavedPerAccountSettings.setF32("AvatarAutoHoverBias", val);
    }
}

void LLFloaterHoverHeight::onAutoHoverBiasNudge(F32 delta)
{
    F32 next = llclamp(gSavedPerAccountSettings.getF32("AvatarAutoHoverBias") + delta, -0.25f, 0.25f);
    next = std::round(next * 1000.0f) * 0.001f;
    gSavedPerAccountSettings.setF32("AvatarAutoHoverBias", next);
}

void LLFloaterHoverHeight::onAutoHoverBiasReset()
{
    gSavedPerAccountSettings.setF32("AvatarAutoHoverBias", 0.0f);
}

// Do send-to-the-server work when slider drag completes, or new
// value entered as text.
void LLFloaterHoverHeight::onFinalCommit()
{
    LLSliderCtrl* sldrCtrl = getChild<LLSliderCtrl>("HoverHeightSlider");
    F32 value = sldrCtrl->getValueF32();
    gSavedPerAccountSettings.setF32("AvatarHoverOffsetZ",value);
}

// #1140: back to no hover (Firestorm's FIRE-33859 reset button), applied like a slider
// release: the avatar moves at once, AvatarHoverOffsetZ is saved and sent to the region.
void LLFloaterHoverHeight::onResetButtonClicked()
{
    LLSliderCtrl* sldrCtrl = getChild<LLSliderCtrl>("HoverHeightSlider");
    sldrCtrl->setValue(0.f);
    onSliderMoved(sldrCtrl, NULL);
    onFinalCommit();
}

void LLFloaterHoverHeight::onRegionChanged()
{
    updateEditEnabled();
    LLViewerRegion *region = gAgent.getRegion();
    if (region && !region->simulatorFeaturesReceived())
    {
        region->setSimulatorFeaturesReceivedCallback(boost::bind(&LLFloaterHoverHeight::onSimulatorFeaturesReceived,this,_1));
    }
}

void LLFloaterHoverHeight::onSimulatorFeaturesReceived(const LLUUID &region_id)
{
    LLViewerRegion *region = gAgent.getRegion();
    if (region && (region->getRegionID()==region_id))
    {
        updateEditEnabled();
    }
}

void LLFloaterHoverHeight::updateEditEnabled()
{
    bool enabled = gAgent.getRegion() && gAgent.getRegion()->avatarHoverHeightEnabled();
    LLSliderCtrl* sldrCtrl = getChild<LLSliderCtrl>("HoverHeightSlider");
    sldrCtrl->setEnabled(enabled);
    childSetEnabled("ResetButton", enabled);
    if (enabled)
    {
        syncFromPreferenceSetting(this);
    }
    syncAutoHoverChecks();
}


