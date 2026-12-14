/**
 * @file llvoavatar.cpp
 * @brief Implementation of LLVOAvatar class which is a derivation fo LLViewerObject
 *
 * $LicenseInfo:firstyear=2001&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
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

#include "llvoavatarself.h"
#include "slbridge.h"
#include "llvoavatar.h"

#include "pipeline.h"

#include "llagent.h" //  Get state values from here
#include "llattachmentsmgr.h"
#include "llagentcamera.h"
#include "llagentwearables.h"
#include "llhudeffecttrail.h"
#include "llhudmanager.h"
#include "llinventoryfunctions.h"
#include "lllocaltextureobject.h"
#include "llnotificationsutil.h"
#include "llselectmgr.h"
#include "lltoolgrab.h" // for needsRenderBeam
#include "lltoolmgr.h" // for needsRenderBeam
#include "lltoolmorph.h"
#include "lltrans.h"
#include "llviewercamera.h"
#include "llviewerwindow.h"
#include "llcleaningest.h"
#include "llviewercontrol.h"
#include "llviewermenu.h"
#include "llviewerobjectlist.h"
#include "llviewerstats.h"
#include "llviewerregion.h"
#include "llviewertexlayer.h"
#include "llviewerwearable.h"
#include "llappearancemgr.h"
#include "llanimationstates.h"
#include "llmeshrepository.h"
#include "llskinningutil.h"
#include "llgltfmaterial.h"
#include "llsurface.h"
#include "llvovolume.h"
#include "llworld.h"
#include "llsdutil.h"
#include "llstartup.h"
#include "llsdserialize.h"
#include "llcorehttputil.h"
#include "lluiusage.h"
// [RLVa:KB] - Checked: RLVa-2.0.2
#include "rlvhandler.h"
#include "rlvhelper.h"
#include "rlvlocks.h"
// [/RLVa:KB]
// [SL:KB] - Patch: Appearance-TeleportAttachKill | Checked: Catznip-4.0
#include "llviewerparcelmgr.h"
extern bool gTeleportDisplay;
// [/SL:KB]

#include "piemenu.h"
#include "pieseparator.h"
#include "pieslice.h"

#include <boost/lexical_cast.hpp>

LLPointer<LLVOAvatarSelf> gAgentAvatarp = NULL;

bool isAgentAvatarValid()
{
    return (gAgentAvatarp.notNull() && gAgentAvatarp->isValid());
}

void selfStartPhase(const std::string& phase_name)
{
    if (isAgentAvatarValid())
    {
        gAgentAvatarp->startPhase(phase_name);
    }
}

void selfStopPhase(const std::string& phase_name, bool err_check)
{
    if (isAgentAvatarValid())
    {
        gAgentAvatarp->stopPhase(phase_name, err_check);
    }
}

void selfClearPhases()
{
    if (isAgentAvatarValid())
    {
        gAgentAvatarp->clearPhases();
    }
}

using namespace LLAvatarAppearanceDefines;


LLSD summarize_by_buckets(std::vector<LLSD> in_records, std::vector<std::string> by_fields, std::string val_field);

/*********************************************************************************
 **                                                                             **
 ** Begin private LLVOAvatarSelf Support classes
 **
 **/

struct LocalTextureData
{
    LocalTextureData() :
        mIsBakedReady(false),
        mDiscard(MAX_DISCARD_LEVEL+1),
        mImage(NULL),
        mWearableID(IMG_DEFAULT_AVATAR),
        mTexEntry(NULL)
    {}
    LLPointer<LLViewerFetchedTexture> mImage;
    bool mIsBakedReady;
    S32 mDiscard;
    LLUUID mWearableID; // UUID of the wearable that this texture belongs to, not of the image itself
    LLTextureEntry *mTexEntry;
};

//-----------------------------------------------------------------------------
// Callback data
//-----------------------------------------------------------------------------


/**
 **
 ** End LLVOAvatarSelf Support classes
 **                                                                             **
 *********************************************************************************/


//-----------------------------------------------------------------------------
// Static Data
//-----------------------------------------------------------------------------


/*********************************************************************************
 **                                                                             **
 ** Begin LLVOAvatarSelf Constructor routines
 **
 **/

LLVOAvatarSelf::LLVOAvatarSelf(const LLUUID& id,
                               const LLPCode pcode,
                               LLViewerRegion* regionp) :
    LLVOAvatar(id, pcode, regionp),
// [RLVa:KB] - Checked: 2012-07-28 (RLVa-1.4.7)
    mAttachmentSignal(NULL),
// [/RLVa:KB]
    mScreenp(NULL),
    mLastRegionHandle(0),
    mRegionCrossingCount(0),
    // Value outside legal range, so will always be a mismatch the
    // first time through.
    mLastHoverOffsetSent(LLVector3(0.0f, 0.0f, -999.0f)),
    mInitialMetric(true),
    mMetricSequence(0)
{
    mMotionController.mIsSelf = true;

    LL_DEBUGS() << "Marking avatar as self " << id << LL_ENDL;
}

// Called periodically for diagnostics, return true when done.
bool output_self_av_texture_diagnostics()
{
    if (!isAgentAvatarValid())
        return true; // done checking

    gAgentAvatarp->outputRezDiagnostics();

    return false;
}

bool update_avatar_rez_metrics()
{
    if (!isAgentAvatarValid())
        return true;

    gAgentAvatarp->updateAvatarRezMetrics(false);

    return false;
}

void LLVOAvatarSelf::initInstance()
{
    bool status = true;
    // creates hud joint(mScreen) among other things
    status &= loadAvatarSelf();

    // adds attachment points to mScreen among other things
    LLVOAvatar::initInstance();

    LL_INFOS() << "Self avatar object created. Starting timer." << LL_ENDL;
    mDebugSelfLoadTimer.reset();
    // clear all times to -1 for debugging
    for (U32 i =0; i < LLAvatarAppearanceDefines::TEX_NUM_INDICES; ++i)
    {
        for (U32 j = 0; j <= MAX_DISCARD_LEVEL; ++j)
        {
            mDebugTextureLoadTimes[i][j] = -1.0f;
        }
    }

    for (U32 i =0; i < LLAvatarAppearanceDefines::BAKED_NUM_INDICES; ++i)
    {
        mDebugBakedTextureTimes[i][0] = -1.0f;
        mDebugBakedTextureTimes[i][1] = -1.0f;
    }

// [RLVa:KB] - Checked: 2010-12-12 (RLVa-1.2.2c) | Added: RLVa-1.2.2c
    RlvAttachPtLookup::initLookupTable();
// [/RLVa:KB]

    status &= buildMenus();
    if (!status)
    {
        LL_ERRS() << "Unable to load user's avatar" << LL_ENDL;
        return;
    }

    setHoverIfRegionEnabled();

    //doPeriodically(output_self_av_texture_diagnostics, 30.0);
    doPeriodically(update_avatar_rez_metrics, 5.0);
    doPeriodically(boost::bind(&LLVOAvatarSelf::checkStuckAppearance, this), 30.0);

    initAllJoints(); // mesh thread uses LLVOAvatarSelf as a joint source

    mInitFlags |= 1<<2;
}

void LLVOAvatarSelf::setHoverIfRegionEnabled()
{
    if (getRegion() && (getRegion()->simulatorFeaturesReceived() || getRegion()->avatarHoverHeightEnabled()))
    {
        if (getRegion()->avatarHoverHeightEnabled())
        {
            F32 hover_z = gSavedPerAccountSettings.getF32("AvatarHoverOffsetZ");
            setHoverOffset(LLVector3(0.0, 0.0, llclamp(hover_z,MIN_HOVER_Z,MAX_HOVER_Z)));
            LL_INFOS("Avatar") << avString() << " set hover height from debug setting " << hover_z << LL_ENDL;
            requestAutoHoverRecalc();
        }
        else
        {
            setHoverOffset(LLVector3(0.0, 0.0, 0.0));
            LL_INFOS("Avatar") << avString() << " zeroing hover height, region does not support" << LL_ENDL;
        }
    }
    else
    {
        LL_INFOS("Avatar") << avString() << " region or simulator features not known, no change on hover" << LL_ENDL;
        if (getRegion())
        {
            getRegion()->setSimulatorFeaturesReceivedCallback(boost::bind(&LLVOAvatarSelf::onSimulatorFeaturesReceived,this,_1));
        }

    }
}

bool LLVOAvatarSelf::checkStuckAppearance()
{
    const F32 CONDITIONAL_UNSTICK_INTERVAL = 300.0;
    const F32 UNCONDITIONAL_UNSTICK_INTERVAL = 600.0;

    if (gAgentWearables.isCOFChangeInProgress())
    {
        LL_DEBUGS("Avatar") << "checking for stuck appearance" << LL_ENDL;
        F32 change_time = gAgentWearables.getCOFChangeTime();
        LL_DEBUGS("Avatar") << "change in progress for " << change_time << " seconds" << LL_ENDL;
        S32 active_hp = LLAppearanceMgr::instance().countActiveHoldingPatterns();
        LL_DEBUGS("Avatar") << "active holding patterns " << active_hp << " seconds" << LL_ENDL;
        S32 active_copies = LLAppearanceMgr::instance().getActiveCopyOperations();
        LL_DEBUGS("Avatar") << "active copy operations " << active_copies << LL_ENDL;

        if ((change_time > CONDITIONAL_UNSTICK_INTERVAL && active_copies == 0) ||
            (change_time > UNCONDITIONAL_UNSTICK_INTERVAL))
        {
            gAgentWearables.notifyLoadingFinished();
        }
    }

    // Return false to continue running check periodically.
    return LLApp::isExiting();
}

// virtual
void LLVOAvatarSelf::markDead()
{
    mBeam = NULL;
    LLVOAvatar::markDead();
}

/*virtual*/ bool LLVOAvatarSelf::loadAvatar()
{
    bool success = LLVOAvatar::loadAvatar();

    // set all parameters stored directly in the avatar to have
    // the isSelfParam to be true - this is used to prevent
    // them from being animated or trigger accidental rebakes
    // when we copy params from the wearable to the base avatar.
    for (LLViewerVisualParam* param = (LLViewerVisualParam*) getFirstVisualParam();
         param;
         param = (LLViewerVisualParam*) getNextVisualParam())
    {
        if (param->getWearableType() != LLWearableType::WT_INVALID)
        {
            param->setIsDummy(true);
        }
    }

    return success;
}


bool LLVOAvatarSelf::loadAvatarSelf()
{
    bool success = true;
    // avatar_skeleton.xml
    if (!buildSkeletonSelf(sAvatarSkeletonInfo))
    {
        LL_WARNS() << "avatar file: buildSkeleton() failed" << LL_ENDL;
        return false;
    }

    return success;
}

bool LLVOAvatarSelf::buildSkeletonSelf(const LLAvatarSkeletonInfo *info)
{
    // add special-purpose "screen" joint
    mScreenp = new LLViewerJoint("mScreen", NULL);
    // for now, put screen at origin, as it is only used during special
    // HUD rendering mode
    // #919: the HUD layout aspect (the HUD rect), not the camera's: the VK world camera
    // spans the whole window, HUD space spans LL's world view rect.
    F32 aspect = gViewerWindow ? gViewerWindow->getHudAspectRatio() : LLViewerCamera::getInstance()->getAspect();
    LLVector3 scale(1.f, aspect, 1.f);
    mScreenp->setScale(scale);
    // SL-315
    mScreenp->setWorldPosition(LLVector3::zero);
    // need to update screen agressively when sidebar opens/closes, for example
    mScreenp->mUpdateXform = true;
    return true;
}

bool LLVOAvatarSelf::buildMenus()
{
    //-------------------------------------------------------------------------
    // build the attach and detach menus
    //-------------------------------------------------------------------------
    gAttachBodyPartPieMenus[0] = NULL;

    LLContextMenu::Params params;
    params.label(LLTrans::getString("BodyPartsRightArm"));
    params.name(params.label);
    params.visible(false);
    gAttachBodyPartPieMenus[1] = LLUICtrlFactory::create<LLContextMenu> (params);

    params.label(LLTrans::getString("BodyPartsHead"));
    params.name(params.label);
    gAttachBodyPartPieMenus[2] = LLUICtrlFactory::create<LLContextMenu> (params);

    params.label(LLTrans::getString("BodyPartsLeftArm"));
    params.name(params.label);
    gAttachBodyPartPieMenus[3] = LLUICtrlFactory::create<LLContextMenu> (params);

    gAttachBodyPartPieMenus[4] = NULL;

    params.label(LLTrans::getString("BodyPartsLeftLeg"));
    params.name(params.label);
    gAttachBodyPartPieMenus[5] = LLUICtrlFactory::create<LLContextMenu> (params);

    params.label(LLTrans::getString("BodyPartsTorso"));
    params.name(params.label);
    gAttachBodyPartPieMenus[6] = LLUICtrlFactory::create<LLContextMenu> (params);

    params.label(LLTrans::getString("BodyPartsRightLeg"));
    params.name(params.label);
    gAttachBodyPartPieMenus[7] = LLUICtrlFactory::create<LLContextMenu> (params);

    params.label(LLTrans::getString("BodyPartsEnhancedSkeleton"));
    params.name(params.label);
    gAttachBodyPartPieMenus[8] = LLUICtrlFactory::create<LLContextMenu>(params);

    gDetachBodyPartPieMenus[0] = NULL;

    params.label(LLTrans::getString("BodyPartsRightArm"));
    params.name(params.label);
    gDetachBodyPartPieMenus[1] = LLUICtrlFactory::create<LLContextMenu> (params);

    params.label(LLTrans::getString("BodyPartsHead"));
    params.name(params.label);
    gDetachBodyPartPieMenus[2] = LLUICtrlFactory::create<LLContextMenu> (params);

    params.label(LLTrans::getString("BodyPartsLeftArm"));
    params.name(params.label);
    gDetachBodyPartPieMenus[3] = LLUICtrlFactory::create<LLContextMenu> (params);

    gDetachBodyPartPieMenus[4] = NULL;

    params.label(LLTrans::getString("BodyPartsLeftLeg"));
    params.name(params.label);
    gDetachBodyPartPieMenus[5] = LLUICtrlFactory::create<LLContextMenu> (params);

    params.label(LLTrans::getString("BodyPartsTorso"));
    params.name(params.label);
    gDetachBodyPartPieMenus[6] = LLUICtrlFactory::create<LLContextMenu> (params);

    params.label(LLTrans::getString("BodyPartsRightLeg"));
    params.name(params.label);
    gDetachBodyPartPieMenus[7] = LLUICtrlFactory::create<LLContextMenu> (params);

    params.label(LLTrans::getString("BodyPartsEnhancedSkeleton"));
    params.name(params.label);
    gDetachBodyPartPieMenus[8] = LLUICtrlFactory::create<LLContextMenu>(params);

    for (S32 i = 0; i < 9; i++)
    {
        if (gAttachBodyPartPieMenus[i])
        {
            gAttachPieMenu->appendContextSubMenu( gAttachBodyPartPieMenus[i] );
        }
        else
        {
            for (attachment_map_t::iterator iter = mAttachmentPoints.begin();
                 iter != mAttachmentPoints.end();
                 ++iter)
            {
                LLViewerJointAttachment* attachment = iter->second;
                if (attachment && attachment->getGroup() == i)
                {
                    LLMenuItemCallGL::Params item_params;

                    std::string sub_piemenu_name = attachment->getName();
                    if (LLTrans::getString(sub_piemenu_name) != "")
                    {
                        item_params.label = LLTrans::getString(sub_piemenu_name);
                    }
                    else
                    {
                        item_params.label = sub_piemenu_name;
                    }
                    item_params.name =(item_params.label );
                    item_params.on_click.function_name = "Object.AttachToAvatar";
                    item_params.on_click.parameter = iter->first;
                    // [RLVa:KB] - No changes, but we do need the parameter to always be idxAttachPt for object_selected_and_point_valid()
                    item_params.on_enable.function_name = "Object.EnableWear";
                    item_params.on_enable.parameter = iter->first;
                    LLMenuItemCallGL* item = LLUICtrlFactory::create<LLMenuItemCallGL>(item_params);

                    gAttachPieMenu->addChild(item);

                    break;

                }
            }
        }

        if (gDetachBodyPartPieMenus[i])
        {
            gDetachPieMenu->appendContextSubMenu( gDetachBodyPartPieMenus[i] );
            gDetachAttSelfMenu->appendContextSubMenu(gDetachBodyPartPieMenus[i]);
            gDetachAvatarMenu->appendContextSubMenu(gDetachBodyPartPieMenus[i]);
        }
        else
        {
            for (attachment_map_t::iterator iter = mAttachmentPoints.begin();
                 iter != mAttachmentPoints.end();
                 ++iter)
            {
                LLViewerJointAttachment* attachment = iter->second;
                if (attachment && attachment->getGroup() == i)
                {
                    LLMenuItemCallGL::Params item_params;
                    std::string sub_piemenu_name = attachment->getName();
                    if (LLTrans::getString(sub_piemenu_name) != "")
                    {
                        item_params.label = LLTrans::getString(sub_piemenu_name);
                    }
                    else
                    {
                        item_params.label = sub_piemenu_name;
                    }
                    item_params.name =(item_params.label );
                    item_params.on_click.function_name = "Attachment.DetachFromPoint";
                    item_params.on_click.parameter = iter->first;
                    item_params.on_enable.function_name = "Attachment.PointFilled";
                    item_params.on_enable.parameter = iter->first;
                    LLMenuItemCallGL* item = LLUICtrlFactory::create<LLMenuItemCallGL>(item_params);

                    gDetachPieMenu->addChild(item);
                    gDetachAttSelfMenu->addChild(LLUICtrlFactory::create<LLMenuItemCallGL>(item_params));
                    gDetachAvatarMenu->addChild(LLUICtrlFactory::create<LLMenuItemCallGL>(item_params));
                    break;
                }
            }
        }
    }


    // add screen attachments
    for (attachment_map_t::iterator iter = mAttachmentPoints.begin();
         iter != mAttachmentPoints.end();
         ++iter)
    {
        LLViewerJointAttachment* attachment = iter->second;
        if (attachment->getGroup() == 9)
        {
            LLMenuItemCallGL::Params item_params;
            std::string sub_piemenu_name = attachment->getName();
            if (LLTrans::getString(sub_piemenu_name) != "")
            {
                item_params.label = LLTrans::getString(sub_piemenu_name);
            }
            else
            {
                item_params.label = sub_piemenu_name;
            }
            item_params.name =(item_params.label );
            item_params.on_click.function_name = "Object.AttachToAvatar";
            item_params.on_click.parameter = iter->first;
            // [RLVa:KB] - No changes, but we do need the parameter to always be idxAttachPt for object_selected_and_point_valid()
            item_params.on_enable.function_name = "Object.EnableWear";
            item_params.on_enable.parameter = iter->first;
            LLMenuItemCallGL* item = LLUICtrlFactory::create<LLMenuItemCallGL>(item_params);
            gAttachScreenPieMenu->addChild(item);

            item_params.on_click.function_name = "Attachment.DetachFromPoint";
            item_params.on_click.parameter = iter->first;
            item_params.on_enable.function_name = "Attachment.PointFilled";
            item_params.on_enable.parameter = iter->first;
            item = LLUICtrlFactory::create<LLMenuItemCallGL>(item_params);
            gDetachScreenPieMenu->addChild(item);
            gDetachHUDAttSelfMenu->addChild(LLUICtrlFactory::create<LLMenuItemCallGL>(item_params));
            gDetachHUDAvatarMenu->addChild(LLUICtrlFactory::create<LLMenuItemCallGL>(item_params));
        }
    }

    for (S32 pass = 0; pass < 2; pass++)
    {
        // *TODO: Skinning - gAttachSubMenu is an awful, awful hack
        if (!gAttachSubMenu)
        {
            break;
        }
        for (attachment_map_t::iterator iter = mAttachmentPoints.begin();
             iter != mAttachmentPoints.end();
             ++iter)
        {
            LLViewerJointAttachment* attachment = iter->second;
            if (attachment->getIsHUDAttachment() != (pass == 1))
            {
                continue;
            }
            LLMenuItemCallGL::Params item_params;
            std::string sub_piemenu_name = attachment->getName();
            if (LLTrans::getString(sub_piemenu_name) != "")
            {
                item_params.label = LLTrans::getString(sub_piemenu_name);
            }
            else
            {
                item_params.label = sub_piemenu_name;
            }
            item_params.name =(item_params.label );
            item_params.on_click.function_name = "Object.AttachToAvatar";
            item_params.on_click.parameter = iter->first;
            // [RLVa:KB] - No changes, but we do need the parameter to always be idxAttachPt for object_selected_and_point_valid()
            item_params.on_enable.function_name = "Object.EnableWear";
            item_params.on_enable.parameter = iter->first;
            //* TODO: Skinning:
            //LLSD params;
            //params["index"] = iter->first;
            //params["label"] = attachment->getName();
            //item->addEventHandler("on_enable", LLMenuItemCallGL::MenuCallback().function_name("Attachment.Label").parameter(params));

            LLMenuItemCallGL* item = LLUICtrlFactory::create<LLMenuItemCallGL>(item_params);
            gAttachSubMenu->addChild(item);

            item_params.on_click.function_name = "Attachment.DetachFromPoint";
            item_params.on_click.parameter = iter->first;
            item_params.on_enable.function_name = "Attachment.PointFilled";
            item_params.on_enable.parameter = iter->first;
            //* TODO: Skinning: item->addEventHandler("on_enable", LLMenuItemCallGL::MenuCallback().function_name("Attachment.Label").parameter(params));

            item = LLUICtrlFactory::create<LLMenuItemCallGL>(item_params);
            gDetachSubMenu->addChild(item);
        }
        if (pass == 0)
        {
            // put separator between non-hud and hud attachments
            gAttachSubMenu->addSeparator();
            gDetachSubMenu->addSeparator();
        }
    }

    for (S32 group = 0; group < 9; group++)
    {
        // skip over groups that don't have sub menus
        if (!gAttachBodyPartPieMenus[group] || !gDetachBodyPartPieMenus[group])
        {
            continue;
        }

        std::multimap<S32, S32> attachment_pie_menu_map;

        // gather up all attachment points assigned to this group, and throw into map sorted by pie slice number
        for (attachment_map_t::iterator iter = mAttachmentPoints.begin();
             iter != mAttachmentPoints.end();
             ++iter)
        {
            LLViewerJointAttachment* attachment = iter->second;
            if(attachment && attachment->getGroup() == group)
            {
                // use multimap to provide a partial order off of the pie slice key
                S32 pie_index = attachment->getPieSlice();
                attachment_pie_menu_map.insert(std::make_pair(pie_index, iter->first));
            }
        }

        // add in requested order to pie menu, inserting separators as necessary
        for (std::multimap<S32, S32>::iterator attach_it = attachment_pie_menu_map.begin();
             attach_it != attachment_pie_menu_map.end(); ++attach_it)
        {
            S32 attach_index = attach_it->second;

            LLViewerJointAttachment* attachment = get_if_there(mAttachmentPoints, attach_index, (LLViewerJointAttachment*)NULL);
            if (attachment)
            {
                LLMenuItemCallGL::Params item_params;
                item_params.name = attachment->getName();
                item_params.label = LLTrans::getString(attachment->getName());
                item_params.on_click.function_name = "Object.AttachToAvatar";
                item_params.on_click.parameter = attach_index;
                // [RLVa:KB] - No changes, but we do need the parameter to always be idxAttachPt for object_selected_and_point_valid()
                item_params.on_enable.function_name = "Object.EnableWear";
                item_params.on_enable.parameter = attach_index;

                LLMenuItemCallGL* item = LLUICtrlFactory::create<LLMenuItemCallGL>(item_params);
                gAttachBodyPartPieMenus[group]->addChild(item);

                item_params.on_click.function_name = "Attachment.DetachFromPoint";
                item_params.on_click.parameter = attach_index;
                item_params.on_enable.function_name = "Attachment.PointFilled";
                item_params.on_enable.parameter = attach_index;
                item = LLUICtrlFactory::create<LLMenuItemCallGL>(item_params);
                gDetachBodyPartPieMenus[group]->addChild(item);
            }
        }
    }
    buildPieMenus();
    return true;
}

