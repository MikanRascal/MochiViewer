/**
 * @file llfloaterlinkreplace.cpp
 * @brief Allows replacing link targets in inventory links
 * @author Ansariel Hiller
 *
 * $LicenseInfo:firstyear=2017&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2017, Linden Research, Inc.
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
#include "lladmission.h"
#include <algorithm>

#include "llfloaterlinkreplace.h"

#include "llagent.h"
#include "llappearancemgr.h"
#include "lllineeditor.h"
#include "llnotificationsutil.h"
#include "llnotifications.h"
#include "lltextbox.h"
#include "llviewercontrol.h"

namespace
{
class LLLinkReplaceOnceCallback : public LLBoostFuncInventoryCallback
{
public:
    using LLBoostFuncInventoryCallback::LLBoostFuncInventoryCallback;
    void fire(const LLUUID& item) override
    {
        if (mFired) return;
        mFired = true;
        LLBoostFuncInventoryCallback::fire(item);
    }
private:
    bool mFired = false;
};
}

LLFloaterLinkReplace::LLFloaterLinkReplace(const LLSD& key)
    : LLFloater(key),
    LLEventTimer(gSavedSettings.getF32("LinkReplaceBatchPauseTime")),
    mRemainingItems(0),
    mSourceUUID(LLUUID::null),
    mTargetUUID(LLUUID::null),
    mBatchSize(gSavedSettings.getU32("LinkReplaceBatchSize"))
{
    mEventTimer.stop();
}

LLFloaterLinkReplace::~LLFloaterLinkReplace()
{
}

bool LLFloaterLinkReplace::postBuild()
{
    mStartBtn = getChild<LLButton>("btn_start");
    mStartBtn->setCommitCallback(boost::bind(&LLFloaterLinkReplace::onStartClicked, this));

    mRefreshBtn = getChild<LLButton>("btn_refresh");
    mRefreshBtn->setCommitCallback(boost::bind(&LLFloaterLinkReplace::checkEnableStart, this));

    mSourceEditor = getChild<LLInventoryLinkReplaceDropTarget>("source_uuid_editor");
    mTargetEditor = getChild<LLInventoryLinkReplaceDropTarget>("target_uuid_editor");

    mSourceEditor->setDADCallback(boost::bind(&LLFloaterLinkReplace::onSourceItemDrop, this, _1));
    mTargetEditor->setDADCallback(boost::bind(&LLFloaterLinkReplace::onTargetItemDrop, this, _1));

    mStatusText = getChild<LLTextBox>("status_text");

    return true;
}

void LLFloaterLinkReplace::onOpen(const LLSD& key)
{
    if (key.asUUID().notNull())
    {
        LLUUID item_id = key.asUUID();
        LLViewerInventoryItem* item = gInventory.getItem(item_id);
        mSourceEditor->setItem(item);
        onSourceItemDrop(item->getLinkedUUID());
    }
    else
    {
        checkEnableStart();
    }
}

void LLFloaterLinkReplace::onSourceItemDrop(const LLUUID& source_item_id)
{
    if (!mPendingReplacements.empty() || !mRemainingInventoryItems.empty()) return;
    mSourceUUID = source_item_id;
    checkEnableStart();
}

void LLFloaterLinkReplace::onTargetItemDrop(const LLUUID& target_item_id)
{
    if (!mPendingReplacements.empty() || !mRemainingInventoryItems.empty()) return;
    mTargetUUID = target_item_id;
    checkEnableStart();
}

void LLFloaterLinkReplace::updateFoundLinks()
{
    LLInventoryModel::item_array_t items;
    LLInventoryModel::cat_array_t cat_array;
    LLLinkedItemIDMatches is_linked_item_match(mSourceUUID);
    gInventory.collectDescendentsIf(gInventory.getRootFolderID(),
                                    cat_array,
                                    items,
                                    LLInventoryModel::INCLUDE_TRASH,
                                    is_linked_item_match);
    mRemainingItems = (U32)items.size();

    LLStringUtil::format_map_t args;
    args["NUM"] = llformat("%d", mRemainingItems);
    mStatusText->setText(getString("ItemsFound", args));
}

void LLFloaterLinkReplace::checkEnableStart()
{
    if (mTerminalFailure) { mStartBtn->setEnabled(false); return; }
    if (mSourceUUID.notNull() && mTargetUUID.notNull() && mSourceUUID == mTargetUUID)
    {
        mStatusText->setText(getString("ItemsIdentical"));
    }
    else if (mSourceUUID.notNull())
    {
        updateFoundLinks();
    }

    mStartBtn->setEnabled(mRemainingItems > 0 && mSourceUUID.notNull() && mTargetUUID.notNull() && mSourceUUID != mTargetUUID);
}

void LLFloaterLinkReplace::onStartClicked()
{
    if (mTerminalFailure) return;
    if (mAdmissionPaused)
    {
        mAdmissionPaused = false;
        mSourceAllocationFailures = 0;
        for (auto& entry : mPendingReplacements) entry.second->allocationFailures = 0;
        mStartBtn->setEnabled(false);
        mEventTimer.start();
        tick();
        return;
    }

    LL_INFOS() << "Starting inventory link replace" << LL_ENDL;

    if (mSourceUUID.isNull() || mTargetUUID.isNull())
    {
        LL_WARNS() << "Cannot replace. Either source or target UUID is null." << LL_ENDL;
        return;
    }

    if (mSourceUUID == mTargetUUID)
    {
        LL_WARNS() << "Cannot replace. Source and target are identical." << LL_ENDL;
        return;
    }

    const LLUUID& source_item_id = gInventory.getLinkedItemID(mSourceUUID);
    LLViewerInventoryItem *source_item = gInventory.getItem(source_item_id);
    const LLUUID& target_item_id = gInventory.getLinkedItemID(mTargetUUID);
    LLViewerInventoryItem *target_item = gInventory.getItem(target_item_id);


    LLNotification::Params params("ConfirmReplaceLink");
    const auto handle = getDerivedHandle<LLFloaterLinkReplace>();
    params.functor.function([handle](const LLSD& notification,const LLSD& response)
    {
        if (auto* floater = handle.get()) floater->onStartClickedResponse(notification,response);
    });
    if (source_item && source_item->isWearableType() && source_item->getWearableType() <= LLWearableType::WT_EYES)
    {
        if(target_item && target_item->isWearableType() && source_item->getWearableType() == target_item->getWearableType())
        {
            LLNotifications::instance().forceResponse(params, 0);
        }
        else
        {
            LLSD args;
            args["TYPE"] = LLWearableType::getInstance()->getTypeName(source_item->getWearableType());
            params.substitutions(args);
            LLNotifications::instance().add(params);
        }
    }
    else
    {
        LLNotifications::instance().forceResponse(params, 0);
    }
}

void LLFloaterLinkReplace::onStartClickedResponse(const LLSD& notification, const LLSD& response) try
{

    if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
    {

        LLInventoryModel::cat_array_t cat_array;
        LLLinkedItemIDMatches is_linked_item_match(mSourceUUID);
        if (!mPendingReplacements.empty() || !mRemainingInventoryItems.empty()) return;
        LLInventoryModel::item_array_t prepared;
        gInventory.collectDescendentsIf(gInventory.getRootFolderID(),
            cat_array,
            prepared,
            LLInventoryModel::INCLUDE_TRASH,
            is_linked_item_match);
        mRemainingInventoryItems.swap(prepared);
        LL_INFOS() << "Found " << mRemainingInventoryItems.size() << " inventory links that need to be replaced." << LL_ENDL;

        if (mRemainingInventoryItems.size() > 0)
        {
            LLViewerInventoryItem* target_item = gInventory.getItem(mTargetUUID);
            if (target_item)
            {
                mRemainingItems = (U32)mRemainingInventoryItems.size();
                mActiveTarget = mTargetUUID;
                mSourceEditor->setEnabled(false);
                mTargetEditor->setEnabled(false);

                LLStringUtil::format_map_t args;
                args["NUM"] = llformat("%d", mRemainingItems);
                mStatusText->setText(getString("ItemsRemaining", args));

                mStartBtn->setEnabled(false);
                mRefreshBtn->setEnabled(false);

                mEventTimer.start();
                tick();
            }
            else
            {
                mRemainingInventoryItems.clear(); // no child was offered; allow a corrected target
                mStatusText->setText(getString("TargetNotFound"));
                LL_WARNS() << "Link replace target not found." << LL_ENDL;
            }
        }
    }
}

catch (const std::bad_alloc&)
{
    // No child was offered before the complete source snapshot/UI setup. A
    // partial local collection may be discarded; the model/selection is intact.
    if (mPendingReplacements.empty())
    {
        mRemainingInventoryItems.clear();
        mStartBtn->setEnabled(true);
        mRefreshBtn->setEnabled(true);
        mSourceEditor->setEnabled(true);
        mTargetEditor->setEnabled(true);
    }
    inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::AllocationDeferred));
}

// static
void LLFloaterLinkReplace::linkCreatedCallback(LLHandle<LLFloaterLinkReplace> floater_handle,
    const LLUUID& old_item_id,const LLUUID& generation,const LLUUID& new_link_id)
{
    if (floater_handle.isDead()) return;
    auto* floater = floater_handle.get();
    const auto found = floater->mPendingReplacements.find(old_item_id);
    if (found == floater->mPendingReplacements.end() || found->second->generation != generation) return;
    auto& state = *found->second;
    if (state.phase != PendingReplacement::Phase::OfferLink && state.phase != PendingReplacement::Phase::AwaitLink) return;
    if (new_link_id.isNull()) { floater->failReplacement(state); return; }
    state.newLinkId = new_link_id;
    state.phase = state.description ? PendingReplacement::Phase::ClearDescriptions : PendingReplacement::Phase::RemoveOld;
    state.callback = NULL;
}


// static
void LLFloaterLinkReplace::itemRemovedCallback(LLHandle<LLFloaterLinkReplace> floater_handle,
    const LLUUID& old_item_id,const LLUUID& generation,const LLUUID& outfit_folder_id)
{
    if (floater_handle.isDead())
    {
        try { if (outfit_folder_id.notNull() && !gInventory.getItem(old_item_id)) LLAppearanceMgr::getInstance()->updateClothingOrderingInfo(outfit_folder_id); }
        catch (const std::bad_alloc&) { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
        return;
    }
    auto* floater = floater_handle.get();
    const auto found = floater->mPendingReplacements.find(old_item_id);
    if (found == floater->mPendingReplacements.end() || found->second->generation != generation ||
        (found->second->phase != PendingReplacement::Phase::RemoveOld && found->second->phase != PendingReplacement::Phase::AwaitRemoval)) return;
    // AIS delete callbacks use a null UUID on both terminal success and error.
    // Only reconciled model absence confirms removal; never repeat an admitted delete.
    if (gInventory.getItem(old_item_id)) { floater->failReplacement(*found->second); return; }
    found->second->phase = outfit_folder_id.notNull() ? PendingReplacement::Phase::Reorder : PendingReplacement::Phase::Done;
    found->second->callback = NULL;
    if (found->second->phase == PendingReplacement::Phase::Done) floater->decreaseOpenItemCount();
    if (!floater->mAdmissionPaused) floater->mEventTimer.start();
}


void LLFloaterLinkReplace::decreaseOpenItemCount()
{
    if (!mRemainingItems) return;
    mRemainingItems--;

    if (mRemainingItems == 0)
    {
        mStatusText->setText(getString("ReplaceFinished"));
        mStartBtn->setEnabled(true);
        mRefreshBtn->setEnabled(true);
        mSourceEditor->setEnabled(true);
        mTargetEditor->setEnabled(true);
        mEventTimer.stop();
        LL_INFOS() << "Inventory link replace finished." << LL_ENDL;
    }
    else
    {
        LLStringUtil::format_map_t args;
        args["NUM"] = llformat("%d", mRemainingItems);
        mStatusText->setText(getString("ItemsRemaining", args));
        LL_DEBUGS() << "Inventory link replace: " << mRemainingItems << " links remaining..." << LL_ENDL;
    }
}

void LLFloaterLinkReplace::failReplacement(PendingReplacement& state)
{
    state.phase = PendingReplacement::Phase::Failed;
    state.callback = NULL;
    mTerminalFailure = true;
    mAdmissionPaused = true;
    mEventTimer.stop();
    mStartBtn->setEnabled(false);
    mRefreshBtn->setEnabled(true);
    try
    {
        mStatusText->setText(std::string("Replacement needs review"));
        LLSD args;
        args["MESSAGE"] = "Link replacement did not confirm an accepted step. Review inventory before starting another replacement.";
        LLNotificationsUtil::add("GenericAlert",args);
    }
    catch (const std::bad_alloc&) {}
}

void LLFloaterLinkReplace::pauseAdmission(const LLAdmission& admission)
{
    mAdmissionPaused = true;
    mEventTimer.stop();
    mStartBtn->setEnabled(true); // explicit resume retains the current source/phase
    inventory_operation_admitted(admission);
}

bool LLFloaterLinkReplace::keepAdmission(const LLAdmission& admission,PendingReplacement& state)
{
    if (admission.accepted())
    {
        state.allocationFailures = 0;
        mSourceAllocationFailures = 0;
        return true;
    }
    if (admission.code() == LLAdmission::Code::Busy) return false;
    if (admission.code() == LLAdmission::Code::AllocationDeferred && ++state.allocationFailures < 3) return false;
    pauseAdmission(admission);
    return false;
}

void LLFloaterLinkReplace::continueReplacements()
{
    U32 budget = (std::max)(1U,(std::min)(mBatchSize,U32(MAX_PENDING_REPLACEMENTS)));
    for (auto current = mPendingReplacements.begin(); current != mPendingReplacements.end();)
    {
        auto state = current->second;
        if (state->phase == PendingReplacement::Phase::Done)
        {
            current = mPendingReplacements.erase(current);
            continue;
        }
        ++current;
        if (!budget || mAdmissionPaused) return;
        if (state->phase == PendingReplacement::Phase::Reorder)
        {
            --budget;
            LLAppearanceMgr::getInstance()->updateClothingOrderingInfo(state->folderId);
            state->phase = PendingReplacement::Phase::Done;
            decreaseOpenItemCount();
            mEventTimer.start(); // retire the completed slot next turn
            continue;
        }
        if (state->phase == PendingReplacement::Phase::ClearDescriptions || state->phase == PendingReplacement::Phase::RemoveOld)
        {
            const auto* old = gInventory.getItem(state->oldId);
            const auto* created = gInventory.getItem(state->newLinkId);
            if (!created || created->getLinkedUUID() != state->targetId || created->getParentUUID() != state->parentId)
            { failReplacement(*state); return; }
            if (!gInventory.getItem(state->targetId) || (old && (old->getLinkedUUID() != state->sourceTargetId || old->getParentUUID() != state->parentId)))
            { pauseAdmission(LLAdmission::refused(LLAdmission::Code::Unavailable)); return; }
            if (!old)
            {
                state->phase = state->ordering ? PendingReplacement::Phase::Reorder : PendingReplacement::Phase::Done;
                if (state->phase == PendingReplacement::Phase::Done) decreaseOpenItemCount();
                mEventTimer.start();
                continue;
            }
        }
        if (state->phase == PendingReplacement::Phase::ClearDescriptions)
        {
            LLInventoryModel::item_array_t items;
            LLInventoryModel::cat_array_t cats;
            LLLinkedItemIDMatches matches(state->targetId);
            gInventory.collectDescendentsIf(state->folderId,cats,items,LLInventoryModel::EXCLUDE_TRASH,matches);
            std::sort(items.begin(),items.end(),[](const auto& left,const auto& right) { return left->getUUID() < right->getUUID(); });
            bool remaining = false;
            for (const auto& item : items)
            {
                if (!(state->descriptionCursor < item->getUUID()) || item->getActualDescription().empty() ||
                    (item->getType() != LLAssetType::AT_BODYPART && item->getType() != LLAssetType::AT_OBJECT && item->getType() != LLAssetType::AT_GESTURE)) continue;
                if (!budget) { remaining = true; break; }
                LLSD updates; updates["desc"] = "";
                --budget;
                if (!keepAdmission(update_inventory_item(item->getUUID(),updates,LLPointer<LLInventoryCallback>(NULL)),*state))
                { remaining = true; break; }
                state->descriptionCursor = item->getUUID(); // never replay the accepted prefix
            }
            if (remaining) continue;
            state->phase = PendingReplacement::Phase::RemoveOld;
        }
        if (state->phase == PendingReplacement::Phase::RemoveOld && budget)
        {
            if (!state->callback)
                state->callback = new LLLinkReplaceOnceCallback(boost::bind(&LLFloaterLinkReplace::itemRemovedCallback,
                    getDerivedHandle<LLFloaterLinkReplace>(),state->oldId,state->generation,state->ordering ? state->folderId : LLUUID::null));
            --budget;
            if (keepAdmission(remove_inventory_object(state->oldId,state->callback),*state))
            {
                if (state->phase == PendingReplacement::Phase::RemoveOld) state->phase = PendingReplacement::Phase::AwaitRemoval;
                state->callback = NULL;
            }
        }
    }
}

bool LLFloaterLinkReplace::tick()
{
    if (mAdmissionPaused) return false;
    try
    {
        continueReplacements();
        if (mAdmissionPaused) return false;
        LLInventoryModel::item_array_t batch;
        const U32 limit = (std::max)(1U,(std::min)(mBatchSize,U32(MAX_PENDING_REPLACEMENTS)));
        for (auto source = mRemainingInventoryItems.rbegin(); source != mRemainingInventoryItems.rend() && batch.size() < limit; ++source)
            batch.push_back(*source);
        processBatch(batch);
        if (mRemainingInventoryItems.empty() && mPendingReplacements.empty()) mEventTimer.stop();
    }
    catch (const std::bad_alloc&)
    {
        if (++mSourceAllocationFailures >= 3)
            pauseAdmission(LLAdmission::refused(LLAdmission::Code::AllocationDeferred));
    }
    return false;
}

void LLFloaterLinkReplace::processBatch(LLInventoryModel::item_array_t items)
{
    if (items.empty()) return;
    const auto* target = gInventory.getItem(mActiveTarget);
    if (!target) { pauseAdmission(LLAdmission::refused(LLAdmission::Code::Unavailable)); return; }
    const LLUUID cof = gInventory.findCategoryUUIDForType(LLFolderType::FT_CURRENT_OUTFIT);
    const LLUUID outfits = gInventory.findCategoryUUIDForType(LLFolderType::FT_MY_OUTFITS);
    for (const auto& source : items)
    {
        const LLUUID id = source->getUUID();
        if (source->getParentUUID() == cof)
        {
            mRemainingInventoryItems.erase(std::remove_if(mRemainingInventoryItems.begin(),mRemainingInventoryItems.end(),
                [&](const auto& item){ return item->getUUID() == id; }),mRemainingInventoryItems.end());
            decreaseOpenItemCount();
            continue;
        }
        auto found = mPendingReplacements.find(id);
        if (found == mPendingReplacements.end())
        {
            if (mPendingReplacements.size() == MAX_PENDING_REPLACEMENTS) return;
            auto state = std::make_shared<PendingReplacement>();
            state->oldId = id; state->targetId = target->getUUID();
            state->sourceTargetId = source->getLinkedUUID();
            state->parentId = source->getParentUUID();
            const bool outfit = gInventory.isObjectDescendentOf(source->getParentUUID(),outfits);
            state->folderId = outfit ? source->getParentUUID() : LLUUID::null;
            state->ordering = (outfit && source->getType() == LLAssetType::AT_CLOTHING) || target->getType() == LLAssetType::AT_CLOTHING;
            state->description = outfit && target->getType() != LLAssetType::AT_CLOTHING;
            found = mPendingReplacements.emplace(id,std::move(state)).first;
        }
        auto state = found->second;
        if (state->phase != PendingReplacement::Phase::OfferLink) continue;
        if (!state->callback)
            state->callback = new LLLinkReplaceOnceCallback(boost::bind(&LLFloaterLinkReplace::linkCreatedCallback,
                getDerivedHandle<LLFloaterLinkReplace>(),id,state->generation,_1));
        LLInventoryObject::const_object_list_t objects;
        objects.push_back(LLConstPointer<LLInventoryObject>(target));
        if (!keepAdmission(link_inventory_array(source->getParentUUID(),objects,state->callback),*state)) return;
        if (state->phase == PendingReplacement::Phase::OfferLink) state->phase = PendingReplacement::Phase::AwaitLink;
        state->callback = NULL;
        mRemainingInventoryItems.erase(std::remove_if(mRemainingInventoryItems.begin(),mRemainingInventoryItems.end(),
            [&](const auto& item){ return item->getUUID() == id; }),mRemainingInventoryItems.end());
    }
}


//////////////////////////////////////////////////////////////////////////////
// LLInventoryLinkReplaceDropTarget

static LLDefaultChildRegistry::Register<LLInventoryLinkReplaceDropTarget> r("inventory_link_replace_drop_target");

bool LLInventoryLinkReplaceDropTarget::handleDragAndDrop(S32 x, S32 y, MASK mask, bool drop,
                                                           EDragAndDropType cargo_type,
                                                           void* cargo_data,
                                                           EAcceptance* accept,
                                                           std::string& tooltip_msg)
{
    LLInventoryItem* item = (LLInventoryItem*)cargo_data;

    if (cargo_type >= DAD_TEXTURE && cargo_type <= DAD_LINK &&
        item && item->getActualType() != LLAssetType::AT_LINK_FOLDER && item->getType() != LLAssetType::AT_CATEGORY &&
        (
            LLAssetType::lookupCanLink(item->getType()) ||
            (item->getType() == LLAssetType::AT_LINK && !gInventory.getObject(item->getLinkedUUID())) // Broken Link!
        ))
    {
        if (drop)
        {
            setItem(item);
            if (!mDADSignal.empty())
            {
                mDADSignal(mItemID);
            }
        }
        else
        {
            *accept = ACCEPT_YES_SINGLE;
        }
    }
    else
    {
        *accept = ACCEPT_NO;
    }

    return true;
}

void LLInventoryLinkReplaceDropTarget::setItem(LLInventoryItem* item)
{
    if (item)
    {
        mItemID = item->getLinkedUUID();
        setText(item->getName());
    }
    else
    {
        mItemID.setNull();
        setText(LLStringExplicit(""));
    }
}