// Attach / detach sub-pies of the radial menus (Firestorm <FS:Zi>): the same attachment
// points and callbacks as the context menus above, laid out on the 8 pie slices.
// Slice 0 (enhanced skeleton) is in the pie XUI; slice 4 stays empty.
void LLVOAvatarSelf::buildPieMenus()
{
    if (!gPieAttachMenu || !gPieDetachMenu || !gPieAttachScreenMenu || !gPieDetachScreenMenu)
        return;

    auto point_label = [](const LLViewerJointAttachment* attachment)
    {
        const std::string& name = attachment->getName();
        const std::string tr = LLTrans::getString(name);
        return tr.empty() ? name : tr;
    };
    auto make_slice = [](const std::string& label, const char* click, const char* enable, S32 point)
    {
        PieSlice::Params p;
        p.name = label;
        p.label = label;
        p.on_click.function_name = click;
        p.on_click.parameter = point;
        p.on_enable.function_name = enable;
        p.on_enable.parameter = point;
        return LLUICtrlFactory::create<PieSlice>(p);
    };

    // Body-part groups that get their own sub-pie (the rest are single slices).
    static const char* group_labels[PIE_MAX_SLICES] =
        { nullptr, "BodyPartsRightArm", "BodyPartsHead", "BodyPartsLeftArm", nullptr,
          "BodyPartsLeftLeg", "BodyPartsTorso", "BodyPartsRightLeg" };
    for (S32 i = 0; i < PIE_MAX_SLICES; ++i)
    {
        gPieAttachBodyPartMenus[i] = nullptr;
        gPieDetachBodyPartMenus[i] = nullptr;
        if (!group_labels[i]) continue;
        PieMenu::Params pp;
        pp.visible(false);
        pp.label(LLTrans::getString(group_labels[i]));
        pp.name(pp.label);
        gPieAttachBodyPartMenus[i] = LLUICtrlFactory::create<PieMenu>(pp);
        gPieDetachBodyPartMenus[i] = LLUICtrlFactory::create<PieMenu>(pp);
    }

    for (S32 i = 1; i < PIE_MAX_SLICES; ++i)
    {
        if (i == 4)
        {
            PieSeparator::Params sep;
            gPieAttachMenu->addChild(LLUICtrlFactory::create<PieSeparator>(sep));
            gPieDetachMenu->addChild(LLUICtrlFactory::create<PieSeparator>(sep));
            continue;
        }
        if (gPieAttachBodyPartMenus[i])
        {
            gPieAttachMenu->appendContextSubMenu(gPieAttachBodyPartMenus[i]);
            gPieDetachMenu->appendContextSubMenu(gPieDetachBodyPartMenus[i]);
            continue;
        }
        for (const auto& [point, attachment] : mAttachmentPoints)
        {
            if (attachment && attachment->getGroup() == i)
            {
                gPieAttachMenu->addChild(make_slice(point_label(attachment), "Object.AttachToAvatar", "Object.EnableWear", point));
                gPieDetachMenu->addChild(make_slice(point_label(attachment), "Attachment.DetachFromPoint", "Attachment.PointFilled", point));
                break;
            }
        }
    }

    // HUD points.
    for (const auto& [point, attachment] : mAttachmentPoints)
    {
        if (attachment && attachment->getGroup() == 9)
        {
            gPieAttachScreenMenu->addChild(make_slice(point_label(attachment), "Object.AttachToAvatar", "Object.EnableWear", point));
            gPieDetachScreenMenu->addChild(make_slice(point_label(attachment), "Attachment.DetachFromPoint", "Attachment.PointFilled", point));
        }
    }

    // Fill each body-part sub-pie in avatar_lad pie_slice order.
    for (S32 group = 0; group < PIE_MAX_SLICES; ++group)
    {
        if (!gPieAttachBodyPartMenus[group]) continue;
        std::multimap<S32, S32> by_slice;
        for (const auto& [point, attachment] : mAttachmentPoints)
        {
            if (attachment && attachment->getGroup() == group)
                by_slice.emplace(attachment->getPieSlice(), point);
        }
        for (const auto& [slice, point] : by_slice)
        {
            LLViewerJointAttachment* attachment = get_if_there(mAttachmentPoints, point, (LLViewerJointAttachment*)NULL);
            if (!attachment) continue;
            gPieAttachBodyPartMenus[group]->addChild(make_slice(point_label(attachment), "Object.AttachToAvatar", "Object.EnableWear", point));
            gPieDetachBodyPartMenus[group]->addChild(make_slice(point_label(attachment), "Attachment.DetachFromPoint", "Attachment.PointFilled", point));
        }
    }
}

void LLVOAvatarSelf::cleanup()
{
    markDead();
    delete mScreenp;
    mScreenp = NULL;
    mRegionp = NULL;
}

LLVOAvatarSelf::~LLVOAvatarSelf()
{
    cleanup();

// [RLVa:KB] - Checked: 2012-07-28 (RLVa-1.4.7)
    delete mAttachmentSignal;
// [/RLVa:KB]
}

/**
 **
 ** End LLVOAvatarSelf Constructor routines
 **                                                                             **
 *********************************************************************************/

// virtual
bool LLVOAvatarSelf::updateCharacter(LLAgent &agent)
{
    // update screen joint size
    if (mScreenp)
    {
        // #919: HUD attach points spread over the HUD rect's aspect (see buildSkeletonSelf).
        F32 aspect = gViewerWindow ? gViewerWindow->getHudAspectRatio() : LLViewerCamera::getInstance()->getAspect();
        LLVector3 scale(1.f, aspect, 1.f);
        const bool layout_changed = mScreenp->getScale() != scale;
        mScreenp->setScale(scale);
        mScreenp->updateWorldMatrixChildren();
        resetHUDAttachments();
        // The Vulkan HUD instances bake their attach point's matrix and ignore the
        // per-frame moved notices of an attachment whose own pose holds: on a layout
        // change (resize, fullscreen, nav bar, UI scale) re-pose them, or edge-anchored
        // HUDs stay at the old aspect's positions (off screen after entering fullscreen).
        if (layout_changed)
        {
            LLCleanIngest::instance().noteHudLayoutChanged();
        }
    }

    const bool visible = LLVOAvatar::updateCharacter(agent);
    updateAutoHover();
    return visible;
}

// virtual
bool LLVOAvatarSelf::isValid() const
{
    return ((getRegion() != NULL) && !isDead());
}

// virtual
void LLVOAvatarSelf::idleUpdate(LLAgent &agent, const F64 &time)
{
    if (isAgentAvatarValid())
    {
        LLVOAvatar::idleUpdate(agent, time);
        idleUpdateTractorBeam();
    }
}

// virtual
LLJoint* LLVOAvatarSelf::getJoint(std::string_view name)
{
    std::lock_guard lock(mJointMapMutex);
    LLJoint* jointp = nullptr;
    jointp = LLVOAvatar::getJoint(name);
    if (!jointp && mScreenp)
    {
        jointp = mScreenp->findJoint(name);
        if (jointp)
        {
            mJointMap[std::string(name)] = jointp;
        }
    }
    if (jointp && jointp != mScreenp && jointp != mRoot)
    {
        llassert(LLVOAvatar::getJoint((S32)jointp->getJointNum())==jointp);
    }
    return jointp;
}


//virtual
void LLVOAvatarSelf::renderJoints()
{
    std::lock_guard lock(mJointMapMutex);
    LLVOAvatar::renderJoints();
}

// virtual
bool LLVOAvatarSelf::setVisualParamWeight(const LLVisualParam *which_param, F32 weight)
{
    if (!which_param)
    {
        return false;
    }
    LLViewerVisualParam *param = (LLViewerVisualParam*) LLCharacter::getVisualParam(which_param->getID());
    return setParamWeight(param,weight);
}

// virtual
bool LLVOAvatarSelf::setVisualParamWeight(const char* param_name, F32 weight)
{
    if (!param_name)
    {
        return false;
    }
    LLViewerVisualParam *param = (LLViewerVisualParam*) LLCharacter::getVisualParam(param_name);
    return setParamWeight(param,weight);
}

// virtual
bool LLVOAvatarSelf::setVisualParamWeight(S32 index, F32 weight)
{
    LLViewerVisualParam *param = (LLViewerVisualParam*) LLCharacter::getVisualParam(index);
    return setParamWeight(param,weight);
}

bool LLVOAvatarSelf::setParamWeight(const LLViewerVisualParam *param, F32 weight)
{
    if (!param)
    {
        return false;
    }

    if (param->getCrossWearable())
    {
        LLWearableType::EType type = (LLWearableType::EType)param->getWearableType();
        U32 size = gAgentWearables.getWearableCount(type);
        for (U32 count = 0; count < size; ++count)
        {
            LLViewerWearable *wearable = gAgentWearables.getViewerWearable(type,count);
            if (wearable)
            {
                wearable->setVisualParamWeight(param->getID(), weight);
            }
        }
    }

    return LLCharacter::setVisualParamWeight(param,weight);
}

/*virtual*/
void LLVOAvatarSelf::updateVisualParams()
{
    LLVOAvatar::updateVisualParams();
}

void LLVOAvatarSelf::writeWearablesToAvatar()
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_AVATAR;
    for (U32 type = 0; type < LLWearableType::WT_COUNT; type++)
    {
        LLWearable *wearable = gAgentWearables.getTopWearable((LLWearableType::EType)type);
        if (wearable)
        {
            wearable->writeToAvatar(this);
        }
    }

}

/*virtual*/
void LLVOAvatarSelf::idleUpdateAppearanceAnimation()
{
    // GATE (RenderSelfWearableWriteGate). LL animates + writes every top wearable's
    // visual params (and resolves each wearable TE's texture) into the avatar EVERY
    // frame -- ~0.17 ms (perf: writeWearablesToAvatar 1.15% of main-thread samples,
    // av_appearAnim 0.19 ms) for values that only move while the appearance morph
    // runs. Writers that change a wearable call writeToAvatar themselves (the param
    // sliders / hint steps, setWearableOutfit) or go through wearableUpdated (dirty
    // flag below). Kept every frame while morphing, after a wearable change, while the
    // appearance editor is up (customize camera), plus every 32 frames as a safety net.
    static LLCachedControl<bool> s_gate(gSavedSettings, "RenderSelfWearableWriteGate", true);
    const U32 frame = (U32)LLFrameTimer::getFrameCount();
    const bool write = !s_gate || mAppearanceAnimating || mWearablesWriteDirty
        || gAgentCamera.cameraCustomizeAvatar() || (U32)(frame - mWearablesWriteFrame) >= 32u;
    if (!write)
    {
        LLVOAvatar::idleUpdateAppearanceAnimation();   // no-op unless morphing
        return;
    }
    mWearablesWriteDirty = false;
    mWearablesWriteFrame = frame;

    // Animate all top-level wearable visual parameters
    gAgentWearables.animateAllWearableParams(calcMorphAmount());

    // Apply wearable visual params to avatar
    writeWearablesToAvatar();

    //allow avatar to process updates
    LLVOAvatar::idleUpdateAppearanceAnimation();

}

// virtual
void LLVOAvatarSelf::requestStopMotion(LLMotion* motion)
{
    // Only agent avatars should handle the stop motion notifications.

    // Notify agent that motion has stopped
    gAgent.requestStopMotion(motion);
}

// virtual
bool LLVOAvatarSelf::hasMotionFromSource(const LLUUID& source_id)
{
    AnimSourceIterator motion_it = mAnimationSources.find(source_id);
    return motion_it != mAnimationSources.end();
}

// virtual
void LLVOAvatarSelf::stopMotionFromSource(const LLUUID& source_id)
{
    for (AnimSourceIterator motion_it = mAnimationSources.find(source_id); motion_it != mAnimationSources.end(); )
    {
        gAgent.sendAnimationRequest(motion_it->second, ANIM_REQUEST_STOP);
        mAnimationSources.erase(motion_it);
        // Must find() after each erase() to deal with potential iterator invalidation
        // This also ensures that we don't go past the end of this source's animations
        // into those of another source.
        motion_it = mAnimationSources.find(source_id);
    }


    LLViewerObject* object = gObjectList.findObject(source_id);
    if (object)
    {
        object->setFlagsWithoutUpdate(FLAGS_ANIM_SOURCE, false);
    }
}

void LLVOAvatarSelf::setLocalTextureTE(U8 te, LLViewerTexture* image, U32 index)
{
    if (te >= TEX_NUM_INDICES)
    {
        llassert(0);
        return;
    }

    if (getTEImage(te)->getID() == image->getID())
    {
        return;
    }

    if (isIndexBakedTexture((ETextureIndex)te))
    {
        llassert(0);
        return;
    }

    setTEImage(te, image);
}

//virtual
void LLVOAvatarSelf::removeMissingBakedTextures()
{
    bool removed = false;
    for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
    {
        const S32 te = mBakedTextureDatas[i].mTextureIndex;
        const LLViewerTexture* tex = getTEImage(te);

        // Replace with default if we can't find the asset, assuming the
        // default is actually valid (which it should be unless something
        // is seriously wrong).
        if (!tex || tex->isMissingAsset())
        {
            LLViewerTexture *imagep = LLViewerTextureManager::getFetchedTexture(IMG_DEFAULT_AVATAR);
            if (imagep && imagep != tex)
            {
                setTEImage(te, imagep);
                removed = true;
            }
        }
    }

    if (removed)
    {
        for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
        {
            LLViewerTexLayerSet *layerset = getTexLayerSet(i);
            layerset->setUpdatesEnabled(true);
            invalidateComposite(layerset);
        }
        updateMeshTextures();
    }
}

void LLVOAvatarSelf::onSimulatorFeaturesReceived(const LLUUID& region_id)
{
    LL_INFOS("Avatar") << "simulator features received, setting hover based on region props" << LL_ENDL;
    setHoverIfRegionEnabled();
}

//virtual
void LLVOAvatarSelf::updateRegion(LLViewerRegion *regionp)
{
    // Save the global position
    LLVector3d global_pos_from_old_region = getPositionGlobal();

    // Change the region
    setRegion(regionp);

    if (regionp)
    {   // Set correct region-relative position from global coordinates
        setPositionGlobal(global_pos_from_old_region);

        // Diagnostic info
        //LLVector3d pos_from_new_region = getPositionGlobal();
        //LL_INFOS() << "pos_from_old_region is " << global_pos_from_old_region
        //  << " while pos_from_new_region is " << pos_from_new_region
        //  << LL_ENDL;

        // Update hover height, or schedule callback, based on whether
        // it's supported in this region.
        if (regionp->simulatorFeaturesReceived())
        {
            setHoverIfRegionEnabled();
        }
        else
        {
            regionp->setSimulatorFeaturesReceivedCallback(boost::bind(&LLVOAvatarSelf::onSimulatorFeaturesReceived,this,_1));
        }
    }

    if (!regionp || (regionp->getHandle() != mLastRegionHandle))
    {
        if (mLastRegionHandle != 0)
        {
            ++mRegionCrossingCount;
            F64Seconds delta(mRegionCrossingTimer.getElapsedTimeF32());
            record(LLStatViewer::REGION_CROSSING_TIME, delta);

            // Diagnostics
            LL_INFOS() << "Region crossing took " << (F32)(delta * 1000.0).value() << " ms " << LL_ENDL;
        }
        if (regionp)
        {
            mLastRegionHandle = regionp->getHandle();
        }
    }
    mRegionCrossingTimer.reset();
    LLViewerObject::updateRegion(regionp);
}

//--------------------------------------------------------------------
// draw tractor (selection) beam when editing objects
//--------------------------------------------------------------------
//virtual
void LLVOAvatarSelf::idleUpdateTractorBeam()
{
    // This is only done for yourself (maybe it should be in the agent?)
    if (!needsRenderBeam() || !isBuilt())
    {
        mBeam = NULL;
    }
    else if (!mBeam || mBeam->isDead())
    {
        // VEFFECT: Tractor Beam
        mBeam = (LLHUDEffectSpiral *)LLHUDManager::getInstance()->createViewerEffect(LLHUDObject::LL_HUD_EFFECT_BEAM);
        mBeam->setColor(LLColor4U(gAgent.getEffectColor()));
        mBeam->setSourceObject(this);
        mBeamTimer.reset();
    }

    if (!mBeam.isNull())
    {
        LLObjectSelectionHandle selection = LLSelectMgr::getInstance()->getSelection();

        if (gAgentCamera.mPointAt.notNull())
        {
            // get point from pointat effect
            mBeam->setPositionGlobal(gAgentCamera.mPointAt->getPointAtPosGlobal());
            mBeam->triggerLocal();
        }
        else if (selection->getFirstRootObject() &&
                selection->getSelectType() != SELECT_TYPE_HUD)
        {
            LLViewerObject* objectp = selection->getFirstRootObject();
            mBeam->setTargetObject(objectp);
        }
        else
        {
            mBeam->setTargetObject(NULL);
            LLTool *tool = LLToolMgr::getInstance()->getCurrentTool();
            if (tool->isEditing())
            {
                if (tool->getEditingObject())
                {
                    mBeam->setTargetObject(tool->getEditingObject());
                }
                else
                {
                    mBeam->setPositionGlobal(tool->getEditingPointGlobal());
                }
            }
            else
            {
                const LLPickInfo& pick = gViewerWindow->getLastPick();
                mBeam->setPositionGlobal(pick.mPosGlobal);
            }

        }
        if (mBeamTimer.getElapsedTimeF32() > 0.25f)
        {
            mBeam->setColor(LLColor4U(gAgent.getEffectColor()));
            mBeam->setNeedsSendToSim(true);
            mBeamTimer.reset();
        }
    }
}

//-----------------------------------------------------------------------------
// restoreMeshData()
//-----------------------------------------------------------------------------
// virtual
void LLVOAvatarSelf::restoreMeshData()
{
    //LL_INFOS() << "Restoring" << LL_ENDL;
    mMeshValid = true;
    updateJointLODs();

    // force mesh update as LOD might not have changed to trigger this
    gPipeline.markRebuild(mDrawable, LLDrawable::REBUILD_GEOMETRY);
}

//-----------------------------------------------------------------------------
// updatedWearable( LLWearableType::EType type )
// forces an update to any baked textures relevant to type.
// will force an upload of the resulting bake if the second parameter is true
//-----------------------------------------------------------------------------
void LLVOAvatarSelf::wearableUpdated(LLWearableType::EType type)
{
    mWearablesWriteDirty = true;   // idleUpdateAppearanceAnimation: write params next frame
    for (LLAvatarAppearanceDictionary::BakedTextures::const_iterator baked_iter = sAvatarDictionary->getBakedTextures().begin();
         baked_iter != sAvatarDictionary->getBakedTextures().end();
         ++baked_iter)
    {
        const LLAvatarAppearanceDictionary::BakedEntry *baked_dict = baked_iter->second;
        const LLAvatarAppearanceDefines::EBakedTextureIndex index = baked_iter->first;

        if (baked_dict)
        {
            for (LLAvatarAppearanceDefines::wearables_vec_t::const_iterator type_iter = baked_dict->mWearables.begin();
                type_iter != baked_dict->mWearables.end();
                 ++type_iter)
            {
                const LLWearableType::EType comp_type = *type_iter;
                if (comp_type == type)
                {
                    LLViewerTexLayerSet *layerset = getLayerSet(index);
                    if (layerset)
                    {
                        layerset->setUpdatesEnabled(true);
                        invalidateComposite(layerset);
                    }
                    break;
                }
            }
        }
    }
}

//-----------------------------------------------------------------------------
// isWearingAttachment()
//-----------------------------------------------------------------------------
bool LLVOAvatarSelf::isWearingAttachment(const LLUUID& inv_item_id) const
{
    // #356: O(1) lookup; same result as asking every attachment point for a non-dead
    // attached object with this item id.
    if (mWornAttachmentItemIdsGen != LLViewerJointAttachment::sItemStateGen)
    {
        mWornAttachmentItemIds.clear();
        for (const auto& kvp : mAttachmentPoints)
        {
            const LLViewerJointAttachment* attachment = kvp.second;
            for (const LLPointer<LLViewerObject>& attached_object : attachment->mAttachedObjects)
            {
                if (attached_object.notNull() && !attached_object->isDead())
                {
                    mWornAttachmentItemIds.insert(attached_object->getAttachmentItemID());
                }
            }
        }
        mWornAttachmentItemIdsGen = LLViewerJointAttachment::sItemStateGen;
    }
    return mWornAttachmentItemIds.count(gInventory.getLinkedItemID(inv_item_id)) != 0;
}

//-----------------------------------------------------------------------------
// getWornAttachment()
//-----------------------------------------------------------------------------
LLViewerObject* LLVOAvatarSelf::getWornAttachment(const LLUUID& inv_item_id)
{
    const LLUUID& base_inv_item_id = gInventory.getLinkedItemID(inv_item_id);
    for (attachment_map_t::const_iterator iter = mAttachmentPoints.begin();
         iter != mAttachmentPoints.end();
         ++iter)
    {
        LLViewerJointAttachment* attachment = iter->second;
        if (LLViewerObject *attached_object = attachment->getAttachedObject(base_inv_item_id))
        {
            return attached_object;
        }
    }
    return NULL;
}

// [RLVa:KB] - Checked: 2012-07-28 (RLVa-1.4.7)
boost::signals2::connection LLVOAvatarSelf::setAttachmentCallback(const attachment_signal_t::slot_type& cb)
{
    if (!mAttachmentSignal)
        mAttachmentSignal = new attachment_signal_t();
    return mAttachmentSignal->connect(cb);
}
// [/RLVa:KB]
// [RLVa:KB] - Checked: 2010-03-14 (RLVa-1.2.0a) | Modified: RLVa-1.2.0a
LLViewerJointAttachment* LLVOAvatarSelf::getWornAttachmentPoint(const LLUUID& idItem) const
{
    const LLUUID& idItemBase = gInventory.getLinkedItemID(idItem);
    for (attachment_map_t::const_iterator itAttachPt = mAttachmentPoints.begin(); itAttachPt != mAttachmentPoints.end(); ++itAttachPt)
    {
        LLViewerJointAttachment* pAttachPt = itAttachPt->second;
        if (pAttachPt->getAttachedObject(idItemBase))
            return pAttachPt;
    }
    return NULL;
}
// [/RLVa:KB]

bool LLVOAvatarSelf::getAttachedPointName(const LLUUID& inv_item_id, std::string& name) const
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_AVATAR;
    if (!gInventory.getItem(inv_item_id))
    {
        name = "ATTACHMENT_MISSING_ITEM";
        return false;
    }
    const LLUUID& base_inv_item_id = gInventory.getLinkedItemID(inv_item_id);
    if (!gInventory.getItem(base_inv_item_id))
    {
        name = "ATTACHMENT_MISSING_BASE_ITEM";
        return false;
    }
    for (attachment_map_t::const_iterator iter = mAttachmentPoints.begin();
         iter != mAttachmentPoints.end();
         ++iter)
    {
        const LLViewerJointAttachment* attachment = iter->second;
        if (attachment->getAttachedObject(base_inv_item_id))
        {
            name = attachment->getName();
            return true;
        }
    }

    name = "ATTACHMENT_NOT_ATTACHED";
    return false;
}

//virtual
const LLViewerJointAttachment *LLVOAvatarSelf::attachObject(LLViewerObject *viewer_object)
{
    const LLViewerJointAttachment *attachment = LLVOAvatar::attachObject(viewer_object);
    if (!attachment)
    {
        return 0;
    }

    // Then make sure the inventory is in sync with the avatar.

    // Should just be the last object added
    if (attachment->isObjectAttached(viewer_object))
    {
        updateLODRiggedAttachments();
        if (!attachment->getIsHUDAttachment())
        {
            requestAutoHoverRecalc();
        }

        // Client-only objects (e.g. local mesh previews) have no inventory item
        // and never participate in COF or RLV state. Do the rigged-render refresh
        // above for them, but skip the inventory sync and RLV/appearance
        // bookkeeping a real attachment would trigger.
        if (!viewer_object->isLocalOnly())
        {
            const LLUUID& attachment_id = viewer_object->getAttachmentItemID();
            LLAppearanceMgr::instance().registerAttachment(attachment_id);

// [RLVa:KB] - Checked: 2010-08-22 (RLVa-1.2.1a) | Modified: RLVa-1.2.1a
            // NOTE: RLVa event handlers should be invoked *after* LLVOAvatar::attachObject() calls LLViewerJointAttachment::addObject()
            if (mAttachmentSignal)
            {
                (*mAttachmentSignal)(viewer_object, attachment, ACTION_ATTACH);
            }
            if (rlv_handler_t::isEnabled())
            {
                RlvAttachmentLockWatchdog::instance().onAttach(viewer_object, attachment);
                gRlvHandler.onAttach(viewer_object, attachment);

                if ( (attachment->getIsHUDAttachment()) && (!gRlvAttachmentLocks.hasLockedHUD()) )
                    gRlvAttachmentLocks.updateLockedHUD();
            }
// [/RLVa:KB]
        }
    }

    return attachment;
}

//virtual
bool LLVOAvatarSelf::detachObject(LLViewerObject *viewer_object)
{
    const LLUUID attachment_id = viewer_object->getAttachmentItemID();
    // Client-only objects (e.g. local mesh previews) have no inventory item and
    // never participate in COF or RLV state -- skip that bookkeeping below.
    const bool is_local = viewer_object->isLocalOnly();

// [RLVa:KB] - Checked: 2010-03-05 (RLVa-1.2.0a) | Added: RLVa-1.2.0a
    // NOTE: RLVa event handlers should be invoked *before* LLVOAvatar::detachObject() calls LLViewerJointAttachment::removeObject()
    if (rlv_handler_t::isEnabled() && !is_local)
    {
        for (attachment_map_t::const_iterator itAttachPt = mAttachmentPoints.begin(); itAttachPt != mAttachmentPoints.end(); ++itAttachPt)
        {
            const LLViewerJointAttachment* pAttachPt = itAttachPt->second;
            if (pAttachPt->isObjectAttached(viewer_object))
            {
                RlvAttachmentLockWatchdog::instance().onDetach(viewer_object, pAttachPt);
                gRlvHandler.onDetach(viewer_object, pAttachPt);
            }
            if (mAttachmentSignal)
            {
                (*mAttachmentSignal)(viewer_object, pAttachPt, ACTION_DETACH);
            }
        }
    }
// [/RLVa:KB]

    if ( LLVOAvatar::detachObject(viewer_object) )
    {
        if (!viewer_object->isHUDAttachment())
        {
            requestAutoHoverRecalc();
        }
        // the simulator should automatically handle permission revocation

        stopMotionFromSource(attachment_id);
        LLFollowCamMgr::getInstance()->setCameraActive(viewer_object->getID(), false);

        LLViewerObject::const_child_list_t& child_list = viewer_object->getChildren();
        for (LLViewerObject::child_list_t::const_iterator iter = child_list.begin();
             iter != child_list.end();
             ++iter)
        {
            LLViewerObject* child_objectp = *iter;
            // the simulator should automatically handle
            // permissions revocation

            stopMotionFromSource(child_objectp->getID());
            LLFollowCamMgr::getInstance()->setCameraActive(child_objectp->getID(), false);
        }

        // Make sure the inventory is in sync with the avatar.

        // Update COF contents, don't trigger appearance update.
        if (is_local)
        {
            // No inventory item to unregister for a client-only preview.
        }
        else if (!isAgentAvatarValid())
        {
            LL_INFOS() << "removeItemLinks skipped, avatar is under destruction" << LL_ENDL;
        }
        else
        {
            LLAppearanceMgr::instance().unregisterAttachment(attachment_id);
        }

// [RLVa:KB] - Checked: 2010-08-22 (RLVa-1.2.1a) | Added: RLVa-1.2.1a
        if ( (rlv_handler_t::isEnabled()) && (viewer_object->isHUDAttachment()) && (gRlvAttachmentLocks.hasLockedHUD()) )
            gRlvAttachmentLocks.updateLockedHUD();
// [/RLVa:KB]

        return true;
    }
    return false;
}

bool LLVOAvatarSelf::hasAttachmentsInTrash()
{
    const LLUUID trash_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);

    for (attachment_map_t::const_iterator iter = mAttachmentPoints.begin(); iter != mAttachmentPoints.end(); ++iter)
    {
        LLViewerJointAttachment *attachment = iter->second;
        for (LLViewerJointAttachment::attachedobjs_vec_t::iterator attachment_iter = attachment->mAttachedObjects.begin();
             attachment_iter != attachment->mAttachedObjects.end();
             ++attachment_iter)
        {
            LLViewerObject *attached_object = attachment_iter->get();
            if (attached_object && gInventory.isObjectDescendentOf(attached_object->getAttachmentItemID(), trash_id))
            {
                return true;
            }
        }
    }
    return false;
}

// static
bool LLVOAvatarSelf::detachAttachmentIntoInventory(const LLUUID &item_id)
{
    // Slipstream: the #Slipstream Helper stays on while a pose feature needs it (#500).
    if (SLBridge::instanceExists() && SLBridge::instance().isProtectedItem(item_id))
    {
        SLBridge::instance().notifyProtected();
        return false;
    }
    LLInventoryItem* item = gInventory.getItem(item_id);
//  if (item)
// [RLVa:KB] - Checked: 2010-09-04 (RLVa-1.2.1c) | Added: RLVa-1.2.1c
    if ( (item) && ((!rlv_handler_t::isEnabled()) || (gRlvAttachmentLocks.canDetach(item))) )
// [/RLVa:KB]
    {
        gMessageSystem->newMessageFast(_PREHASH_DetachAttachmentIntoInv);
        gMessageSystem->nextBlockFast(_PREHASH_ObjectData);
        gMessageSystem->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
        gMessageSystem->addUUIDFast(_PREHASH_ItemID, item_id);
        gMessageSystem->sendReliable(gAgent.getRegionHost());

        // This object might have been selected, so let the selection manager know it's gone now
        LLViewerObject *found_obj = gObjectList.findObject(item_id);
        if (found_obj)
        {
            LLSelectMgr::getInstance()->remove(found_obj);
        }

        // Error checking in case this object was attached to an invalid point
        // In that case, just remove the item from COF preemptively since detach
        // will fail.
        if (isAgentAvatarValid())
        {
            const LLViewerObject *attached_obj = gAgentAvatarp->getWornAttachment(item_id);
            if (!attached_obj)
            {
                LLAppearanceMgr::instance().removeCOFItemLinks(item_id);
            }
        }
        return true;
    }
    return false;
}

U32 LLVOAvatarSelf::getNumWearables(LLAvatarAppearanceDefines::ETextureIndex i) const
{
    LLWearableType::EType type = sAvatarDictionary->getTEWearableType(i);
    return gAgentWearables.getWearableCount(type);
}

// virtual
void LLVOAvatarSelf::localTextureLoaded(bool success, LLViewerFetchedTexture *src_vi, LLImageRaw* src_raw, LLImageRaw* aux_src, S32 discard_level, bool final, void* userdata)
{

    const LLUUID& src_id = src_vi->getID();
    LLAvatarTexData *data = (LLAvatarTexData *)userdata;
    ETextureIndex index = data->mIndex;
    if (!isIndexLocalTexture(index)) return;

    LLLocalTextureObject *local_tex_obj = getLocalTextureObject(index, 0);

    // fix for EXT-268. Preventing using of NULL pointer
    if(NULL == local_tex_obj)
    {
        LL_WARNS("TAG") << "There is no Local Texture Object with index: " << index
            << ", final: " << final
            << LL_ENDL;
        return;
    }
    if (success)
    {
        if (!local_tex_obj->getBakedReady() &&
            local_tex_obj->getImage() != NULL &&
            (local_tex_obj->getID() == src_id) &&
            discard_level < local_tex_obj->getDiscard())
        {
            local_tex_obj->setDiscard(discard_level);
            requestLayerSetUpdate(index);
            if (isEditingAppearance())
            {
                LLVisualParamHint::requestHintUpdates();
            }
            updateMeshTextures();
        }
    }
    else if (final)
    {
        // Failed: asset is missing
        if (!local_tex_obj->getBakedReady() &&
            local_tex_obj->getImage() != NULL &&
            local_tex_obj->getImage()->getID() == src_id)
        {
            local_tex_obj->setDiscard(0);
            requestLayerSetUpdate(index);
            updateMeshTextures();
        }
    }
}

// virtual
bool LLVOAvatarSelf::getLocalTextureGL(ETextureIndex type, LLViewerTexture** tex_pp, U32 index) const
{
    *tex_pp = NULL;

    if (!isIndexLocalTexture(type)) return false;
    if (getLocalTextureID(type, index) == IMG_DEFAULT_AVATAR) return true;

    const LLLocalTextureObject *local_tex_obj = getLocalTextureObject(type, index);
    if (!local_tex_obj)
    {
        return false;
    }
    *tex_pp = dynamic_cast<LLViewerTexture*> (local_tex_obj->getImage());
    return true;
}

LLViewerFetchedTexture* LLVOAvatarSelf::getLocalTextureGL(LLAvatarAppearanceDefines::ETextureIndex type, U32 index) const
{
    if (!isIndexLocalTexture(type))
    {
        return NULL;
    }

    const LLLocalTextureObject *local_tex_obj = getLocalTextureObject(type, index);
    if (!local_tex_obj)
    {
        return NULL;
    }
    if (local_tex_obj->getID() == IMG_DEFAULT_AVATAR)
    {
        return LLViewerTextureManager::getFetchedTexture(IMG_DEFAULT_AVATAR);
    }
    return dynamic_cast<LLViewerFetchedTexture*> (local_tex_obj->getImage());
}

const LLUUID& LLVOAvatarSelf::getLocalTextureID(ETextureIndex type, U32 index) const
{
    if (!isIndexLocalTexture(type)) return IMG_DEFAULT_AVATAR;

    const LLLocalTextureObject *local_tex_obj = getLocalTextureObject(type, index);
    if (local_tex_obj && local_tex_obj->getImage() != NULL)
    {
        return local_tex_obj->getImage()->getID();
    }
    return IMG_DEFAULT_AVATAR;
}


//-----------------------------------------------------------------------------
// isLocalTextureDataAvailable()
// Returns true if at least the lowest quality discard level exists for every texture
// in the layerset.
//-----------------------------------------------------------------------------
bool LLVOAvatarSelf::isLocalTextureDataAvailable(const LLViewerTexLayerSet* layerset) const
{
    /* if (layerset == mBakedTextureDatas[BAKED_HEAD].mTexLayerSet)
       return getLocalDiscardLevel(TEX_HEAD_BODYPAINT) >= 0; */
    for (LLAvatarAppearanceDictionary::BakedTextures::const_iterator baked_iter = sAvatarDictionary->getBakedTextures().begin();
         baked_iter != sAvatarDictionary->getBakedTextures().end();
         ++baked_iter)
    {
        const EBakedTextureIndex baked_index = baked_iter->first;
        if (layerset == mBakedTextureDatas[baked_index].mTexLayerSet)
        {
            bool ret = true;
            const LLAvatarAppearanceDictionary::BakedEntry *baked_dict = baked_iter->second;
            for (texture_vec_t::const_iterator local_tex_iter = baked_dict->mLocalTextures.begin();
                 local_tex_iter != baked_dict->mLocalTextures.end();
                 ++local_tex_iter)
            {
                const ETextureIndex tex_index = *local_tex_iter;
                const LLWearableType::EType wearable_type = sAvatarDictionary->getTEWearableType(tex_index);
                const U32 wearable_count = gAgentWearables.getWearableCount(wearable_type);
                for (U32 wearable_index = 0; wearable_index < wearable_count; wearable_index++)
                {
                    bool tex_avail = (getLocalDiscardLevel(tex_index, wearable_index) >= 0);
                    ret &= tex_avail;
                }
            }
            return ret;
        }
    }
    llassert(0);
    return false;
}

//-----------------------------------------------------------------------------
// virtual
// isLocalTextureDataFinal()
// Returns true if the highest quality discard level exists for every texture
// in the layerset.
//-----------------------------------------------------------------------------
bool LLVOAvatarSelf::isLocalTextureDataFinal(const LLViewerTexLayerSet* layerset) const
{
    const U32 desired_tex_discard_level = gSavedSettings.getU32("TextureDiscardLevel");
    // const U32 desired_tex_discard_level = 0; // hack to not bake textures on lower discard levels.

    for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
    {
        if (layerset == mBakedTextureDatas[i].mTexLayerSet)
        {
            const LLAvatarAppearanceDictionary::BakedEntry *baked_dict = sAvatarDictionary->getBakedTexture((EBakedTextureIndex)i);
            for (texture_vec_t::const_iterator local_tex_iter = baked_dict->mLocalTextures.begin();
                 local_tex_iter != baked_dict->mLocalTextures.end();
                 ++local_tex_iter)
            {
                const ETextureIndex tex_index = *local_tex_iter;
                const LLWearableType::EType wearable_type = sAvatarDictionary->getTEWearableType(tex_index);
                const U32 wearable_count = gAgentWearables.getWearableCount(wearable_type);
                for (U32 wearable_index = 0; wearable_index < wearable_count; wearable_index++)
                {
                    S32 local_discard_level = getLocalDiscardLevel(*local_tex_iter, wearable_index);
                    if ((local_discard_level > (S32)(desired_tex_discard_level)) ||
                        (local_discard_level < 0 ))
                    {
                        return false;
                    }
                }
            }
            return true;
        }
    }
    llassert(0);
    return false;
}


bool LLVOAvatarSelf::isAllLocalTextureDataFinal() const
{
    const U32 desired_tex_discard_level = gSavedSettings.getU32("TextureDiscardLevel");
    // const U32 desired_tex_discard_level = 0; // hack to not bake textures on lower discard levels

    for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
    {
        const LLAvatarAppearanceDictionary::BakedEntry *baked_dict = sAvatarDictionary->getBakedTexture((EBakedTextureIndex)i);
        for (texture_vec_t::const_iterator local_tex_iter = baked_dict->mLocalTextures.begin();
             local_tex_iter != baked_dict->mLocalTextures.end();
             ++local_tex_iter)
        {
            const ETextureIndex tex_index = *local_tex_iter;
            const LLWearableType::EType wearable_type = sAvatarDictionary->getTEWearableType(tex_index);
            const U32 wearable_count = gAgentWearables.getWearableCount(wearable_type);
            for (U32 wearable_index = 0; wearable_index < wearable_count; wearable_index++)
            {
                S32 local_discard_level = getLocalDiscardLevel(*local_tex_iter, wearable_index);
                if ((local_discard_level > (S32)(desired_tex_discard_level)) ||
                    (local_discard_level < 0 ))
                {
                    return false;
                }
            }
        }
    }
    return true;
}

bool LLVOAvatarSelf::isTextureDefined(LLAvatarAppearanceDefines::ETextureIndex type, U32 index) const
{
    LLUUID id;
    bool isDefined = true;
    if (isIndexLocalTexture(type))
    {
        const LLWearableType::EType wearable_type = sAvatarDictionary->getTEWearableType(type);
        const U32 wearable_count = gAgentWearables.getWearableCount(wearable_type);
        if (index >= wearable_count)
        {
            // invalid index passed in. check all textures of a given type
            for (U32 wearable_index = 0; wearable_index < wearable_count; wearable_index++)
            {
                id = getLocalTextureID(type, wearable_index);
                isDefined &= (id != IMG_DEFAULT_AVATAR && id != IMG_DEFAULT);
            }
        }
        else
        {
            id = getLocalTextureID(type, index);
            isDefined &= (id != IMG_DEFAULT_AVATAR && id != IMG_DEFAULT);
        }
    }
    else
    {
        id = getTEImage(type)->getID();
        isDefined &= (id != IMG_DEFAULT_AVATAR && id != IMG_DEFAULT);
    }

    return isDefined;
}

//virtual
bool LLVOAvatarSelf::isTextureVisible(LLAvatarAppearanceDefines::ETextureIndex type, U32 index) const
{
    if (isIndexBakedTexture(type))
    {
        return LLVOAvatar::isTextureVisible(type, (U32)0);
    }

    LLUUID tex_id = getLocalTextureID(type,index);
    return (tex_id != IMG_INVISIBLE)
            || (LLPipeline::sShowDebugAlpha);
}

//virtual
bool LLVOAvatarSelf::isTextureVisible(LLAvatarAppearanceDefines::ETextureIndex type, LLViewerWearable *wearable) const
{
    if (isIndexBakedTexture(type))
    {
        return LLVOAvatar::isTextureVisible(type);
    }

    U32 index;
    if (gAgentWearables.getWearableIndex(wearable,index))
    {
        return isTextureVisible(type,index);
    }
    else
    {
        LL_WARNS() << "Wearable not found" << LL_ENDL;
        return false;
    }
}

bool LLVOAvatarSelf::areTexturesCurrent() const
{
    return gAgentWearables.areWearablesLoaded();
}

void LLVOAvatarSelf::invalidateComposite( LLTexLayerSet* layerset)
{
    LLViewerTexLayerSet *layer_set = dynamic_cast<LLViewerTexLayerSet*>(layerset);
    if( !layer_set || !layer_set->getUpdatesEnabled() )
    {
        return;
    }
    // LL_INFOS() << "LLVOAvatar::invalidComposite() " << layerset->getBodyRegionName() << LL_ENDL;

    layer_set->requestUpdate();
    layer_set->invalidateMorphMasks();
}

void LLVOAvatarSelf::invalidateAll()
{
    for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
    {
        LLViewerTexLayerSet *layerset = getTexLayerSet(i);
        invalidateComposite(layerset);
    }
    //mDebugSelfLoadTimer.reset();
}

//-----------------------------------------------------------------------------
// setCompositeUpdatesEnabled()
//-----------------------------------------------------------------------------
void LLVOAvatarSelf::setCompositeUpdatesEnabled( bool b )
{
    for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
    {
        setCompositeUpdatesEnabled(i, b);
    }
}

void LLVOAvatarSelf::setCompositeUpdatesEnabled(U32 index, bool b)
{
    LLViewerTexLayerSet *layerset = getTexLayerSet(index);
    if (layerset )
    {
        layerset->setUpdatesEnabled( b );
    }
}

bool LLVOAvatarSelf::isCompositeUpdateEnabled(U32 index)
{
    LLViewerTexLayerSet *layerset = getTexLayerSet(index);
    if (layerset)
    {
        return layerset->getUpdatesEnabled();
    }
    return false;
}

void LLVOAvatarSelf::setupComposites()
{
    for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
    {
        ETextureIndex tex_index = mBakedTextureDatas[i].mTextureIndex;
        bool layer_baked = isTextureDefined(tex_index, gAgentWearables.getWearableCount(tex_index));
        LLViewerTexLayerSet *layerset = getTexLayerSet(i);
        if (layerset)
        {
            layerset->setUpdatesEnabled(!layer_baked);
        }
    }
}

void LLVOAvatarSelf::updateComposites()
{
    for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
    {
        LLViewerTexLayerSet *layerset = getTexLayerSet(i);
        if (layerset
            && ((i != BAKED_SKIRT) || isWearingWearableType(LLWearableType::WT_SKIRT)))
        {
            layerset->updateComposite();
        }
    }
}

// virtual
S32 LLVOAvatarSelf::getLocalDiscardLevel(ETextureIndex type, U32 wearable_index) const
{
    if (!isIndexLocalTexture(type)) return false;

    const LLLocalTextureObject *local_tex_obj = getLocalTextureObject(type, wearable_index);
    if (local_tex_obj)
    {
        const LLViewerFetchedTexture* image = dynamic_cast<LLViewerFetchedTexture*>( local_tex_obj->getImage() );
        if (type >= 0
            && local_tex_obj->getID() != IMG_DEFAULT_AVATAR
            && !image->isMissingAsset())
        {
            // #707: while compositing locally, a texture whose decoded copy was dropped is
            // not loaded for the composite (it draws through the VK UI, which has no image
            // of it): re-source it and report "not yet", so the layer set waits and renders
            // once the decode lands instead of compositing white.
            const LLTextureData* td = image->getTextureData();
            if (td && td->isVKCpuDropped() && !td->getVKCpuData() && isUsingLocalAppearance())
            {
                const_cast<LLViewerFetchedTexture*>(image)->vkRequestCpuCopy(llmax(image->getDiscardLevel(), 0));
                return -1;
            }
            return image->getDiscardLevel();
        }
        else
        {
            // We don't care about this (no image associated with the layer) treat as fully loaded.
            return 0;
        }
    }
    return 0;
}

// virtual
// Counts the memory footprint of local textures.
void LLVOAvatarSelf::getLocalTextureByteCount(S32* gl_bytes) const
{
    // No GPU copy is held per texture (the renderer owns its images).
    *gl_bytes = 0;
}

// virtual
void LLVOAvatarSelf::setLocalTexture(ETextureIndex type, LLViewerTexture* src_tex, bool baked_version_ready, U32 index)
{
    if (!isIndexLocalTexture(type)) return;

    LLViewerFetchedTexture* tex = LLViewerTextureManager::staticCastToFetchedTexture(src_tex, true) ;
    if(!tex)
    {
        return ;
    }

    S32 desired_discard = isSelf() ? 0 : 2;
    LLLocalTextureObject *local_tex_obj = getLocalTextureObject(type,index);
    if (!local_tex_obj)
    {
        if (type >= TEX_NUM_INDICES)
        {
            LL_ERRS() << "Tried to set local texture with invalid type: (" << (U32) type << ", " << index << ")" << LL_ENDL;
            return;
        }
        LLWearableType::EType wearable_type = sAvatarDictionary->getTEWearableType(type);
        if (!gAgentWearables.getViewerWearable(wearable_type,index))
        {
            // no wearable is loaded, cannot set the texture.
            return;
        }
        gAgentWearables.addLocalTextureObject(wearable_type,type,index);
        local_tex_obj = getLocalTextureObject(type,index);
        if (!local_tex_obj)
        {
            LL_ERRS() << "Unable to create LocalTextureObject for wearable type & index: (" << (U32) wearable_type << ", " << index << ")" << LL_ENDL;
            return;
        }

        LLViewerTexLayerSet *layer_set = getLayerSet(type);
        if (layer_set)
        {
            layer_set->cloneTemplates(local_tex_obj, type, gAgentWearables.getViewerWearable(wearable_type,index));
        }

    }
    if (!baked_version_ready)
    {
        if (tex != local_tex_obj->getImage() || local_tex_obj->getBakedReady())
        {
            local_tex_obj->setDiscard(MAX_DISCARD_LEVEL+1);
        }
        if (tex->getID() != IMG_DEFAULT_AVATAR)
        {
            if (local_tex_obj->getDiscard() > desired_discard)
            {
                S32 tex_discard = tex->getDiscardLevel();
                if (tex_discard >= 0 && tex_discard <= desired_discard)
                {
                    local_tex_obj->setDiscard(tex_discard);
                    if (isSelf())
                    {
                        requestLayerSetUpdate(type);
                        if (isEditingAppearance())
                        {
                            LLVisualParamHint::requestHintUpdates();
                        }
                    }
                }
                else
                {
                    tex->setLoadedCallback(onLocalTextureLoaded, desired_discard, true, false, new LLAvatarTexData(getID(), type), NULL);
                }
            }
            tex->setMinDiscardLevel(desired_discard);
        }
    }
    local_tex_obj->setImage(tex);
    local_tex_obj->setID(tex->getID());
    setBakedReady(type,baked_version_ready,index);
}

//virtual
void LLVOAvatarSelf::setBakedReady(LLAvatarAppearanceDefines::ETextureIndex type, bool baked_version_exists, U32 index)
{
    if (!isIndexLocalTexture(type)) return;
    LLLocalTextureObject *local_tex_obj = getLocalTextureObject(type,index);
    if (local_tex_obj)
    {
        local_tex_obj->setBakedReady( baked_version_exists );
    }
}


// virtual
void LLVOAvatarSelf::dumpLocalTextures() const
{
    LL_INFOS() << "Local Textures:" << LL_ENDL;

    /* ETextureIndex baked_equiv[] = {
       TEX_UPPER_BAKED,
       if (isTextureDefined(baked_equiv[i])) */
    for (LLAvatarAppearanceDictionary::Textures::const_iterator iter = sAvatarDictionary->getTextures().begin();
         iter != sAvatarDictionary->getTextures().end();
         ++iter)
    {
        const LLAvatarAppearanceDictionary::TextureEntry *texture_dict = iter->second;
        if (!texture_dict->mIsLocalTexture || !texture_dict->mIsUsedByBakedTexture)
            continue;

        const EBakedTextureIndex baked_index = texture_dict->mBakedTextureIndex;
        const ETextureIndex baked_equiv = sAvatarDictionary->getBakedTexture(baked_index)->mTextureIndex;

        const std::string &name = texture_dict->mName;
        const LLLocalTextureObject *local_tex_obj = getLocalTextureObject(iter->first, 0);
        // index is baked texture - index is not relevant. putting in 0 as placeholder
        if (isTextureDefined(baked_equiv, 0))
        {
#if LL_RELEASE_FOR_DOWNLOAD
            // End users don't get to trivially see avatar texture IDs, makes textures
            // easier to steal. JC
            LL_INFOS() << "LocTex " << name << ": Baked " << LL_ENDL;
#else
            LL_INFOS() << "LocTex " << name << ": Baked " << getTEImage(baked_equiv)->getID() << LL_ENDL;
#endif
        }
        else if (local_tex_obj && local_tex_obj->getImage() != NULL)
        {
            if (local_tex_obj->getImage()->getID() == IMG_DEFAULT_AVATAR)
            {
                LL_INFOS() << "LocTex " << name << ": None" << LL_ENDL;
            }
            else
            {
                LLViewerFetchedTexture* image = dynamic_cast<LLViewerFetchedTexture*>( local_tex_obj->getImage() );

                LL_INFOS() << "LocTex " << name << ": "
                        << "Discard " << image->getDiscardLevel() << ", "
                        << "(" << image->getWidth() << ", " << image->getHeight() << ") "
#if !LL_RELEASE_FOR_DOWNLOAD
                    // End users don't get to trivially see avatar texture IDs,
                    // makes textures easier to steal
                        << image->getID() << " "
#endif
                        << "Priority: " << image->getMaxVirtualSize()
                        << LL_ENDL;
            }
        }
        else
        {
            LL_INFOS() << "LocTex " << name << ": No LLViewerTexture" << LL_ENDL;
        }
    }
}

//-----------------------------------------------------------------------------
// static
// onLocalTextureLoaded()
//-----------------------------------------------------------------------------

void LLVOAvatarSelf::onLocalTextureLoaded(bool success, LLViewerFetchedTexture *src_vi, LLImageRaw* src_raw, LLImageRaw* aux_src, S32 discard_level, bool final, void* userdata)
{
    LLAvatarTexData *data = (LLAvatarTexData *)userdata;
    LLVOAvatarSelf *self = (LLVOAvatarSelf *)gObjectList.findObject(data->mAvatarID);
    if (self)
    {
        // We should only be handling local textures for ourself
        self->localTextureLoaded(success, src_vi, src_raw, aux_src, discard_level, final, userdata);
    }
    // ensure data is cleaned up
    if (final || !success)
    {
        delete data;
    }
}

/*virtual*/ void LLVOAvatarSelf::setImage(const U8 te, LLViewerTexture *imagep, const U32 index)
{
    if (isIndexLocalTexture((ETextureIndex)te))
    {
        setLocalTexture((ETextureIndex)te, imagep, false ,index);
    }
    else
    {
        setTEImage(te,imagep);
    }
}

/*virtual*/ LLViewerTexture* LLVOAvatarSelf::getImage(const U8 te, const U32 index) const
{
    if (isIndexLocalTexture((ETextureIndex)te))
    {
        return getLocalTextureGL((ETextureIndex)te,index);
    }
    else
    {
        return getTEImage(te);
    }
}


// static
void LLVOAvatarSelf::dumpTotalLocalTextureByteCount()
{
    S32 gl_bytes = 0;
    gAgentAvatarp->getLocalTextureByteCount(&gl_bytes);
    LL_INFOS() << "Total Avatar LocTex GL:" << (gl_bytes/1024) << "KB" << LL_ENDL;
}

bool LLVOAvatarSelf::getHasMissingParts() const
{
    // Let people know why they're clouded without spamming them into oblivion.
    bool do_warn = false;
    static LLTimer time_since_notice;
    F32 update_freq = 30.0;
    if (time_since_notice.getElapsedTimeF32() > update_freq)
    {
        time_since_notice.reset();
        do_warn = true;
    }

    // do we have our body parts?
    S32 shape_count = gAgentWearables.getWearableCount(LLWearableType::WT_SHAPE);
    S32 hair_count = gAgentWearables.getWearableCount(LLWearableType::WT_HAIR);
    S32 eye_count = gAgentWearables.getWearableCount(LLWearableType::WT_EYES);
    S32 skin_count = gAgentWearables.getWearableCount(LLWearableType::WT_SKIN);
    if (!shape_count || !hair_count || !eye_count || !skin_count)
    {
        if (do_warn)
        {
            LL_INFOS() << "Self is clouded due to missing one or more required body parts: "
                    << (shape_count ? "" : "SHAPE ")
                    << (hair_count ? "" : "HAIR ")
                    << (eye_count ? "" : "EYES ")
                    << (skin_count ? "" : "SKIN ")
                    << LL_ENDL;
        }
        return true;
    }

    if (!isTextureDefined(TEX_HAIR, 0))
    {
        if (do_warn)
        {
            LL_INFOS() << "Self is clouded because of no hair texture" << LL_ENDL;
        }
        return true;
    }

    if (!mPreviousFullyLoaded)
    {
        if (!isLocalTextureDataAvailable(getLayerSet(BAKED_LOWER)) &&
            (!isTextureDefined(TEX_LOWER_BAKED, 0)))
        {
            if (do_warn)
            {
                LL_INFOS() << "Self is clouded because lower textures not baked" << LL_ENDL;
            }
            return true;
        }

        if (!isLocalTextureDataAvailable(getLayerSet(BAKED_UPPER)) &&
            (!isTextureDefined(TEX_UPPER_BAKED, 0)))
        {
            if (do_warn)
            {
                LL_INFOS() << "Self is clouded because upper textures not baked" << LL_ENDL;
            }
            return true;
        }

        for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
        {
            if (i == BAKED_SKIRT && !isWearingWearableType(LLWearableType::WT_SKIRT))
                continue;

            const BakedTextureData& texture_data = mBakedTextureDatas[i];
            if (!isTextureDefined(texture_data.mTextureIndex, 0))
                continue;

            // Check for the case that texture is defined but not sufficiently loaded to display anything.
            const LLViewerTexture* baked_img = getImage( texture_data.mTextureIndex, 0 );
            if (!baked_img || !baked_img->hasTextureData())
            {
                if (do_warn)
                {
                    LL_INFOS() << "Self is clouded because texture at index " << i
                            << " (texture index is " << texture_data.mTextureIndex << ") is not loaded" << LL_ENDL;
                }
                return true;
            }
        }

        LL_DEBUGS() << "Avatar de-clouded" << LL_ENDL;
    }
    return false;
}

/*static*/
void LLVOAvatarSelf::debugOnTimingLocalTexLoaded(bool success, LLViewerFetchedTexture *src_vi, LLImageRaw* src, LLImageRaw* aux_src, S32 discard_level, bool final, void* userdata)
{
    if (gAgentAvatarp.notNull())
    {
        gAgentAvatarp->debugTimingLocalTexLoaded(success, src_vi, src, aux_src, discard_level, final, userdata);
    }
}

void LLVOAvatarSelf::debugTimingLocalTexLoaded(bool success, LLViewerFetchedTexture *src_vi, LLImageRaw* src, LLImageRaw* aux_src, S32 discard_level, bool final, void* userdata)
{
    LLAvatarTexData *data = (LLAvatarTexData *)userdata;
    if (!data)
    {
        return;
    }

    ETextureIndex index = data->mIndex;

    if (index < 0 || index >= TEX_NUM_INDICES)
    {
        return;
    }

    if (discard_level >=0 && discard_level <= MAX_DISCARD_LEVEL) // ignore discard level -1, as it means we have no data.
    {
        mDebugTextureLoadTimes[(U32)index][(U32)discard_level] = mDebugSelfLoadTimer.getElapsedTimeF32();
    }
    if (final)
    {
        delete data;
    }
}

void LLVOAvatarSelf::debugBakedTextureUpload(EBakedTextureIndex index, bool finished)
{
    U32 done = 0;
    if (finished)
    {
        done = 1;
    }
    mDebugBakedTextureTimes[index][done] = mDebugSelfLoadTimer.getElapsedTimeF32();
}

const std::string LLVOAvatarSelf::verboseDebugDumpLocalTextureDataInfo(const LLViewerTexLayerSet* layerset) const
{
    std::ostringstream outbuf;
    LLWearableType *wr_inst = LLWearableType::getInstance();
    for (LLAvatarAppearanceDictionary::BakedTextures::const_iterator baked_iter =
             sAvatarDictionary->getBakedTextures().begin();
         baked_iter != sAvatarDictionary->getBakedTextures().end();
         ++baked_iter)
    {
        const EBakedTextureIndex baked_index = baked_iter->first;
        if (layerset == mBakedTextureDatas[baked_index].mTexLayerSet)
        {
            outbuf << "baked_index: " << baked_index << "\n";
            const LLAvatarAppearanceDictionary::BakedEntry *baked_dict = baked_iter->second;
            for (texture_vec_t::const_iterator local_tex_iter = baked_dict->mLocalTextures.begin();
                 local_tex_iter != baked_dict->mLocalTextures.end();
                 ++local_tex_iter)
            {
                const ETextureIndex tex_index = *local_tex_iter;
                const std::string tex_name = sAvatarDictionary->getTexture(tex_index)->mName;
                outbuf << "  tex_index " << (S32) tex_index << " name " << tex_name << "\n";
                const LLWearableType::EType wearable_type = sAvatarDictionary->getTEWearableType(tex_index);
                const U32 wearable_count = gAgentWearables.getWearableCount(wearable_type);
                if (wearable_count > 0)
                {
                    for (U32 wearable_index = 0; wearable_index < wearable_count; wearable_index++)
                    {
                        outbuf << "    " << wr_inst->getTypeName(wearable_type) << " " << wearable_index << ":";
                        const LLLocalTextureObject *local_tex_obj = getLocalTextureObject(tex_index, wearable_index);
                        if (local_tex_obj)
                        {
                            LLViewerFetchedTexture* image = dynamic_cast<LLViewerFetchedTexture*>( local_tex_obj->getImage() );
                            if (tex_index >= 0
                                && local_tex_obj->getID() != IMG_DEFAULT_AVATAR
                                && !image->isMissingAsset())
                            {
                                outbuf << " id: " << image->getID()
                                       << " refs: " << image->getNumRefs()
                                       << " glocdisc: " << getLocalDiscardLevel(tex_index, wearable_index)
                                       << " discard: " << image->getDiscardLevel()
                                       << " desired: " << image->getDesiredDiscardLevel()
                                       << " vsize: " << image->getMaxVirtualSize()
                                       << " ts: " << image->getTextureState()
                                       << " bl: " << image->getBoostLevel()
                                       << " fl: " << image->isFullyLoaded() // this is not an accessor for mFullyLoaded - see comment there.
                                       << " cl: " << (image->isFullyLoaded() && image->getDiscardLevel()==0) // "completely loaded"
                                       << " mvs: " << image->getMaxVirtualSize()
                                       << " mvsc: " << image->getMaxVirtualSizeResetCounter();
                            }
                        }
                        outbuf << "\n";
                    }
                }
            }
            break;
        }
    }
    return outbuf.str();
}

void LLVOAvatarSelf::dumpAllTextures() const
{
    std::string vd_text = "Local textures per baked index and wearable:\n";
    for (LLAvatarAppearanceDefines::LLAvatarAppearanceDictionary::BakedTextures::const_iterator baked_iter = sAvatarDictionary->getBakedTextures().begin();
         baked_iter != sAvatarDictionary->getBakedTextures().end();
         ++baked_iter)
    {
        const LLAvatarAppearanceDefines::EBakedTextureIndex baked_index = baked_iter->first;
        const LLViewerTexLayerSet *layerset = debugGetLayerSet(baked_index);
        if (!layerset) continue;
        const LLViewerTexLayerSetBuffer *layerset_buffer = layerset->getViewerComposite();
        if (!layerset_buffer) continue;
        vd_text += verboseDebugDumpLocalTextureDataInfo(layerset);
    }
    LL_DEBUGS("Avatar") << vd_text << LL_ENDL;
}

const std::string LLVOAvatarSelf::debugDumpLocalTextureDataInfo(const LLViewerTexLayerSet* layerset) const
{
    std::string text="";
    LLWearableType *wr_inst = LLWearableType::getInstance();

    text = llformat("[Final:%d Avail:%d] ",isLocalTextureDataFinal(layerset), isLocalTextureDataAvailable(layerset));

    /* if (layerset == mBakedTextureDatas[BAKED_HEAD].mTexLayerSet)
       return getLocalDiscardLevel(TEX_HEAD_BODYPAINT) >= 0; */
    for (LLAvatarAppearanceDictionary::BakedTextures::const_iterator baked_iter = sAvatarDictionary->getBakedTextures().begin();
         baked_iter != sAvatarDictionary->getBakedTextures().end();
         ++baked_iter)
    {
        const EBakedTextureIndex baked_index = baked_iter->first;
        if (layerset == mBakedTextureDatas[baked_index].mTexLayerSet)
        {
            const LLAvatarAppearanceDictionary::BakedEntry *baked_dict = baked_iter->second;
            text += llformat("%d-%s ( ",baked_index, baked_dict->mName.c_str());
            for (texture_vec_t::const_iterator local_tex_iter = baked_dict->mLocalTextures.begin();
                 local_tex_iter != baked_dict->mLocalTextures.end();
                 ++local_tex_iter)
            {
                const ETextureIndex tex_index = *local_tex_iter;
                const LLWearableType::EType wearable_type = sAvatarDictionary->getTEWearableType(tex_index);
                const U32 wearable_count = gAgentWearables.getWearableCount(wearable_type);
                if (wearable_count > 0)
                {
                    text += wr_inst->getTypeName(wearable_type) + ":";
                    for (U32 wearable_index = 0; wearable_index < wearable_count; wearable_index++)
                    {
                        const U32 discard_level = getLocalDiscardLevel(tex_index, wearable_index);
                        std::string discard_str = llformat("%d ",discard_level);
                        text += llformat("%d ",discard_level);
                    }
                }
            }
            text += ")";
            break;
        }
    }
    return text;
}

const std::string LLVOAvatarSelf::debugDumpAllLocalTextureDataInfo() const
{
    std::string text;
    const U32 override_tex_discard_level = gSavedSettings.getU32("TextureDiscardLevel");

    for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
    {
        const LLAvatarAppearanceDictionary::BakedEntry *baked_dict = sAvatarDictionary->getBakedTexture((EBakedTextureIndex)i);
        bool is_texture_final = true;
        for (texture_vec_t::const_iterator local_tex_iter = baked_dict->mLocalTextures.begin();
             local_tex_iter != baked_dict->mLocalTextures.end();
             ++local_tex_iter)
        {
            const ETextureIndex tex_index = *local_tex_iter;
            const LLWearableType::EType wearable_type = sAvatarDictionary->getTEWearableType(tex_index);
            const U32 wearable_count = gAgentWearables.getWearableCount(wearable_type);
            for (U32 wearable_index = 0; wearable_index < wearable_count; wearable_index++)
            {
                is_texture_final &= (getLocalDiscardLevel(*local_tex_iter, wearable_index) <= (S32)(override_tex_discard_level));
            }
        }
        text += llformat("%s:%d ",baked_dict->mName.c_str(),is_texture_final);
    }
    return text;
}

void LLVOAvatarSelf::appearanceChangeMetricsCoro(std::string url)
{
    LLCore::HttpRequest::policy_t httpPolicy(LLCore::HttpRequest::DEFAULT_POLICY_ID);
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t
        httpAdapter(new LLCoreHttpUtil::HttpCoroutineAdapter("appearanceChangeMetrics", httpPolicy));
    LLCore::HttpRequest::ptr_t httpRequest(new LLCore::HttpRequest);
    LLCore::HttpOptions::ptr_t httpOpts = LLCore::HttpOptions::ptr_t(new LLCore::HttpOptions);

    S32 currentSequence = mMetricSequence;
    if (S32_MAX == ++mMetricSequence)
        mMetricSequence = 0;

    LLSD msg;
    msg["message"] = "ViewerAppearanceChangeMetrics";
    msg["session_id"] = gAgentSessionID;
    msg["agent_id"] = gAgentID;
    msg["sequence"] = currentSequence;
    msg["initial"] = mInitialMetric;
    msg["break"] = false;
    msg["duration"] = mTimeSinceLastRezMessage.getElapsedTimeF32();

    // Status of our own rezzing.
    msg["rez_status"] = LLVOAvatar::rezStatusToString(getRezzedStatus());
    msg["first_decloud_time"] = getFirstDecloudTime();

    // Status of all nearby avs including ourself.
    msg["nearby"] = LLSD::emptyArray();
    std::vector<S32> rez_counts;
    F32 avg_time;
    S32 total_cloud_avatars;
    S32 waiting_for_meshes;
    S32 control_avatars;
    LLVOAvatar::getNearbyRezzedStats(rez_counts, avg_time, total_cloud_avatars, waiting_for_meshes, control_avatars);
    for (S32 rez_stat = 0; rez_stat < rez_counts.size(); ++rez_stat)
    {
        std::string rez_status_name = LLVOAvatar::rezStatusToString(rez_stat);
        msg["nearby"][rez_status_name] = rez_counts[rez_stat];
    }
    msg["nearby"]["waiting_for_meshes"] = waiting_for_meshes;
    msg["nearby"]["avg_decloud_time"] = avg_time;
    msg["nearby"]["cloud_total"] = total_cloud_avatars;
    msg["nearby"]["animeshes"] = control_avatars;

    //  std::vector<std::string> bucket_fields("timer_name","is_self","grid_x","grid_y","is_using_server_bake");
    std::vector<std::string> by_fields;
    by_fields.push_back("timer_name");
    by_fields.push_back("completed");
    by_fields.push_back("grid_x");
    by_fields.push_back("grid_y");
    by_fields.push_back("is_using_server_bakes");
    by_fields.push_back("is_self");
    by_fields.push_back("central_bake_version");
    LLSD summary = summarize_by_buckets(mPendingTimerRecords, by_fields, std::string("elapsed"));
    msg["timers"] = summary;

    mPendingTimerRecords.clear();

    LL_DEBUGS("Avatar") << avString() << "message: " << ll_pretty_print_sd(msg) << LL_ENDL;

    gPendingMetricsUploads++;

    LLSD result = httpAdapter->postAndSuspend(httpRequest, url, msg);

    LLSD httpResults = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
    LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(httpResults);

    gPendingMetricsUploads--;

    if (!status)
    {
        LL_WARNS("Avatar") << "Unable to upload statistics" << LL_ENDL;
        return;
    }
    else
    {
        LL_INFOS("Avatar") << "Statistics upload OK" << LL_ENDL;
        mInitialMetric = false;
    }
}

bool LLVOAvatarSelf::updateAvatarRezMetrics(bool force_send)
{
    const F32 AV_METRICS_INTERVAL_QA = 30.0;
    F32 send_period = 300.0;

    static LLCachedControl<bool> qa_mode_metrics(gSavedSettings,"QAModeMetrics");
    if (qa_mode_metrics)
    {
        send_period = AV_METRICS_INTERVAL_QA;
    }

    if (force_send || mTimeSinceLastRezMessage.getElapsedTimeF32() > send_period)
    {
        // Stats for completed phases have been getting logged as they
        // complete.  This will give us stats for any timers that
        // haven't finished as of the metric's being sent.

        if (force_send)
        {
            LLVOAvatar::logPendingPhasesAllAvatars();
        }
        sendViewerAppearanceChangeMetrics();
    }

    return false;
}

void LLVOAvatarSelf::addMetricsTimerRecord(const LLSD& record)
{
    mPendingTimerRecords.push_back(record);
}

bool operator<(const LLSD& a, const LLSD& b)
{
    std::ostringstream aout, bout;
    aout << LLSDNotationStreamer(a);
    bout << LLSDNotationStreamer(b);
    std::string astring = aout.str();
    std::string bstring = bout.str();

    return astring < bstring;

}

// Given a vector of LLSD records, return an LLSD array of bucketed stats for val_field.
LLSD summarize_by_buckets(std::vector<LLSD> in_records,
                          std::vector<std::string> by_fields,
                          std::string val_field)
{
    LLSD result = LLSD::emptyArray();
    std::map<LLSD,LLViewerStats::StatsAccumulator> accum;
    for (std::vector<LLSD>::iterator in_record_iter = in_records.begin();
         in_record_iter != in_records.end(); ++in_record_iter)
    {
        LLSD& record = *in_record_iter;
        LLSD key;
        for (std::vector<std::string>::iterator field_iter = by_fields.begin();
             field_iter != by_fields.end(); ++field_iter)
        {
            const std::string& field = *field_iter;
            key[field] = record[field];
        }
        LLViewerStats::StatsAccumulator& stats = accum[key];
        F32 value = (F32)record[val_field].asReal();
        stats.push(value);
    }
    for (std::map<LLSD,LLViewerStats::StatsAccumulator>::iterator accum_it = accum.begin();
         accum_it != accum.end(); ++accum_it)
    {
        LLSD out_record = accum_it->first;
        out_record["stats"] = accum_it->second.asLLSD();
        result.append(out_record);
    }
    return result;
}

void LLVOAvatarSelf::sendViewerAppearanceChangeMetrics()
{
    std::string caps_url;
    if (getRegion())
    {
        // runway - change here to activate.
        caps_url = getRegion()->getCapability("ViewerMetrics");
    }
    if (!caps_url.empty())
    {

        LLCoros::instance().launch("LLVOAvatarSelf::appearanceChangeMetricsCoro",
            boost::bind(&LLVOAvatarSelf::appearanceChangeMetricsCoro, this, caps_url));
        mTimeSinceLastRezMessage.reset();
    }
}

const LLUUID& LLVOAvatarSelf::grabBakedTexture(EBakedTextureIndex baked_index) const
{
    if (canGrabBakedTexture(baked_index))
    {
        ETextureIndex tex_index = sAvatarDictionary->bakedToLocalTextureIndex(baked_index);
        if (tex_index == TEX_NUM_INDICES)
        {
            return LLUUID::null;
        }
        return getTEImage( tex_index )->getID();
    }
    return LLUUID::null;
}

bool LLVOAvatarSelf::canGrabBakedTexture(EBakedTextureIndex baked_index) const
{
    ETextureIndex tex_index = sAvatarDictionary->bakedToLocalTextureIndex(baked_index);
    if (tex_index == TEX_NUM_INDICES)
    {
        return false;
    }
    // Check if the texture hasn't been baked yet.
    if (!isTextureDefined(tex_index, 0))
    {
        LL_DEBUGS() << "getTEImage( " << (U32) tex_index << " )->getID() == IMG_DEFAULT_AVATAR" << LL_ENDL;
        return false;
    }

    if (gAgent.isGodlikeWithoutAdminMenuFakery())
        return true;

    // Check permissions of textures that show up in the
    // baked texture.  We don't want people copying people's
    // work via baked textures.

    const LLAvatarAppearanceDictionary::BakedEntry *baked_dict = sAvatarDictionary->getBakedTexture(baked_index);
    for (texture_vec_t::const_iterator iter = baked_dict->mLocalTextures.begin();
         iter != baked_dict->mLocalTextures.end();
         ++iter)
    {
        const ETextureIndex t_index = (*iter);
        LLWearableType::EType wearable_type = sAvatarDictionary->getTEWearableType(t_index);
        U32 count = gAgentWearables.getWearableCount(wearable_type);
        LL_DEBUGS() << "Checking index " << (U32) t_index << " count: " << count << LL_ENDL;

        for (U32 wearable_index = 0; wearable_index < count; ++wearable_index)
        {
            LLViewerWearable *wearable = gAgentWearables.getViewerWearable(wearable_type, wearable_index);
            if (wearable)
            {
                const LLLocalTextureObject *texture = wearable->getLocalTextureObject((S32)t_index);
                const LLUUID& texture_id = texture->getID();
                if (texture_id != IMG_DEFAULT_AVATAR)
                {
                    // Search inventory for this texture.
                    LLViewerInventoryCategory::cat_array_t cats;
                    LLViewerInventoryItem::item_array_t items;
                    LLAssetIDMatches asset_id_matches(texture_id);
                    gInventory.collectDescendentsIf(LLUUID::null,
                                                    cats,
                                                    items,
                                                    LLInventoryModel::INCLUDE_TRASH,
                                                    asset_id_matches);

                    bool can_grab = false;
                    LL_DEBUGS() << "item count for asset " << texture_id << ": " << items.size() << LL_ENDL;
                    if (items.size())
                    {
                        // search for full permissions version
                        for (S32 i = 0; i < items.size(); i++)
                        {
                            LLViewerInventoryItem* itemp = items[i];
                                                if (itemp->getIsFullPerm())
                            {
                                can_grab = true;
                                break;
                            }
                        }
                    }
                    if (!can_grab) return false;
                }
            }
        }
    }

    return true;
}

void LLVOAvatarSelf::addLocalTextureStats( ETextureIndex type, LLViewerFetchedTexture* imagep,
                                           F32 texel_area_ratio, bool render_avatar, bool covered_by_baked)
{
    if (!isIndexLocalTexture(type)) return;

    // Sunshine - ignoring covered_by_baked will force local textures
    // to always load.  Fix for SH-4001 and many related issues.  Do
    // not restore this without some more targetted fix for the local
    // textures failing to load issue.
    //if (!covered_by_baked)
    {
        if (imagep->getID() != IMG_DEFAULT_AVATAR)
        {
            imagep->setNoDelete();
            if (imagep->getDiscardLevel() != 0)
            {
                F32 desired_pixels;
                desired_pixels = llmin(mPixelArea, (F32)getTexImageArea());

                imagep->setBoostLevel(getAvatarBoostLevel());
                imagep->resetTextureStats();
                imagep->setMaxVirtualSizeResetInterval(MAX_TEXTURE_VIRTUAL_SIZE_RESET_INTERVAL);
                imagep->addTextureStats( desired_pixels / texel_area_ratio );
                imagep->forceUpdateBindStats() ;
                if (imagep->getDiscardLevel() < 0)
                {
                    mHasGrey = true; // for statistics gathering
                }
            }
        }
        else
        {
            // texture asset is missing
            mHasGrey = true; // for statistics gathering
        }
    }
}

LLLocalTextureObject* LLVOAvatarSelf::getLocalTextureObject(LLAvatarAppearanceDefines::ETextureIndex i, U32 wearable_index) const
{
    LLWearableType::EType type = sAvatarDictionary->getTEWearableType(i);
    LLViewerWearable* wearable = gAgentWearables.getViewerWearable(type, wearable_index);
    if (wearable)
    {
        return wearable->getLocalTextureObject(i);
    }

    return NULL;
}

//-----------------------------------------------------------------------------
// getBakedTE()
// Used by the LayerSet.  (Layer sets don't in general know what textures depend on them.)
//-----------------------------------------------------------------------------
ETextureIndex LLVOAvatarSelf::getBakedTE( const LLViewerTexLayerSet* layerset ) const
{
    for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
    {
        if (layerset == mBakedTextureDatas[i].mTexLayerSet )
        {
            return mBakedTextureDatas[i].mTextureIndex;
        }
    }
    llassert(0);
    return TEX_HEAD_BAKED;
}

// FIXME: This is not called consistently. Something may be broken.
void LLVOAvatarSelf::outputRezDiagnostics() const
{
    if(!gSavedSettings.getBOOL("DebugAvatarLocalTexLoadedTime"))
    {
        return ;
    }

    const F32 final_time = mDebugSelfLoadTimer.getElapsedTimeF32();
    LL_DEBUGS("Avatar") << "REZTIME: Myself rez stats:" << LL_ENDL;
    LL_DEBUGS("Avatar") << "\t Time from avatar creation to load wearables: " << (S32)mDebugTimeWearablesLoaded << LL_ENDL;
    LL_DEBUGS("Avatar") << "\t Time from avatar creation to de-cloud: " << (S32)mDebugTimeAvatarVisible << LL_ENDL;
    LL_DEBUGS("Avatar") << "\t Time from avatar creation to de-cloud for others: " << (S32)final_time << LL_ENDL;
    LL_DEBUGS("Avatar") << "\t Load time for each texture: " << LL_ENDL;
    for (U32 i = 0; i < LLAvatarAppearanceDefines::TEX_NUM_INDICES; ++i)
    {
        std::stringstream out;
        out << "\t\t (" << i << ") ";
        U32 j=0;
        for (j=0; j <= MAX_DISCARD_LEVEL; j++)
        {
            out << "\t";
            S32 load_time = (S32)mDebugTextureLoadTimes[i][j];
            if (load_time == -1)
            {
                out << "*";
                if (j == 0)
                    break;
            }
            else
            {
                out << load_time;
            }
        }

        // Don't print out non-existent textures.
        if (j != 0)
        {
            LL_DEBUGS("Avatar") << out.str() << LL_ENDL;
        }
    }
    LL_DEBUGS("Avatar") << "\t Time points for each upload (start / finish)" << LL_ENDL;
    for (U32 i = 0; i < LLAvatarAppearanceDefines::BAKED_NUM_INDICES; ++i)
    {
        LL_DEBUGS("Avatar") << "\t\t (" << i << ") \t" << (S32)mDebugBakedTextureTimes[i][0] << " / " << (S32)mDebugBakedTextureTimes[i][1] << LL_ENDL;
    }

    for (LLAvatarAppearanceDefines::LLAvatarAppearanceDictionary::BakedTextures::const_iterator baked_iter = sAvatarDictionary->getBakedTextures().begin();
         baked_iter != sAvatarDictionary->getBakedTextures().end();
         ++baked_iter)
    {
        const LLAvatarAppearanceDefines::EBakedTextureIndex baked_index = baked_iter->first;
        const LLViewerTexLayerSet *layerset = debugGetLayerSet(baked_index);
        if (!layerset) continue;
        const LLViewerTexLayerSetBuffer *layerset_buffer = layerset->getViewerComposite();
        if (!layerset_buffer) continue;
        LL_DEBUGS("Avatar") << layerset_buffer->dumpTextureInfo() << LL_ENDL;
    }

    dumpAllTextures();
}

void LLVOAvatarSelf::outputRezTiming(const std::string& msg) const
{
    LL_DEBUGS("Avatar")
        << avString()
        << llformat("%s. Time from avatar creation: %.2f", msg.c_str(), mDebugSelfLoadTimer.getElapsedTimeF32())
        << LL_ENDL;
}

void LLVOAvatarSelf::reportAvatarRezTime() const
{
    // TODO: report mDebugSelfLoadTimer.getElapsedTimeF32() somehow.
}

// SUNSHINE CLEANUP - not clear we need any of this, may be sufficient to request server appearance in llviewermenu.cpp:handle_rebake_textures()
void LLVOAvatarSelf::forceBakeAllTextures(bool slam_for_debug)
{
    LL_INFOS() << "TAT: forced full rebake. " << LL_ENDL;

    for (U32 i = 0; i < mBakedTextureDatas.size(); i++)
    {
        ETextureIndex baked_index = mBakedTextureDatas[i].mTextureIndex;
        LLViewerTexLayerSet* layer_set = getLayerSet(baked_index);
        if (layer_set)
        {
            if (slam_for_debug)
            {
                layer_set->setUpdatesEnabled(true);
            }

            invalidateComposite(layer_set);
            add(LLStatViewer::TEX_REBAKES, 1);
        }
        else
        {
            LL_WARNS() << "TAT: NO LAYER SET FOR " << (S32)baked_index << LL_ENDL;
        }
    }

    // Don't know if this is needed
    updateMeshTextures();
}

//-----------------------------------------------------------------------------
// requestLayerSetUpdate()
//-----------------------------------------------------------------------------
void LLVOAvatarSelf::requestLayerSetUpdate(ETextureIndex index )
{
    /* switch(index)
        case LOCTEX_UPPER_BODYPAINT:
        case LOCTEX_UPPER_SHIRT:
            if( mUpperBodyLayerSet )
                mUpperBodyLayerSet->requestUpdate(); */
    const LLAvatarAppearanceDictionary::TextureEntry *texture_dict = sAvatarDictionary->getTexture(index);
    if (!texture_dict)
        return;
    if (!texture_dict->mIsLocalTexture || !texture_dict->mIsUsedByBakedTexture)
        return;
    const EBakedTextureIndex baked_index = texture_dict->mBakedTextureIndex;
    if (mBakedTextureDatas[baked_index].mTexLayerSet)
    {
        mBakedTextureDatas[baked_index].mTexLayerSet->requestUpdate();
    }
}

LLViewerTexLayerSet* LLVOAvatarSelf::getLayerSet(ETextureIndex index) const
{
       /* switch(index)
               case TEX_HEAD_BAKED:
               case TEX_HEAD_BODYPAINT:
                       return mHeadLayerSet; */
       const LLAvatarAppearanceDictionary::TextureEntry *texture_dict = sAvatarDictionary->getTexture(index);
       if (texture_dict && texture_dict->mIsUsedByBakedTexture)
       {
               const EBakedTextureIndex baked_index = texture_dict->mBakedTextureIndex;
               return getLayerSet(baked_index);
       }
       return NULL;
}

LLViewerTexLayerSet* LLVOAvatarSelf::getLayerSet(EBakedTextureIndex baked_index) const
{
       /* switch(index)
               case TEX_HEAD_BAKED:
               case TEX_HEAD_BODYPAINT:
                       return mHeadLayerSet; */
       if (baked_index >= 0 && baked_index < BAKED_NUM_INDICES)
       {
           return  getTexLayerSet(baked_index);
       }
       return NULL;
}




// static
void LLVOAvatarSelf::onCustomizeStart(bool disable_camera_switch)
{
    if (isAgentAvatarValid())
    {
        LLUIUsage::instance().logCommand("Avatar.CustomizeStart");
        if (!gAgentAvatarp->mEndCustomizeCallback.get())
        {
            gAgentAvatarp->mEndCustomizeCallback = new LLUpdateAppearanceOnDestroy;
        }

        gAgentAvatarp->mIsEditingAppearance = true;
        gAgentAvatarp->mUseLocalAppearance = true;

        if (gSavedSettings.getBOOL("AppearanceCameraMovement") && !disable_camera_switch)
        {
            gAgentCamera.changeCameraToCustomizeAvatar();
        }

        gAgentAvatarp->invalidateAll(); // mark all bakes as dirty, request updates
        gAgentAvatarp->updateMeshTextures(); // make sure correct textures are applied to the avatar mesh.
        gAgentAvatarp->updateTextures(); // call updateTextureStats
    }
}

// static
void LLVOAvatarSelf::onCustomizeEnd(bool disable_camera_switch)
{

    if (isAgentAvatarValid())
    {
        gAgentAvatarp->mIsEditingAppearance = false;
        gAgentAvatarp->invalidateAll();

        if (gSavedSettings.getBOOL("AppearanceCameraMovement") && !disable_camera_switch)
        {
            gAgentCamera.changeCameraToDefault();
            gAgentCamera.resetView();
        }

        // Dereferencing the previous callback will cause
        // updateAppearanceFromCOF to be called, whenever all refs
        // have resolved.
        gAgentAvatarp->mEndCustomizeCallback = NULL;
    }
}

// virtual
bool LLVOAvatarSelf::shouldRenderRigged() const
{
    return gAgent.needsRenderAvatar();
}

// HACK: this will null out the avatar's local texture IDs before the TE message is sent
//       to ensure local texture IDs are not sent to other clients in the area.
//       this is a short-term solution. The long term solution will be to not set the texture
//       IDs in the avatar object, and keep them only in the wearable.
//       This will involve further refactoring that is too risky for the initial release of 2.0.
bool LLVOAvatarSelf::sendAppearanceMessage(LLMessageSystem *mesgsys) const
{
    LLUUID texture_id[TEX_NUM_INDICES];
    // pack away current TEs to make sure we don't send them out
    for (LLAvatarAppearanceDictionary::Textures::const_iterator iter = sAvatarDictionary->getTextures().begin();
         iter != sAvatarDictionary->getTextures().end();
         ++iter)
    {
        const ETextureIndex index = iter->first;
        const LLAvatarAppearanceDictionary::TextureEntry *texture_dict = iter->second;
        if (!texture_dict->mIsBakedTexture)
        {
            LLTextureEntry* entry = getTE((U8) index);
            texture_id[index] = entry->getID();
            entry->setID(IMG_DEFAULT_AVATAR);
        }
    }

    bool success = packTEMessage(mesgsys);

    // unpack TEs to make sure we don't re-trigger a bake
    for (LLAvatarAppearanceDictionary::Textures::const_iterator iter = sAvatarDictionary->getTextures().begin();
         iter != sAvatarDictionary->getTextures().end();
         ++iter)
    {
        const ETextureIndex index = iter->first;
        const LLAvatarAppearanceDictionary::TextureEntry *texture_dict = iter->second;
        if (!texture_dict->mIsBakedTexture)
        {
            LLTextureEntry* entry = getTE((U8) index);
            entry->setID(texture_id[index]);
        }
    }

    return success;
}

//------------------------------------------------------------------------
// sendHoverHeight()
//------------------------------------------------------------------------
void LLVOAvatarSelf::sendHoverHeight() const
{
    std::string url = gAgent.getRegionCapability("AgentPreferences");

    if (!url.empty())
    {
        LLSD update = LLSD::emptyMap();
        const LLVector3& hover_offset = getHoverOffset();
        update["hover_height"] = hover_offset[2];

        LL_DEBUGS("Avatar") << avString() << "sending hover height value " << hover_offset[2] << LL_ENDL;

        // *TODO: - this class doesn't really do anything, could just use a base
        // class responder if nothing else gets added.
        // (comment from removed Responder)
        LLCoreHttpUtil::HttpCoroutineAdapter::messageHttpPost(url, update,
            "Hover height sent to sim", "Hover height not sent to sim");
        mLastHoverOffsetSent = hover_offset;
    }
}

void LLVOAvatarSelf::setHoverOffset(const LLVector3& hover_offset, bool send_update)
{
    if (getHoverOffset() != hover_offset)
    {
        LL_INFOS("Avatar") << avString() << " setting hover due to change " << hover_offset[2] << LL_ENDL;
        LLVOAvatar::setHoverOffset(hover_offset, send_update);
    }
    if (send_update && (hover_offset != mLastHoverOffsetSent))
    {
        LL_INFOS("Avatar") << avString() << " sending hover due to change " << hover_offset[2] << LL_ENDL;
        sendHoverHeight();
    }
}

void LLVOAvatarSelf::requestAutoHoverRecalc()
{
    mAutoHoverDirty = true;
    mAutoHoverCalibrated = false;
    mAutoHoverLastEvalTime = 0.0;
}

void LLVOAvatarSelf::noteExternalHoverChange(F32 hover_z)
{
    if (mApplyingAutoHover)
    {
        return;
    }
    if (gSavedPerAccountSettings.getBOOL("AvatarAutoHoverDisableOnManual")
        && gSavedPerAccountSettings.getBOOL("AvatarAutoHoverHeight"))
    {
        gSavedPerAccountSettings.setBOOL("AvatarAutoHoverHeight", false);
    }
    mAutoHoverPendingSend = false;
    if (gSavedPerAccountSettings.getBOOL("AvatarAutoHoverDisableOnManual"))
    {
        mAutoHoverCalibrated = false;
    }
    if (!isSitting())
    {
        gSavedPerAccountSettings.setF32("AvatarAutoHoverStandingZ", llclamp(hover_z, MIN_HOVER_Z, MAX_HOVER_Z));
    }
}

bool LLVOAvatarSelf::resolveAutoHoverFloor(F32& out_floor_z, LLVector3& out_normal) const
{
    const F32 scale_z = getScale().mV[VZ];
    const F32 capsule_z = (scale_z >= 0.1f) ? scale_z : mBodySize.mV[VZ];
    if (capsule_z < 0.1f)
    {
        return false;
    }

    const LLVector3 pos_agent = getRenderPosition();
    const F32 capsule_bottom_z = pos_agent.mV[VZ] - 0.5f * capsule_z;
    // Havok holds the avatar collision capsule ~0.15 m above the physical contact surface
    // (0.10 m above mFootPlane, and mFootPlane itself sits +0.05 m above the surface;
    // see LLWorld::resolveStepHeightGlobal in llworld.cpp).
    F32 best_z = capsule_bottom_z - 0.15f;
    LLVector3 best_n = LLVector3::z_axis;
    bool have_surface = false;

    if (!mFootPlane.isExactlyClear() && mFootPlane.mV[VZ] > 0.5f)
    {
        const LLVector3 pos_reg = getPositionRegion();
        const F32 origin_z = getRegion() ? getRegion()->getOriginAgent().mV[VZ] : 0.0f;
        const F32 fp_z = origin_z
            + (mFootPlane.mV[VW] - pos_reg.mV[VX] * mFootPlane.mV[VX] - pos_reg.mV[VY] * mFootPlane.mV[VY]) / mFootPlane.mV[VZ]
            - 0.05f;
        if (std::isfinite(fp_z) && fp_z <= capsule_bottom_z + 0.15f && fp_z >= capsule_bottom_z - 0.45f)
        {
            best_z = fp_z;
            best_n.setVec(mFootPlane.mV[VX], mFootPlane.mV[VY], mFootPlane.mV[VZ]);
            best_n.normalize();
            have_surface = true;
        }
    }

    if (LLViewerRegion* region = getRegion())
    {
        const LLVector3 pos_reg = getPositionRegion();
        const F32 land_z = region->getOriginAgent().mV[VZ] + region->getLand().resolveHeightRegion(pos_reg);
        if (std::isfinite(land_z) && land_z <= capsule_bottom_z + 0.15f && land_z >= capsule_bottom_z - 0.45f)
        {
            if (!have_surface || land_z > best_z)
            {
                best_z = land_z;
                best_n = region->getLand().resolveNormalGlobal(getPositionGlobal());
                have_surface = true;
            }
        }
    }

    out_floor_z = best_z;
    out_normal = best_n;
    return std::isfinite(out_floor_z);
}

bool LLVOAvatarSelf::computeLowestFootSoleZ(F32& out_sole_z, bool& out_used_opaque)
{
    // Skeletal foot/ankle/toe/hind-foot bones and fitted-mesh foot collision volumes.
    static const char* const kFootJointNames[] = {
        "mAnkleLeft", "mAnkleRight",
        "mFootLeft", "mFootRight",
        "mToeLeft", "mToeRight",
        "L_FOOT", "R_FOOT",
        "mHindLimb3Left", "mHindLimb3Right",
        "mHindLimb4Left", "mHindLimb4Right",
    };

    struct FootJointInfo
    {
        const LLJoint* joint = nullptr;
        S32 num = -1;
        LLMatrix4a world_mat;
    };

    FootJointInfo foot_joints[LL_ARRAY_SIZE(kFootJointNames)];
    U32 foot_joint_count = 0;
    bool foot_joint_mask[LL_CHARACTER_MAX_ANIMATED_JOINTS] = {};
    for (const char* joint_name : kFootJointNames)
    {
        LLJoint* jp = getJoint(joint_name);
        if (!jp)
        {
            continue;
        }
        const S32 jnum = jp->getJointNum();
        if (jnum < 0 || jnum >= LL_CHARACTER_MAX_ANIMATED_JOINTS)
        {
            continue;
        }
        FootJointInfo& info = foot_joints[foot_joint_count++];
        info.joint = jp;
        info.num = jnum;
        info.world_mat = jp->getWorldMatrix4a();
        foot_joint_mask[jnum] = true;
    }

    if (foot_joint_count == 0)
    {
        return false;
    }

    auto is_foot_joint = [&](const LLJoint* jp) -> bool
    {
        if (!jp)
        {
            return false;
        }
        for (U32 i = 0; i < foot_joint_count; ++i)
        {
            if (foot_joints[i].joint == jp)
            {
                return true;
            }
        }
        return false;
    };

    // Classify each face: skip hidden/invisible faces, and distinguish solid opaque faces
    // (boots/shoes/solid paws) from alpha-blended/masked faces (hidden alternate mesh-body
    // foot states and BoM alpha-masked legs/feet).
    enum class FaceVis { Hidden, Alpha, Opaque };
    auto classify_face = [](const LLVOVolume* vol, S32 face_idx) -> FaceVis
    {
        const LLTextureEntry* te = vol->getTE(face_idx);
        if (!te)
        {
            return FaceVis::Hidden;
        }
        const F32 alpha = te->getColor().mV[3];
        if (alpha < 0.05f)
        {
            return FaceVis::Hidden;
        }
        const LLUUID& tex_id = te->getID();
        if (tex_id == IMG_INVISIBLE || tex_id == IMG_TRANSPARENT)
        {
            return FaceVis::Hidden;
        }
        if (vol->getIsLight() && alpha < 0.25f)
        {
            return FaceVis::Hidden;
        }
        if (const LLGLTFMaterial* gm = te->getGLTFMaterial())
        {
            if (gm->mBaseColor.mV[3] < 0.05f)
            {
                return FaceVis::Hidden;
            }
            return (gm->mAlphaMode == LLGLTFMaterial::ALPHA_MODE_OPAQUE) ? FaceVis::Opaque : FaceVis::Alpha;
        }

        LLViewerTexture* tex = vol->getTEImage(face_idx);
        bool is_alpha = (LLPipeline::getPoolTypeFromTE(te, tex) == LLDrawPool::POOL_ALPHA) || (alpha < 0.999f);
        if (const LLMaterial* lm = te->getMaterialParams().get())
        {
            const U8 mode = lm->getDiffuseAlphaMode();
            if (mode == LLMaterial::DIFFUSE_ALPHA_MODE_BLEND || mode == LLMaterial::DIFFUSE_ALPHA_MODE_MASK)
            {
                is_alpha = true;
            }
            else if (mode == LLMaterial::DIFFUSE_ALPHA_MODE_NONE || mode == LLMaterial::DIFFUSE_ALPHA_MODE_EMISSIVE)
            {
                is_alpha = (alpha < 0.999f);
            }
        }
        return is_alpha ? FaceVis::Alpha : FaceVis::Opaque;
    };

    const F32 pelvis_z = mPelvisp ? mPelvisp->getWorldPosition().mV[VZ] : getRenderPosition().mV[VZ];
    if (!std::isfinite(pelvis_z) || fabsf(pelvis_z - getRenderPosition().mV[VZ]) > 2.5f)
    {
        return false;
    }
    const F32 z_min_valid = pelvis_z - llmax(mPelvisToFoot + 0.85f, 1.4f);
    const F32 z_max_valid = pelvis_z + 0.5f;

    F32 min_opaque_z = FLT_MAX;
    F32 min_any_z = FLT_MAX;
    bool found_opaque = false;
    bool found_any = false;
    std::string win_opaque_src;
    std::string win_any_src;
    bool win_opaque_exact = false;
    bool win_any_exact = false;

    auto record_z = [&](F32 z, FaceVis vis, bool exact_verts, const char* attach_name, S32 face_idx)
    {
        if (!std::isfinite(z) || z < z_min_valid || z > z_max_valid)
        {
            return;
        }
        if (!found_any || z < min_any_z)
        {
            min_any_z = z;
            found_any = true;
            win_any_exact = exact_verts;
            win_any_src = llformat("%s:f%d", attach_name ? attach_name : "?", face_idx);
        }
        if (vis == FaceVis::Opaque && (!found_opaque || z < min_opaque_z))
        {
            min_opaque_z = z;
            found_opaque = true;
            win_opaque_exact = exact_verts;
            win_opaque_src = llformat("%s:f%d", attach_name ? attach_name : "?", face_idx);
        }
    };

    auto scan_volume = [&](LLViewerObject* obj, bool rigid_foot_point, const char* attach_name)
    {
        if (!obj || obj->isDead() || obj->getPCode() != LL_PCODE_VOLUME)
        {
            return;
        }
        LLVOVolume* vol = static_cast<LLVOVolume*>(obj);
        LLVolume* volume = vol->getVolume();
        if (!volume)
        {
            return;
        }
        const S32 num_faces = volume->getNumVolumeFaces();
        if (num_faces <= 0)
        {
            return;
        }

        if (vol->isRiggedMesh())
        {
            const LLMeshSkinInfo* skin = vol->getSkinInfo();
            if (!skin)
            {
                return;
            }

            const U32 jcount = LLSkinningUtil::getMeshJointCount(skin);
            if (jcount == 0 || jcount > LL_MAX_JOINTS_PER_MESH_OBJECT)
            {
                return;
            }
            LLSkinningUtil::initJointNums(const_cast<LLMeshSkinInfo*>(skin), this);

            // Check skin->mJointNums directly (never released, even if vf.mJointRiggingInfoTab
            // was cleared by a prior rehydrate + release cycle).
            bool is_foot_skin_idx[LL_MAX_JOINTS_PER_MESH_OBJECT] = {};
            bool skin_has_foot = false;
            for (U32 k = 0; k < jcount; ++k)
            {
                const S32 jnum = skin->mJointNums[k];
                if (jnum >= 0 && jnum < LL_CHARACTER_MAX_ANIMATED_JOINTS && foot_joint_mask[jnum])
                {
                    is_foot_skin_idx[k] = true;
                    skin_has_foot = true;
                }
            }
            if (!skin_has_foot)
            {
                return;
            }

            // Identify visible faces that may touch foot joints.
            bool face_check[32];
            FaceVis face_vis[32];
            const S32 scan_faces = llmin(num_faces, (S32)LL_ARRAY_SIZE(face_check));
            bool any_foot_face = false;
            bool need_rehydrate = false;
            for (S32 f = 0; f < scan_faces; ++f)
            {
                face_check[f] = false;
                face_vis[f] = classify_face(vol, f);
                if (face_vis[f] == FaceVis::Hidden)
                {
                    continue;
                }
                LLVolumeFace& vf = volume->getVolumeFace(f);
                if (vf.mJointRiggingInfoTab.needsUpdate())
                {
                    LLSkinningUtil::updateRiggingInfo(skin, this, vf);
                }
                const S32 tab_sz = vf.mJointRiggingInfoTab.size();
                bool rigged_to_foot = false;
                if (tab_sz > 0)
                {
                    for (U32 j = 0; j < foot_joint_count; ++j)
                    {
                        const S32 jnum = foot_joints[j].num;
                        if (jnum < tab_sz && vf.mJointRiggingInfoTab[jnum].isRiggedTo())
                        {
                            rigged_to_foot = true;
                            break;
                        }
                    }
                }
                else
                {
                    // Rigging tab is empty (e.g. cleared by copyVolumeFaces before re-release);
                    // rehydrate and check vertices directly.
                    rigged_to_foot = true;
                }
                if (rigged_to_foot)
                {
                    face_check[f] = true;
                    any_foot_face = true;
                    if (vf.isGeometryReleased() || !vf.mPositions || !vf.mWeights)
                    {
                        need_rehydrate = true;
                    }
                }
            }

            if (!any_foot_face)
            {
                return;
            }

            if (need_rehydrate && gMeshRepo.rehydrateReleasedVolume(volume))
            {
                // LLVolume::copyVolumeFaces replaces mVolumeFaces with empty rigging tabs;
                // rebuild them immediately so the next release cycle preserves them.
                for (S32 f = 0; f < num_faces; ++f)
                {
                    LLVolumeFace& vf = volume->getVolumeFace(f);
                    if (vf.mJointRiggingInfoTab.needsUpdate())
                    {
                        LLSkinningUtil::updateRiggingInfo(skin, this, vf);
                    }
                }
            }

            // Evaluate exact skinned vertex Z (matches clean_skin_palette.comp / clean_preskin.comp)
            // instead of rotating joint AABBs, which inflate by 15-20 cm on pitched high-heel boots.
            bool palette_ready = false;
            F32 zcol[LL_MAX_JOINTS_PER_MESH_OBJECT][4];
            if (skin->mInvBindMatrix.size() >= jcount)
            {
                LLMatrix4a palette[LL_MAX_JOINTS_PER_MESH_OBJECT];
                LLSkinningUtil::initSkinningMatrixPalette(palette, (S32)jcount, skin, this);
                for (U32 k = 0; k < jcount; ++k)
                {
                    LLMatrix4a full_mat;
                    matMul(skin->mBindShapeMatrix, palette[k], full_mat);
                    const F32* fm = full_mat.getF32ptr();
                    zcol[k][0] = fm[2];
                    zcol[k][1] = fm[6];
                    zcol[k][2] = fm[10];
                    zcol[k][3] = fm[14];
                }
                palette_ready = true;
            }

            for (S32 f = 0; f < scan_faces; ++f)
            {
                if (!face_check[f])
                {
                    continue;
                }
                LLVolumeFace& vf = volume->getVolumeFace(f);
                if (palette_ready && vf.mNumVertices > 0 && vf.mPositions && vf.mWeights)
                {
                    F32 face_min_z = FLT_MAX;
                    bool face_hit = false;
                    const S32 nv = vf.mNumVertices;
                    const S32 max_ji = (S32)jcount - 1;
                    for (S32 v = 0; v < nv; ++v)
                    {
                        const F32* wf = vf.mWeights[v].getF32ptr();
                        S32 idx[4];
                        F32 w[4];
                        F32 wsum = 0.0f;
                        F32 foot_w = 0.0f;
                        for (U32 k = 0; k < 4; ++k)
                        {
                            const F32 raw = wf[k];
                            const F32 fl = floorf(raw);
                            const S32 ji = llclamp((S32)fl, (S32)0, max_ji);
                            const F32 jw = raw - fl;
                            idx[k] = ji;
                            w[k] = jw;
                            wsum += jw;
                            if (jw > 0.0f && is_foot_skin_idx[ji])
                            {
                                foot_w += jw;
                            }
                        }
                        if (wsum <= 0.0f)
                        {
                            w[0] = 1.0f;
                            w[1] = w[2] = w[3] = 0.0f;
                            wsum = 1.0f;
                            foot_w = is_foot_skin_idx[idx[0]] ? 1.0f : 0.0f;
                        }
                        if (foot_w < 0.1f * wsum)
                        {
                            continue;
                        }
                        const F32 inv_wsum = 1.0f / wsum;
                        const F32* p = vf.mPositions[v].getF32ptr();
                        const F32 px = p[0];
                        const F32 py = p[1];
                        const F32 pz = p[2];
                        F32 wz = 0.0f;
                        for (U32 k = 0; k < 4; ++k)
                        {
                            const F32 wk = w[k] * inv_wsum;
                            if (wk > 0.0f)
                            {
                                const F32* zr = zcol[idx[k]];
                                wz += wk * (px * zr[0] + py * zr[1] + pz * zr[2] + zr[3]);
                            }
                        }
                        if (std::isfinite(wz) && wz >= z_min_valid && wz <= z_max_valid)
                        {
                            face_min_z = llmin(face_min_z, wz);
                            face_hit = true;
                        }
                    }
                    if (face_hit)
                    {
                        record_z(face_min_z, face_vis[f], true, attach_name, f);
                        continue;
                    }
                }

                // Fallback to joint rigged AABB only if raw mesh bytes were evicted.
                const S32 tab_sz = vf.mJointRiggingInfoTab.size();
                for (U32 j = 0; j < foot_joint_count; ++j)
                {
                    const FootJointInfo& fj = foot_joints[j];
                    if (fj.num < tab_sz && vf.mJointRiggingInfoTab[fj.num].isRiggedTo())
                    {
                        LLVector4a world_extents[2];
                        matMulBoundBox(fj.world_mat, vf.mJointRiggingInfoTab[fj.num].getRiggedExtents(), world_extents);
                        record_z(world_extents[0][VZ], face_vis[f], false, attach_name, f);
                    }
                }
            }
        }
        else if (rigid_foot_point)
        {
            LLMatrix4 world_m;
            world_m.initAll(vol->getScale(), vol->getRenderRotation(), vol->getRenderPosition());
            LLMatrix4a world_m4a;
            world_m4a.loadu(world_m);
            const F32* wm = world_m4a.getF32ptr();
            const F32 zx = wm[2], zy = wm[6], zz = wm[10], zw = wm[14];
            bool tried_rehydrate = false;
            for (S32 f = 0; f < num_faces; ++f)
            {
                const FaceVis vis = classify_face(vol, f);
                if (vis == FaceVis::Hidden)
                {
                    continue;
                }
                const LLVolumeFace& vf = volume->getVolumeFace(f);
                if (vf.mNumVertices <= 0)
                {
                    continue;
                }
                if (!vf.mPositions && vf.isGeometryReleased() && !tried_rehydrate)
                {
                    tried_rehydrate = true;
                    gMeshRepo.rehydrateReleasedVolume(volume);
                }
                if (vf.mPositions)
                {
                    F32 face_min_z = FLT_MAX;
                    bool face_hit = false;
                    for (S32 v = 0; v < vf.mNumVertices; ++v)
                    {
                        const F32* p = vf.mPositions[v].getF32ptr();
                        const F32 wz = p[0] * zx + p[1] * zy + p[2] * zz + zw;
                        if (std::isfinite(wz) && wz >= z_min_valid && wz <= z_max_valid)
                        {
                            face_min_z = llmin(face_min_z, wz);
                            face_hit = true;
                        }
                    }
                    if (face_hit)
                    {
                        record_z(face_min_z, vis, true, attach_name, f);
                        continue;
                    }
                }
                LLVector4a world_extents[2];
                matMulBoundBox(world_m4a, vf.mExtents, world_extents);
                record_z(world_extents[0][VZ], vis, false, attach_name, f);
            }
        }
    };

    for (const auto& kvp : mAttachmentPoints)
    {
        LLViewerJointAttachment* attach = kvp.second;
        if (!attach || attach->getIsHUDAttachment() || attach->mAttachedObjects.empty())
        {
            continue;
        }
        const bool rigid_foot_point = is_foot_joint(attach->getParent());
        const char* attach_name = attach->getName().c_str();
        for (const auto& obj_ptr : attach->mAttachedObjects)
        {
            LLViewerObject* root_obj = obj_ptr.get();
            if (!root_obj || root_obj->isDead())
            {
                continue;
            }
            scan_volume(root_obj, rigid_foot_point, attach_name);
            for (LLViewerObject* child_obj : root_obj->getChildren())
            {
                scan_volume(child_obj, rigid_foot_point, attach_name);
            }
        }
    }

    if (!found_any)
    {
        return false;
    }

    const F32 chosen_z = found_opaque ? min_opaque_z : min_any_z;
    if (!std::isfinite(chosen_z))
    {
        return false;
    }

    const std::string& win_src = found_opaque ? win_opaque_src : win_any_src;
    const bool win_exact = found_opaque ? win_opaque_exact : win_any_exact;
    LL_DEBUGS("AutoHover") << "sole winner=" << win_src << " exact=" << (win_exact ? 1 : 0)
                           << " opaque=" << (found_opaque ? 1 : 0) << " z=" << chosen_z << LL_ENDL;

    out_sole_z = chosen_z;
    out_used_opaque = found_opaque;
    return true;
}

void LLVOAvatarSelf::updateAutoHover()
{
    if (!isBuilt() || !getRegion() || !getRegion()->avatarHoverHeightEnabled() || isDead())
    {
        return;
    }

    static LLCachedControl<bool> s_auto_hover(gSavedPerAccountSettings, "AvatarAutoHoverHeight", false);
    static LLCachedControl<bool> s_reset_sit(gSavedPerAccountSettings, "AvatarAutoHoverResetOnSit", false);
    static LLCachedControl<F32> s_bias_z(gSavedPerAccountSettings, "AvatarAutoHoverBias", 0.0f);
    static LLCachedControl<bool> s_ground_poses(gSavedPerAccountSettings, "AvatarAutoHoverGroundPoses", true);
    static LLCachedControl<bool> s_keep_floating(gSavedPerAccountSettings, "AvatarAutoHoverKeepFloating", false);

    enum class PostureMode : U8 { Unknown, Standing, GroundPose, Sitting, Airborne };

    static const LLVOAvatarSelf* s_owner = nullptr;
    static PostureMode s_mode = PostureMode::Unknown;
    static bool s_has_stand_base = false;
    static F32 s_stand_base_z = 0.0f;
    static bool s_has_ground_base = false;
    static F32 s_ground_base_z = 0.0f;
    static F32 s_last_body_z = 0.0f;
    static F32 s_last_bias_z = 0.0f;
    static F64 s_mode_enter_time = 0.0;
    static F64 s_ground_eval_time = 0.0;

    if (s_owner != this || !mAutoHoverInit)
    {
        s_owner = this;
        s_mode = PostureMode::Unknown;
        s_has_stand_base = false;
        s_stand_base_z = 0.0f;
        s_has_ground_base = false;
        s_ground_base_z = 0.0f;
        s_last_body_z = 0.0f;
        s_last_bias_z = llclamp((F32)s_bias_z, -0.5f, 0.5f);
        s_mode_enter_time = 0.0;
        s_ground_eval_time = 0.0;
    }

    const bool sitting = isSitting();
    if (!s_auto_hover && !s_reset_sit)
    {
        mAutoHoverWasSitting = sitting;
        mAutoHoverInit = true;
        mAutoHoverCalibrated = false;
        mAutoHoverPendingSend = false;
        s_mode = PostureMode::Unknown;
        s_has_stand_base = false;
        s_has_ground_base = false;
        return;
    }

    const F64 now = LLFrameTimer::getElapsedSeconds();
    const F32 bias_z = llclamp((F32)s_bias_z, -0.5f, 0.5f);
    auto apply_hover = [&](F32 z, bool send_now)
    {
        z = llclamp(std::round(z * 1000.0f) * 0.001f, MIN_HOVER_Z, MAX_HOVER_Z);
        mApplyingAutoHover = true;
        gSavedPerAccountSettings.setF32("AvatarHoverOffsetZ", z);
        setHoverOffset(LLVector3(0.0f, 0.0f, z), send_now);
        mApplyingAutoHover = false;
        if (send_now)
        {
            mAutoHoverLastSendTime = now;
        }
    };

    if (!mAutoHoverInit)
    {
        mAutoHoverInit = true;
        mAutoHoverWasSitting = sitting;
        if (!sitting && s_reset_sit)
        {
            gSavedPerAccountSettings.setF32("AvatarAutoHoverStandingZ", getHoverOffset().mV[VZ]);
        }
        else if (sitting && s_reset_sit && fabsf(getHoverOffset().mV[VZ]) > 0.001f)
        {
            apply_hover(0.0f, true);
            s_mode = PostureMode::Sitting;
            return;
        }
    }

    if (!mAutoHoverWasSitting && sitting)
    {
        mAutoHoverWasSitting = true;
        mAutoHoverPendingSend = false;
        s_mode = PostureMode::Sitting;
        s_has_ground_base = false;
        if (s_reset_sit)
        {
            const F32 cur_z = getHoverOffset().mV[VZ];
            const F32 save_z = s_has_stand_base ? llclamp(s_stand_base_z + bias_z, MIN_HOVER_Z, MAX_HOVER_Z) : cur_z;
            gSavedPerAccountSettings.setF32("AvatarAutoHoverStandingZ", save_z);
            if (fabsf(cur_z) > 0.001f)
            {
                apply_hover(0.0f, true);
            }
        }
        return;
    }

    if (mAutoHoverWasSitting && !sitting)
    {
        mAutoHoverWasSitting = false;
        mAutoHoverStandStillTimer.reset();
        s_mode = PostureMode::Unknown;
        s_has_ground_base = false;
        if (s_reset_sit)
        {
            const F32 saved_z = llclamp(gSavedPerAccountSettings.getF32("AvatarAutoHoverStandingZ"), MIN_HOVER_Z, MAX_HOVER_Z);
            if (fabsf(saved_z - getHoverOffset().mV[VZ]) > 0.001f)
            {
                apply_hover(saved_z, true);
            }
        }
        if (s_auto_hover && !s_has_stand_base)
        {
            mAutoHoverDirty = true;
            mAutoHoverCalibrated = false;
        }
        return;
    }

    if (sitting)
    {
        s_mode = PostureMode::Sitting;
        if (s_reset_sit && mAutoHoverDirty)
        {
            mAutoHoverDirty = false;
            const F32 cur_z = getHoverOffset().mV[VZ];
            if (fabsf(cur_z) > 0.001f)
            {
                const F32 save_z = s_has_stand_base ? llclamp(s_stand_base_z + bias_z, MIN_HOVER_Z, MAX_HOVER_Z) : cur_z;
                gSavedPerAccountSettings.setF32("AvatarAutoHoverStandingZ", save_z);
                apply_hover(0.0f, true);
            }
        }
        return;
    }

    if (mAutoHoverPendingSend && (now - mAutoHoverLastSendTime) >= 0.6)
    {
        mAutoHoverPendingSend = false;
        mAutoHoverLastSendTime = now;
        setHoverOffset(getHoverOffset(), true);
    }

    if (!s_auto_hover)
    {
        s_has_stand_base = false;
        s_has_ground_base = false;
        s_mode = PostureMode::Unknown;
        return;
    }

    // Shape / height edits invalidate the cached standing shoe base offset.
    if (s_has_stand_base && fabsf(mBodySize.mV[VZ] - s_last_body_z) > 0.005f)
    {
        s_has_stand_base = false;
        s_has_ground_base = false;
        mAutoHoverCalibrated = false;
        mAutoHoverDirty = true;
    }

    // Bias-only adjustment (+/- fine tune): apply immediately on top of the active
    // posture's locked base offset without re-sampling mid-animation.
    if (fabsf(bias_z - s_last_bias_z) > 0.0005f)
    {
        s_last_bias_z = bias_z;
        const bool have_active_base = (s_mode == PostureMode::GroundPose) ? s_has_ground_base : (s_has_stand_base && mAutoHoverCalibrated);
        if (have_active_base)
        {
            const F32 active_base = (s_mode == PostureMode::GroundPose) ? s_ground_base_z : s_stand_base_z;
            mAutoHoverDirty = false;
            const F32 cur_z = getHoverOffset().mV[VZ];
            F32 target_z = llclamp(active_base + bias_z, MIN_HOVER_Z, MAX_HOVER_Z);
            target_z = std::round(target_z * 1000.0f) * 0.001f;
            if (fabsf(target_z - cur_z) >= 0.001f)
            {
                LL_INFOS("AutoHover") << "bias adjust mode=" << (S32)s_mode
                                      << " base_z=" << active_base << " bias_z=" << bias_z
                                      << " hover " << cur_z << " -> " << target_z << LL_ENDL;
                if (s_mode != PostureMode::GroundPose)
                {
                    gSavedPerAccountSettings.setF32("AvatarAutoHoverStandingZ", target_z);
                }
                const bool can_send = (now - mAutoHoverLastSendTime) >= 0.6;
                apply_hover(target_z, can_send);
                mAutoHoverPendingSend = !can_send;
            }
            return;
        }
    }

    auto has_anim = [&](const LLUUID& anim_id) -> bool
    {
        auto it = mSignaledAnimations.find(anim_id);
        return (it != mSignaledAnimations.end() && it->second > 0);
    };

    // Classify live posture (O(1), ~50 ns/frame): Airborne vs Standing vs GroundPose
    // (crouch, crawl, kneel, belly-lay, handstand). Walking/running stays Standing.
    const bool airborne = gAgent.getFlying() || mInAir
        || has_anim(ANIM_AGENT_FLY) || has_anim(ANIM_AGENT_FLYSLOW)
        || has_anim(ANIM_AGENT_HOVER) || has_anim(ANIM_AGENT_HOVER_UP) || has_anim(ANIM_AGENT_HOVER_DOWN)
        || has_anim(ANIM_AGENT_JUMP) || has_anim(ANIM_AGENT_PRE_JUMP) || has_anim(ANIM_AGENT_FALLDOWN);
    if (airborne)
    {
        if (s_mode != PostureMode::Airborne)
        {
            s_mode = PostureMode::Airborne;
            s_mode_enter_time = now;
        }
        mAutoHoverStandStillTimer.reset();
        return;
    }

    auto is_upright_posture = [&]() -> bool
    {
        if (gAgent.getControlFlags() & AGENT_CONTROL_UP_NEG)
        {
            return false;
        }
        if (has_anim(ANIM_AGENT_CROUCH) || has_anim(ANIM_AGENT_CROUCHWALK)
            || has_anim(ANIM_AGENT_SIT_GROUND) || has_anim(ANIM_AGENT_SIT_GROUND_CONSTRAINED)
            || has_anim(ANIM_AGENT_STANDUP) || has_anim(ANIM_AGENT_SIT_TO_STAND))
        {
            return false;
        }
        if (!mPelvisp || !mHeadp || !mKneeLeftp || !mKneeRightp || !mAnkleLeftp || !mAnkleRightp)
        {
            return true;
        }
        if (mBodySize.mV[VZ] < 0.1f || mPelvisToFoot < 0.1f)
        {
            return true;
        }
        const F32 pelvis_z = mPelvisp->getWorldPosition().mV[VZ];
        const F32 head_z = mHeadp->getWorldPosition().mV[VZ];
        const F32 lk_z = mKneeLeftp->getWorldPosition().mV[VZ];
        const F32 rk_z = mKneeRightp->getWorldPosition().mV[VZ];
        const F32 la_z = mAnkleLeftp->getWorldPosition().mV[VZ];
        const F32 ra_z = mAnkleRightp->getWorldPosition().mV[VZ];
        const F32 min_ankle_z = llmin(la_z, ra_z);
        const F32 max_shin_drop = llmax(lk_z - la_z, rk_z - ra_z);
        if ((head_z - pelvis_z) < 0.22f * mBodySize.mV[VZ])
        {
            return false;
        }
        if ((pelvis_z - min_ankle_z) < 0.58f * mPelvisToFoot)
        {
            return false;
        }
        if (max_shin_drop < 0.20f * mPelvisToFoot)
        {
            return false;
        }
        return true;
    };

    const PostureMode next_mode = is_upright_posture() ? PostureMode::Standing : PostureMode::GroundPose;
    const bool mode_changed = (next_mode != s_mode);
    if (mode_changed)
    {
        const PostureMode prev_mode = s_mode;
        s_mode = next_mode;
        s_mode_enter_time = now;
        if (next_mode == PostureMode::Standing)
        {
            s_has_ground_base = false;
            mAutoHoverStandStillTimer.reset();
            // Returning from crouch/crawl/kneel/lay to upright standing: restore the locked
            // standing shoe hover immediately without waiting for re-measurement.
            if (prev_mode == PostureMode::GroundPose && s_has_stand_base && !mAutoHoverDirty)
            {
                const F32 cur_z = getHoverOffset().mV[VZ];
                F32 target_z = llclamp(s_stand_base_z + bias_z, MIN_HOVER_Z, MAX_HOVER_Z);
                target_z = std::round(target_z * 1000.0f) * 0.001f;
                if (fabsf(target_z - cur_z) >= 0.004f)
                {
                    LL_INFOS("AutoHover") << "stand restore base_z=" << s_stand_base_z
                                          << " bias_z=" << bias_z
                                          << " hover " << cur_z << " -> " << target_z << LL_ENDL;
                    gSavedPerAccountSettings.setF32("AvatarAutoHoverStandingZ", target_z);
                    const bool can_send = (now - mAutoHoverLastSendTime) >= 0.6;
                    apply_hover(target_z, can_send);
                    mAutoHoverPendingSend = !can_send;
                }
                return;
            }
        }
        else if (next_mode == PostureMode::GroundPose)
        {
            s_has_ground_base = false;
            s_ground_eval_time = 0.0;
        }
    }

    // ---- GROUND POSE (crouch, crawl, kneel, belly-lay, handstand) ----
    // Calibrates using the lowest weight-bearing contact surface across structural body
    // ellipsoids (knees, shins, hands, forearms, elbows, pelvis, butt, belly, chest, head)
    // and exact shoe/foot soles, excluding tails, hair, wings, skirts, and props.
    if (s_mode == PostureMode::GroundPose)
    {
        if (!s_ground_poses)
        {
            // Ground-pose calibration disabled: restore standing shoe hover if we previously
            // modified hover for a ground pose, then hold steady.
            if (s_has_ground_base)
            {
                s_has_ground_base = false;
                if (s_has_stand_base)
                {
                    const F32 cur_z = getHoverOffset().mV[VZ];
                    const F32 clamped_stand = s_keep_floating ? llmax(s_stand_base_z, 0.0f) : s_stand_base_z;
                    F32 target_z = llclamp(clamped_stand + bias_z, MIN_HOVER_Z, MAX_HOVER_Z);
                    target_z = std::round(target_z * 1000.0f) * 0.001f;
                    if (fabsf(target_z - cur_z) >= 0.004f)
                    {
                        const bool can_send = (now - mAutoHoverLastSendTime) >= 0.6;
                        apply_hover(target_z, can_send);
                        mAutoHoverPendingSend = !can_send;
                    }
                }
            }
            return;
        }
        // Let crouch/crawl transition blend briefly before sampling; allow horizontal crawl motion.
        if ((now - s_mode_enter_time) < 0.14)
        {
            return;
        }
        if (fabsf(getVelocity().mV[VZ]) > 0.35f)
        {
            return;
        }
        const F64 min_interval = s_has_ground_base ? 0.50 : 0.10;
        if ((now - s_ground_eval_time) < min_interval)
        {
            return;
        }
        s_ground_eval_time = now;

        F32 floor_z = 0.0f;
        LLVector3 floor_norm;
        if (!resolveAutoHoverFloor(floor_z, floor_norm))
        {
            return;
        }

        const F32 pelvis_z = mPelvisp ? mPelvisp->getWorldPosition().mV[VZ] : getRenderPosition().mV[VZ];
        const F32 z_min_valid = pelvis_z - llmax(mPelvisToFoot + 0.85f, 1.4f);
        const F32 z_max_valid = pelvis_z + 0.6f;
        const F32 body_scale = llclamp(mBodySize.mV[VZ] / 1.75f, 0.5f, 1.5f);

        F32 support_z = FLT_MAX;
        bool have_support = false;

        // Analytical lowest Z of each oriented structural collision ellipsoid:
        // min_z(||u|| <= 1) = M[3][2] - scale * sqrt(M[0][2]^2 + M[1][2]^2 + M[2][2]^2).
        struct CollEllipsoid { const char* name; F32 pad_scale; };
        static const CollEllipsoid kSupportVolumes[] = {
            { "PELVIS",      0.85f },
            { "BUTT",        0.85f },
            { "BELLY",       0.85f },
            { "CHEST",       0.85f },
            { "HEAD",        0.90f },
            { "L_LOWER_LEG", 0.85f },
            { "R_LOWER_LEG", 0.85f },
            { "L_LOWER_ARM", 0.85f },
            { "R_LOWER_ARM", 0.85f },
            { "L_HAND",      0.85f },
            { "R_HAND",      0.85f },
        };
        for (const CollEllipsoid& cv : kSupportVolumes)
        {
            LLJoint* jp = getJoint(cv.name);
            if (!jp)
            {
                continue;
            }
            const F32* fm = jp->getWorldMatrix4a().getF32ptr();
            const F32 r_z = cv.pad_scale * sqrtf(fm[2] * fm[2] + fm[6] * fm[6] + fm[10] * fm[10]);
            const F32 bot_z = fm[14] - r_z;
            if (std::isfinite(bot_z) && bot_z >= z_min_valid && bot_z <= z_max_valid)
            {
                support_z = llmin(support_z, bot_z);
                have_support = true;
            }
        }

        struct JointRadius { const char* name; F32 radius; };
        static const JointRadius kSupportJoints[] = {
            { "mKneeLeft",         0.055f },
            { "mKneeRight",        0.055f },
            { "mElbowLeft",        0.045f },
            { "mElbowRight",       0.045f },
            { "mWristLeft",        0.032f },
            { "mWristRight",       0.032f },
            { "mHandMiddle1Left",  0.025f },
            { "mHandMiddle1Right", 0.025f },
            { "mSkull",            0.060f },
        };
        for (const JointRadius& jr : kSupportJoints)
        {
            LLJoint* jp = getJoint(jr.name);
            if (!jp)
            {
                continue;
            }
            const F32 bot_z = jp->getWorldPosition().mV[VZ] - jr.radius * body_scale;
            if (std::isfinite(bot_z) && bot_z >= z_min_valid && bot_z <= z_max_valid)
            {
                support_z = llmin(support_z, bot_z);
                have_support = true;
            }
        }

        // Only evaluate exact shoe/foot vertices if ankles are low enough that feet could
        // beat the knees/hands/torso (e.g. squatting crouch vs hands-and-knees crawl).
        F32 contact_z = support_z;
        bool have_contact = have_support;
        bool used_feet = false;
        const F32 min_ankle_z = (mAnkleLeftp && mAnkleRightp)
            ? llmin(mAnkleLeftp->getWorldPosition().mV[VZ], mAnkleRightp->getWorldPosition().mV[VZ])
            : -FLT_MAX;
        if (!have_support || (min_ankle_z - 0.35f) < support_z)
        {
            F32 sole_z = 0.0f;
            bool used_opaque = false;
            if (computeLowestFootSoleZ(sole_z, used_opaque) && (!have_contact || sole_z < contact_z))
            {
                contact_z = sole_z;
                have_contact = true;
                used_feet = true;
            }
        }

        if (!have_contact)
        {
            return;
        }

        const F32 cur_z = getHoverOffset().mV[VZ];
        F32 ground_base = llclamp(cur_z + (floor_z - contact_z), MIN_HOVER_Z, MAX_HOVER_Z);
        if (s_keep_floating)
        {
            ground_base = llmax(ground_base, 0.0f);
        }
        F32 target_z = llclamp(ground_base + bias_z, MIN_HOVER_Z, MAX_HOVER_Z);
        target_z = std::round(target_z * 1000.0f) * 0.001f;

        const bool first_ground = !s_has_ground_base;
        const F32 deadband = first_ground ? 0.008f : 0.035f;
        if (fabsf(target_z - cur_z) < deadband)
        {
            if (first_ground)
            {
                s_ground_base_z = ground_base;
                s_has_ground_base = true;
            }
            return;
        }

        s_ground_base_z = ground_base;
        s_has_ground_base = true;
        LL_INFOS("AutoHover") << "ground_pose floor_z=" << floor_z << " contact_z=" << contact_z
                              << " feet=" << (used_feet ? 1 : 0) << " base_z=" << ground_base
                              << " bias_z=" << bias_z << " hover " << cur_z << " -> " << target_z << LL_ENDL;
        const bool can_send = (now - mAutoHoverLastSendTime) >= 0.6;
        apply_hover(target_z, can_send);
        mAutoHoverPendingSend = !can_send;
        return;
    }

    // ---- UPRIGHT STANDING ----
    // Once calibrated for the current worn shoes and shape, hold steady (0.000 ms).
    if (mAutoHoverCalibrated && s_has_stand_base && !mAutoHoverDirty)
    {
        return;
    }

    if (getVelocity().lengthSquared() > 0.01f)
    {
        mAutoHoverStandStillTimer.reset();
        return;
    }

    if (mAutoHoverStandStillTimer.getElapsedTimeF32() < 0.35f)
    {
        return;
    }

    if ((now - mAutoHoverLastEvalTime) < 0.25)
    {
        return;
    }

    F32 floor_z = 0.0f;
    LLVector3 floor_norm;
    if (!resolveAutoHoverFloor(floor_z, floor_norm))
    {
        return;
    }

    mAutoHoverLastEvalTime = now;
    const bool was_dirty = mAutoHoverDirty;

    F32 sole_z = 0.0f;
    bool used_opaque = false;
    if (!computeLowestFootSoleZ(sole_z, used_opaque))
    {
        if (was_dirty)
        {
            LL_INFOS("AutoHover") << "no visible foot/shoe geometry found yet (floor_z=" << floor_z
                                  << " scale_z=" << getScale().mV[VZ]
                                  << " body_z=" << mBodySize.mV[VZ] << ")" << LL_ENDL;
        }
        return;
    }

    const F32 cur_z = getHoverOffset().mV[VZ];
    F32 base_z = llclamp(cur_z + (floor_z - sole_z), MIN_HOVER_Z, MAX_HOVER_Z);
    if (s_keep_floating)
    {
        base_z = llmax(base_z, 0.0f);
    }
    F32 target_z = llclamp(base_z + bias_z, MIN_HOVER_Z, MAX_HOVER_Z);
    target_z = std::round(target_z * 1000.0f) * 0.001f;

    s_stand_base_z = base_z;
    s_has_stand_base = true;
    s_last_body_z = mBodySize.mV[VZ];
    s_last_bias_z = bias_z;
    mAutoHoverDirty = false;
    mAutoHoverCalibrated = true;
    mAutoHoverLastCalibPos = getRenderPosition();
    mAutoHoverLastCalibFloorZ = floor_z;

    F32 foot_plane_z = NAN;
    if (!mFootPlane.isExactlyClear() && mFootPlane.mV[VZ] > 0.5f)
    {
        const LLVector3 pos_reg = getPositionRegion();
        const F32 origin_z = getRegion() ? getRegion()->getOriginAgent().mV[VZ] : 0.0f;
        foot_plane_z = origin_z + (mFootPlane.mV[VW] - pos_reg.mV[VX] * mFootPlane.mV[VX] - pos_reg.mV[VY] * mFootPlane.mV[VY]) / mFootPlane.mV[VZ];
    }

    if (fabsf(target_z - cur_z) < 0.004f)
    {
        LL_INFOS("AutoHover") << "calibrated floor_z=" << floor_z << " sole_z=" << sole_z
                              << " base_z=" << base_z << " bias_z=" << bias_z
                              << " scale_z=" << getScale().mV[VZ]
                              << " body_z=" << mBodySize.mV[VZ] << " fp_z=" << foot_plane_z
                              << " opaque=" << (used_opaque ? 1 : 0)
                              << " cur=" << cur_z << " target=" << target_z << LL_ENDL;
        return;
    }

    LL_INFOS("AutoHover") << "calibrated floor_z=" << floor_z << " sole_z=" << sole_z
                          << " base_z=" << base_z << " bias_z=" << bias_z
                          << " scale_z=" << getScale().mV[VZ]
                          << " body_z=" << mBodySize.mV[VZ] << " fp_z=" << foot_plane_z
                          << " opaque=" << (used_opaque ? 1 : 0)
                          << " hover " << cur_z << " -> " << target_z << LL_ENDL;

    gSavedPerAccountSettings.setF32("AvatarAutoHoverStandingZ", target_z);
    const bool can_send = (now - mAutoHoverLastSendTime) >= 0.6;
    apply_hover(target_z, can_send);
    mAutoHoverPendingSend = !can_send;
}

//------------------------------------------------------------------------
// needsRenderBeam()
//------------------------------------------------------------------------
bool LLVOAvatarSelf::needsRenderBeam()
{
    static LLCachedControl<bool> enable_selection_hints(gSavedSettings, "EnableSelectionHints", true);
    if (!enable_selection_hints)
    {
        return false;
    }

    LLTool *tool = LLToolMgr::getInstance()->getCurrentTool();

    bool is_touching_or_grabbing = (tool == LLToolGrab::getInstance() && LLToolGrab::getInstance()->isEditing());
    LLViewerObject* objp = LLToolGrab::getInstance()->getEditingObject();
    if (objp // might need to be "!objp ||" instead of "objp &&".
        && (objp->isAttachment() || objp->isAvatar()))
    {
        // don't render grab tool's selection beam on hud objects,
        // attachments or avatars
        is_touching_or_grabbing = false;
    }
    return is_touching_or_grabbing || (getAttachmentState() & AGENT_STATE_EDITING && LLSelectMgr::getInstance()->shouldShowSelection());
}

void LLVOAvatarSelf::dumpWearableInfo(LLAPRFile& outfile)
{
    apr_file_t* file = outfile.getFileHandle();
    if (!file)
    {
        return;
    }


    apr_file_printf( file, "\n<wearable_info>\n" );

    LLWearableData *wd = getWearableData();
    LLWearableType *wr_inst = LLWearableType::getInstance();
    for (S32 type = 0; type < LLWearableType::WT_COUNT; type++)
    {
        const std::string& type_name = wr_inst->getTypeName((LLWearableType::EType)type);
        for (U32 j=0; j< wd->getWearableCount((LLWearableType::EType)type); j++)
        {
            LLViewerWearable *wearable = gAgentWearables.getViewerWearable((LLWearableType::EType)type,j);
            apr_file_printf( file, "\n\t    <wearable type=\"%s\" name=\"%s\"/>\n",
                             type_name.c_str(), wearable->getName().c_str() );
            LLWearable::visual_param_vec_t v_params;
            wearable->getVisualParams(v_params);
            for (LLWearable::visual_param_vec_t::iterator it = v_params.begin();
                 it != v_params.end(); ++it)
            {
                LLVisualParam *param = *it;
                dump_visual_param(file, param, param->getWeight());
            }
        }
    }
    apr_file_printf( file, "\n</wearable_info>\n" );
}

//// [SL:KB] - Patch: Appearance-TeleportAttachKill | Checked: Catznip-4.0
//void LLVOAvatarSelf::addPendingDetach(const LLUUID& idObject)
//{
//  if (mPendingObjectDetach.end() == std::find(mPendingObjectDetach.begin(), mPendingObjectDetach.end(), idObject))
//      mPendingObjectDetach.push_back(idObject);
//
//  if ((!mPendingObjectDetach.empty()) && (!mTeleportDoneConn.connected()))
//      mTeleportDoneConn = LLViewerParcelMgr::instance().setTeleportDoneCallback(boost::bind(&LLVOAvatarSelf::onTeleportDone, this));
//}
//
//bool LLVOAvatarSelf::isPendingDetach(const LLUUID& idObject) const
//{
//  return mPendingObjectDetach.end() != std::find(mPendingObjectDetach.begin(), mPendingObjectDetach.end(), idObject);
//}
//
//void LLVOAvatarSelf::removePendingDetach(const LLUUID& idObject)
//{
//  auto itPendingDetach = std::find(mPendingObjectDetach.begin(), mPendingObjectDetach.end(), idObject);
//  if (mPendingObjectDetach.end() != itPendingDetach)
//      mPendingObjectDetach.erase(itPendingDetach);
//
//  if (mPendingObjectDetach.empty())
//      mTeleportDoneConn.disconnect();
//}
//
//void LLVOAvatarSelf::onTeleportDone()
//{
//  mTeleportDoneConn.disconnect();
//  doAfterInterval(boost::bind(&LLVOAvatarSelf::checkPendingDetach, this), 30.f);
//}
//
//void LLVOAvatarSelf::checkPendingDetach()
//{
//  if (gTeleportDisplay)
//      return;
//
//  for (const LLUUID& idObj : mPendingObjectDetach)
//  {
//      LLViewerObject* pObject = gObjectList.findObject(idObj);
//      if (pObject)
//      {
//          gObjectList.killObject(pObject);
//          if (gShowObjectUpdates)
//          {
//              LLColor4 color(0.f, 1.f, 0.f, 1.f);
//              gPipeline.addDebugBlip(pObject->getPositionAgent(), color);
//          }
//          LLSelectMgr::getInstance()->removeObjectFromSelections(idObj);
//      }
//  }
//  mPendingObjectDetach.clear();
//}
//// [/SL:KB]
