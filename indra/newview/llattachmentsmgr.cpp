/**
 * @file llattachmentsmgr.cpp
 * @brief Manager for initiating attachments changes on the viewer
 *
 * $LicenseInfo:firstyear=2004&license=viewerlgpl$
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
#include "llappviewer.h" // gDisconnected
#include "llattachmentsmgr.h"

#include "llvoavatarself.h"
#include "llagent.h"
#include "llappearancemgr.h"
#include "llinventorymodel.h"
#include "llstartup.h"
#include "lltooldraganddrop.h" // pack_permissions_slam
#include "llviewerinventory.h"
#include "llviewerregion.h"
#include "message.h"
#include "llnotificationsutil.h"
// [RLVa:KB] - Checked: 2011-05-22 (RLVa-1.3.1a)
#include "rlvactions.h"
#include "rlvlocks.h"
// [/RLVa:KB]

const F32 COF_LINK_BATCH_TIME = 5.0F;
const F32 MAX_ATTACHMENT_REQUEST_LIFETIME = 30.0F;
const F32 MIN_RETRY_REQUEST_TIME = 5.0F;

// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-3.7
class LLRegisterAttachmentCallback : public LLRequestServerAppearanceUpdateOnDestroy
{
public:
    LLRegisterAttachmentCallback()
        : LLRequestServerAppearanceUpdateOnDestroy()
    {
    }

    ~LLRegisterAttachmentCallback() override
    {
    }

    void fire(const LLUUID& idItem) override
    {
        LLAttachmentsMgr::instance().onRegisterAttachmentComplete(idItem);
        LLRequestServerAppearanceUpdateOnDestroy::fire(idItem);
    }
};
// [/SL:KB]

LLAttachmentsMgr::LLAttachmentsMgr():
    mAttachmentRequests("attach",MIN_RETRY_REQUEST_TIME),
    mDetachRequests("detach",MIN_RETRY_REQUEST_TIME)
//  ,  mQuestionableCOFLinks("badcof",MAX_BAD_COF_TIME)
{
}

LLAttachmentsMgr::~LLAttachmentsMgr()
{
}

LLAdmission LLAttachmentsMgr::tryAddAttachmentRequest(const LLUUID& item_id,
    U8 attachment_pt, bool add, bool rlv_force) try
{
    if (gDisconnected || LLApp::isExiting()) return LLAdmission::refused(LLAdmission::Code::Closed);
    const auto source = gInventory.getItem(item_id);
    if (!source) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    const LLUUID base = source->getLinkedUUID();
    const auto item = gInventory.getItem(base);
    if (!item) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    AttachmentsInfo info;
    info.mItemID = base;
    info.mAttachmentPt = attachment_pt;
    info.mAdd = add;
    info.mWatchdogAdd = add;
    info.mRlvForce = rlv_force;
    if (RlvActions::isRlvEnabled() && !rlv_force
        && gRlvAttachmentLocks.hasLockedAttachmentPoint(RLV_LOCK_ANY)
        && gAgentWearables.areInitialAttachmentsRequested())
    {
        LLViewerJointAttachment* point = nullptr;
        const auto mask = gRlvAttachmentLocks.canAttach(item, &point);
        if ((add && !(mask & RLV_WEAR_ADD)) || (!add && !(mask & RLV_WEAR_REPLACE)))
            return LLAdmission::refused(LLAdmission::Code::Unsupported);
        if (!attachment_pt && point) info.mAttachmentPt = RlvAttachPtLookup::getAttachPointIndex(point);
        info.mNeedsWatchdog = true;
        info.mWatchdogAdd = add;
        info.mAdd = true;
    }
    if (const auto pending = mPendingAttachments.find(base))
    {
        if (pending->mAttachmentPt == info.mAttachmentPt && pending->mAdd == info.mAdd
            && pending->mWatchdogAdd == info.mWatchdogAdd && pending->mRlvForce == info.mRlvForce)
            return LLAdmission::admitted(base); // same retained intent, never another send
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    if (mPendingAttachments.retainedSize() == attachments_vec_t::CAPACITY
        || mAttachmentRequests.size() >= attachments_vec_t::CAPACITY)
        return LLAdmission::refused(LLAdmission::Code::Busy);
    // Timestamp allocation is before the fixed-record acceptance boundary.
    // Nothing, including the RLVa watchdog, has been mutated on allocation refusal.
    const auto previous = mAttachmentRequests.find(base);
    const bool existed = previous != mAttachmentRequests.end();
    const LLTimer before = existed ? previous->second : LLTimer();
    auto inserted = mAttachmentRequests.try_emplace(base, LLTimer());
    inserted.first->second = LLTimer();
    if (!mPendingAttachments.push_back(info))
    {
        if (existed) inserted.first->second = before;
        else mAttachmentRequests.erase(inserted.first);
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    // Accepted fixed state owns any deferred watchdog setup. A failure after
    // this point cannot be returned as an unsent operation to the caller.
    return LLAdmission::admitted(base);
}
catch (const std::bad_alloc&)
{
    return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
}

void LLAttachmentsMgr::addAttachmentRequest(const LLUUID& item_id, U8 attachment_pt,
    bool add, bool rlv_force)
{
    const auto result = tryAddAttachmentRequest(item_id, attachment_pt, add, rlv_force);
    if (!result.accepted())
    {
        // No alert: at login the outfit load requests every worn attachment, and a request for
        // one already pending (Busy) or not yet in the local inventory (Unavailable) is
        // harmless; 1.5 skipped them silently. The source item is unchanged either way.
        try
        {
            LL_WARNS("Avatar") << "Attachment request not submitted (code " << int(result.code()) << ") for item "
                               << item_id << "; source item unchanged" << LL_ENDL;
        }
        catch (const std::bad_alloc&) {}
    }
}

void LLAttachmentsMgr::onAttachmentRequested(const LLUUID& item_id)
{
// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-3.7
    if (item_id.isNull())
        return;
// [/SL:KB]

    LLViewerInventoryItem *item = gInventory.getItem(item_id);
    LL_DEBUGS("Avatar") << "ATT attachment was requested "
                        << (item ? item->getName() : "UNKNOWN") << " id " << item_id << LL_ENDL;
    mAttachmentRequests.addTime(item_id);
}

// static
void LLAttachmentsMgr::onIdle(void *)
{
    LLAttachmentsMgr::instance().onIdle();
}

void LLAttachmentsMgr::onIdle()
{
    // Make sure we got a region before trying anything else
    if( !gAgent.getRegion() )
    {
        return;
    }

    if (LLApp::isExiting())
    {
        return;
    }

    requestPendingAttachments();

    linkRecentlyArrivedAttachments();

    expireOldAttachmentRequests();

    expireOldDetachRequests();

//  checkInvalidCOFLinks();

    spamStatusInfo();
}

void LLAttachmentsMgr::requestPendingAttachments()
{
    if (mPendingAttachments.size())
    {
        requestAttachments(mPendingAttachments);
    }
}

// Send request(s) for a group of attachments. As coded, this can
// request at most 40 attachments and the rest will be
// ignored. Currently the max attachments per avatar is 38, so the 40
// limit should not be hit in practice.
void LLAttachmentsMgr::resumeAttachmentRequest(U64 token, bool resume)
{
    if (auto info = mPendingAttachments.queued(token))
    {
        info->mPaused = !resume;
        info->mDeferrals = 0;
        info->mNext = 0;
    }
}

void LLAttachmentsMgr::pauseAttachmentRequest(AttachmentsInfo& info, bool uncertain)
{
    info.mPaused = true;
    try
    {
        LLSD args;
        args["MESSAGE"] = uncertain
            ? "Attachment send outcome is uncertain; that prefix is retained and will not be resent. Yes resumes only the unsent entries; Cancel keeps them paused."
            : "Attachment request paused before submission. Original item and request are retained. Yes resumes the unsent request; Cancel keeps it paused.";
        LLNotificationsUtil::add("GenericAlertYesCancel", args, LLSD(),
            [token = info.mToken](const LLSD& notification, const LLSD& response)
            {
                if (!LLApp::isExiting()) LLAttachmentsMgr::instance().resumeAttachmentRequest(token,
                    LLNotificationsUtil::getSelectedOption(notification, response) == 0);
                return false;
            });
    }
    catch (const std::bad_alloc&)
    {
        try { LL_WARNS("Avatar") << "Attachment source retained; notification deferred" << LL_ENDL; }
        catch (const std::bad_alloc&) {}
    }
}

bool LLAttachmentsMgr::prepareAttachmentRequest(AttachmentsInfo& info)
{
    if (info.mPaused || info.mNext > LLTimer::getTotalSeconds()) return false;
    if (!info.mNeedsWatchdog) return true;
    const auto item = gInventory.getItem(info.mItemID);
    if (!item) { pauseAttachmentRequest(info, false); return false; }
    try
    {
        // This is local RLVa bookkeeping after fixed source ownership. It is
        // completed before sending; allocation refusal cannot lose the write.
        RlvAttachmentLockWatchdog::instance().onWearAttachment(item,
            info.mWatchdogAdd ? RLV_WEAR_ADD : RLV_WEAR_REPLACE);
        info.mNeedsWatchdog = false;
        info.mDeferrals = 0;
        return true;
    }
    catch (const std::bad_alloc&)
    {
        if (++info.mDeferrals < 3) info.mNext = LLTimer::getTotalSeconds() + 0.1;
        else pauseAttachmentRequest(info, false);
        return false;
    }
}

void LLAttachmentsMgr::requestAttachments(attachments_vec_t& requests)
{
    if (!gAgent.getRegion() || gDisconnected || LLApp::isExiting()) return;
    const size_t count = llmin(requests.size(), size_t(5));
    if (!count) return;
    LLUUID compound;
    compound.generate();
    LLMessageSystem* msg = gMessageSystem;
    size_t remaining = count;
    while (remaining)
    {
        const size_t packet_count = llmin(remaining, size_t(4));
        for (size_t index = 0; index < packet_count; ++index)
            if (!prepareAttachmentRequest(requests.at(index))) return;
        try
        {
            msg->newMessageFast(_PREHASH_RezMultipleAttachmentsFromInv);
            msg->nextBlockFast(_PREHASH_AgentData);
            msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
            msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
            msg->nextBlockFast(_PREHASH_HeaderData);
            msg->addUUIDFast(_PREHASH_CompoundMsgID, compound);
            msg->addU8Fast(_PREHASH_TotalObjects, (U8)count);
            msg->addBOOLFast(_PREHASH_FirstDetachAll, false);
            for (size_t index = 0; index < packet_count; ++index)
            {
                const auto& info = requests.at(index);
                const auto item = gInventory.getItem(info.mItemID);
                if (!item) { pauseAttachmentRequest(requests.front(), false); return; }
                S32 point = info.mAttachmentPt;
                if (info.mAdd) point |= ATTACHMENT_ADD;
                msg->nextBlockFast(_PREHASH_ObjectData);
                msg->addUUIDFast(_PREHASH_ItemID, item->getLinkedUUID());
                msg->addUUIDFast(_PREHASH_OwnerID, item->getPermissions().getOwner());
                msg->addU8Fast(_PREHASH_AttachmentPt, point);
                pack_permissions_slam(msg, item->getFlags(), item->getPermissions());
                msg->addStringFast(_PREHASH_Name, item->getName());
                msg->addStringFast(_PREHASH_Description, item->getDescription());
            }
        }
        catch (const std::bad_alloc&)
        {
            // No send call was entered. Keep the entire packet's source prefix.
            auto& front = requests.front();
            if (++front.mDeferrals < 3) front.mNext = LLTimer::getTotalSeconds() + 0.1;
            else pauseAttachmentRequest(front, false);
            return;
        }
        bool uncertain = false;
        try { uncertain = msg->sendReliable(gAgent.getRegion()->getHost()) <= 0; }
        catch (const std::bad_alloc&) { uncertain = true; }
        // sendReliable may already have transferred ownership before throwing.
        // Retire the whole packet from the unsent FIFO exactly once; fixed
        // submitted/uncertain credit is held until an actual arrival is observed.
        for (size_t index = 0; index < packet_count; ++index)
        {
            if (uncertain) requests.uncertain_front();
            else requests.pop_front();
        }
        remaining -= packet_count;
        if (uncertain)
        {
            try { LL_WARNS("Avatar") << "Attachment send outcome uncertain; fixed request records retained, no replay" << LL_ENDL; }
            catch (const std::bad_alloc&) {}
            if (!requests.empty()) pauseAttachmentRequest(requests.front(), true);
            return;
        }
    }
}

void LLAttachmentsMgr::linkRecentlyArrivedAttachments()
{
    if (mRecentlyArrivedAttachments.size())
    {
 // [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-3.7
        if (!LLAppearanceMgr::instance().getAttachmentInvLinkEnable())
        {
            return;
        }
// [/SL:KB]

        // One or more attachments have arrived but have not yet been
        // processed for COF links
        if (mAttachmentRequests.empty())
        {
            // Not waiting for any more.
            LL_DEBUGS("Avatar") << "ATT all pending attachments have arrived after "
                                << mCOFLinkBatchTimer.getElapsedTimeF32() << " seconds" << LL_ENDL;
        }
        else if (mCOFLinkBatchTimer.getElapsedTimeF32() > COF_LINK_BATCH_TIME)
        {
            LL_DEBUGS("Avatar") << "ATT " << mAttachmentRequests.size()
                                << " pending attachments have not arrived, but wait time exceeded" << LL_ENDL;
        }
        else
        {
            return;
        }

        if (LLAppearanceMgr::instance().getCOFVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN)
        {
            // Wait for cof to load
            LL_DEBUGS_ONCE("Avatar") << "Received atachments, but cof isn't loaded yet, postponing processing" << LL_ENDL;
            return;
        }

        LL_DEBUGS("Avatar") << "ATT checking COF linkability for " << mRecentlyArrivedAttachments.size()
                            << " recently arrived items" << LL_ENDL;

        uuid_vec_t ids_to_link;
        for (std::set<LLUUID>::iterator it = mRecentlyArrivedAttachments.begin();
             it != mRecentlyArrivedAttachments.end(); ++it)
        {
            if (isAgentAvatarValid() &&
                gAgentAvatarp->isWearingAttachment(*it) &&
                !gAgentAvatarp->getWornAttachment(*it)->isTempAttachment() && // Don't link temp attachments in COF!
                !LLAppearanceMgr::instance().isLinkedInCOF(*it))
            {
                LLUUID item_id = *it;
                LLViewerInventoryItem *item = gInventory.getItem(item_id);
                LL_DEBUGS("Avatar") << "ATT adding COF link for attachment "
                                    << (item ? item->getName() : "UNKNOWN") << " " << item_id << LL_ENDL;
                ids_to_link.push_back(item_id);
            }
        }
        if (ids_to_link.size())
        {
// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-3.7
            LLPointer<LLInventoryCallback> cb = new LLRegisterAttachmentCallback();
            std::set<LLUUID> not_admitted;
            for (const LLUUID& idAttach : ids_to_link)
            {
                if (std::find(mPendingAttachLinks.begin(), mPendingAttachLinks.end(), idAttach) == mPendingAttachLinks.end())
                {
                    // #1771: only an admitted link is pending. A refused one
                    // was never sent, so it stays in the arrived set and is
                    // offered again on the next pass instead of being lost.
                    const auto status = LLAppearanceMgr::instance().tryAddCOFItemLink(idAttach, cb);
                    if (status.accepted())
                        mPendingAttachLinks.insert(idAttach);
                    else if (status.retryLater())
                        not_admitted.insert(idAttach);
                    else
                        inventory_operation_admitted(status);
                }
            }
            mRecentlyArrivedAttachments.swap(not_admitted);
            return;
// [/SL:KB]
//            LLPointer<LLInventoryCallback> cb = new LLRequestServerAppearanceUpdateOnDestroy();
//            for (uuid_vec_t::const_iterator uuid_it = ids_to_link.begin();
//                 uuid_it != ids_to_link.end(); ++uuid_it)
//            {
//                LLAppearanceMgr::instance().addCOFItemLink(*uuid_it, cb);
//            }
        }
        mRecentlyArrivedAttachments.clear();
    }
}

// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-2.2
bool LLAttachmentsMgr::getPendingAttachments(std::set<LLUUID>& ids) const
{
    ids.clear();

    // Returns the union of the LL maintained list of attachments that are waiting for link creation and our maintained list of attachments that are pending link creation
    set_union(mRecentlyArrivedAttachments.begin(), mRecentlyArrivedAttachments.end(), mPendingAttachLinks.begin(), mPendingAttachLinks.end(), std::inserter(ids, ids.begin()));

    return !ids.empty();
}

void LLAttachmentsMgr::clearPendingAttachmentLink(const LLUUID& idItem)
{
    mPendingAttachLinks.erase(idItem);
}

void LLAttachmentsMgr::onRegisterAttachmentComplete(const LLUUID& idAttachLink)
{
    const LLViewerInventoryItem* pAttachLink = gInventory.getItem(idAttachLink);
    if (!pAttachLink)
        return;

    const LLUUID& idAttachBase = pAttachLink->getLinkedUUID();

    // Remove the attachment from the pending list
    clearPendingAttachmentLink(idAttachBase);

    // It may have been detached already in which case we should remove the COF link
    if ( (isAgentAvatarValid()) && (!gAgentAvatarp->isWearingAttachment(idAttachBase)) )
    {
        LLAppearanceMgr::instance().removeCOFItemLinks(idAttachBase, NULL, true);
    }
}
// [/SL:KB]

LLAttachmentsMgr::LLItemRequestTimes::LLItemRequestTimes(const std::string& op_name, F32 timeout):
    mOpName(op_name),
    mTimeout(timeout)
{
}

void LLAttachmentsMgr::LLItemRequestTimes::addTime(const LLUUID& inv_item_id)
{
    LLInventoryItem *item = gInventory.getItem(inv_item_id);
    LL_DEBUGS("Avatar") << "ATT " << mOpName << " adding request time " << (item ? item->getName() : "UNKNOWN") << " " << inv_item_id << LL_ENDL;
    LLTimer current_time;
    (*this)[inv_item_id] = current_time;
}

void LLAttachmentsMgr::LLItemRequestTimes::removeTime(const LLUUID& inv_item_id)
{
    LLInventoryItem *item = gInventory.getItem(inv_item_id);
    auto remove_count = (*this).erase(inv_item_id);
    if (remove_count)
    {
        LL_DEBUGS("Avatar") << "ATT " << mOpName << " removing request time "
                            << (item ? item->getName() : "UNKNOWN") << " " << inv_item_id << LL_ENDL;
    }
}

bool LLAttachmentsMgr::LLItemRequestTimes::getTime(const LLUUID& inv_item_id, LLTimer& timer) const
{
    std::map<LLUUID,LLTimer>::const_iterator it = (*this).find(inv_item_id);
    if (it != (*this).end())
    {
        timer = it->second;
        return true;
    }
    return false;
}

bool LLAttachmentsMgr::LLItemRequestTimes::wasRequestedRecently(const LLUUID& inv_item_id) const
{
    LLTimer request_time;
    if (getTime(inv_item_id, request_time))
    {
        F32 request_time_elapsed = request_time.getElapsedTimeF32();
        return request_time_elapsed < mTimeout;
    }
    else
    {
        return false;
    }
}

// If we've been waiting for an attachment a long time, we want to
// forget the request, because if the request is invalid (say the
// object does not exist), the existence of a request that never goes
// away will gum up the COF batch logic, causing it to always wait for
// the timeout. Expiring a request means if the item does show up
// late, the COF link request may not get properly batched up, but
// behavior will be no worse than before we had the batching mechanism
// in place; the COF link will still be created, but extra
// requestServerAppearanceUpdate() calls may occur.
void LLAttachmentsMgr::expireOldAttachmentRequests()
{
    for (std::map<LLUUID,LLTimer>::iterator it = mAttachmentRequests.begin();
         it != mAttachmentRequests.end(); )
    {
        std::map<LLUUID,LLTimer>::iterator curr_it = it;
        ++it;
        if (curr_it->second.getElapsedTimeF32() > MAX_ATTACHMENT_REQUEST_LIFETIME)
        {
            LLInventoryItem *item = gInventory.getItem(curr_it->first);
            LL_WARNS("Avatar") << "ATT expiring request for attachment "
                                << (item ? item->getName() : "UNKNOWN") << " item_id " << curr_it->first
                                << " after " << MAX_ATTACHMENT_REQUEST_LIFETIME << " seconds" << LL_ENDL;
            mAttachmentRequests.erase(curr_it);
        }
    }
}

void LLAttachmentsMgr::expireOldDetachRequests()
{
    for (std::map<LLUUID,LLTimer>::iterator it = mDetachRequests.begin();
         it != mDetachRequests.end(); )
    {
        std::map<LLUUID,LLTimer>::iterator curr_it = it;
        ++it;
        if (curr_it->second.getElapsedTimeF32() > MAX_ATTACHMENT_REQUEST_LIFETIME)
        {
            LLInventoryItem *item = gInventory.getItem(curr_it->first);
            LL_WARNS("Avatar") << "ATT expiring request for detach "
                                << (item ? item->getName() : "UNKNOWN") << " item_id " << curr_it->first
                                << " after " << MAX_ATTACHMENT_REQUEST_LIFETIME << " seconds" << LL_ENDL;
            mDetachRequests.erase(curr_it);
        }
    }
}

// When an attachment arrives, we want to stop waiting for it, and add
// it to the set of recently arrived items.
void LLAttachmentsMgr::onAttachmentArrived(const LLUUID& inv_item_id)
{
    LLTimer timer;
    bool expected = mAttachmentRequests.getTime(inv_item_id, timer);
    if (!expected && LLStartUp::getStartupState() > STATE_WEARABLES_WAIT)
    {
        LLInventoryItem *item = gInventory.getItem(inv_item_id);
        LL_WARNS() << "ATT Attachment was unexpected or arrived after " << MAX_ATTACHMENT_REQUEST_LIFETIME << " seconds: "
                   << (item ? item->getName() : "UNKNOWN") << " id " << inv_item_id << LL_ENDL;
    }
    mPendingAttachments.complete(inv_item_id);
    mAttachmentRequests.removeTime(inv_item_id);
    if (expected && mAttachmentRequests.empty())
    {
        // mAttachmentRequests just emptied out
        LL_DEBUGS("Avatar") << "ATT all active attachment requests have completed" << LL_ENDL;
    }
    if (mRecentlyArrivedAttachments.empty())
    {
        // Start the timer for sending off a COF link batch.
        mCOFLinkBatchTimer.reset();
    }
    mRecentlyArrivedAttachments.insert(inv_item_id);
}

void LLAttachmentsMgr::onDetachRequested(const LLUUID& inv_item_id)
{
    mDetachRequests.addTime(inv_item_id);
}

void LLAttachmentsMgr::onDetachCompleted(const LLUUID& inv_item_id)
{
// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-2.2
    // (mRecentlyArrivedAttachments doesn't need pruning since it'll check the attachment is actually worn before linking)
    clearPendingAttachmentLink(inv_item_id);
// [/SL:KB]

    LLTimer timer;
    LLInventoryItem *item = gInventory.getItem(inv_item_id);
    if (mDetachRequests.getTime(inv_item_id, timer))
    {
        LL_DEBUGS("Avatar") << "ATT detach completed after " << timer.getElapsedTimeF32()
                            << " seconds for " << (item ? item->getName() : "UNKNOWN") << " " << inv_item_id << LL_ENDL;
        mDetachRequests.removeTime(inv_item_id);
        if (mDetachRequests.empty())
        {
            LL_DEBUGS("Avatar") << "ATT all detach requests have completed" << LL_ENDL;
        }
    }
    else if (!LLApp::isExiting())
    {
        LL_WARNS() << "ATT unexpected detach for "
                   << (item ? item->getName() : "UNKNOWN") << " id " << inv_item_id << LL_ENDL;
    }
    else
    {
        LL_DEBUGS("Avatar") << "ATT detach on shutdown for " << (item ? item->getName() : "UNKNOWN") << " " << inv_item_id << LL_ENDL;
    }

//    LL_DEBUGS("Avatar") << "ATT detached item flagging as questionable for COF link checking "
//                        << (item ? item->getName() : "UNKNOWN") << " id " << inv_item_id << LL_ENDL;
//    mQuestionableCOFLinks.addTime(inv_item_id);
}

bool LLAttachmentsMgr::isAttachmentStateComplete() const
{
// [SL:KB] - Patch: Appearance-Misc | Checked: Catznip-4.3
    return  mPendingAttachments.retainedSize() == 0
        && mAttachmentRequests.empty()
        && mDetachRequests.empty()
        && mRecentlyArrivedAttachments.empty()
        && mPendingAttachLinks.empty();
// [/SL:KB]
//    return  mPendingAttachments.empty()
//        && mAttachmentRequests.empty()
//        && mDetachRequests.empty()
//        && mRecentlyArrivedAttachments.empty()
//        && mQuestionableCOFLinks.empty();
}

// Check for attachments that are (a) linked in COF and (b) not
// attached to the avatar.  This is a rotten function to have to
// include, because it runs the risk of either repeatedly spamming out
// COF link removals if they're failing for some reason, or getting
// into a tug of war with some other sequence of events that's in the
// process of adding the attachment in question. However, it's needed
// because we have no definitive source of authority for what things
// are actually supposed to be attached. Scripts, run on the server
// side, can remove an attachment without our expecting it. If this
// happens to an attachment that's just been added, then the COF link
// creation may still be in flight, and we will have to delete the
// link after it shows up.
//
// Note that we only flag items for possible link removal if they have
// been previously detached. This means that an attachment failure
// will leave the link in the COF, where it will hopefully resolve
// correctly on relog.
//
// See related: MAINT-5070, MAINT-4409
//
//void LLAttachmentsMgr::checkInvalidCOFLinks()
//{
//  if (!gInventory.isInventoryUsable() || mQuestionableCOFLinks.empty())
//  {
//      return;
//  }
//  LLInventoryModel::cat_array_t cat_array;
//  LLInventoryModel::item_array_t item_array;
//  gInventory.collectDescendents(LLAppearanceMgr::instance().getCOF(),
//                                cat_array,item_array,LLInventoryModel::EXCLUDE_TRASH);
//  for (S32 i=0; i<item_array.size(); i++)
//  {
//      const LLViewerInventoryItem* inv_item = item_array.at(i).get();
//      const LLUUID& item_id = inv_item->getLinkedUUID();
//      if (inv_item->getType() == LLAssetType::AT_OBJECT)
//      {
//          LLTimer timer;
//          bool is_flagged_questionable = mQuestionableCOFLinks.getTime(item_id,timer);
//          bool is_wearing_attachment = isAgentAvatarValid() && gAgentAvatarp->isWearingAttachment(item_id);
//          if (is_wearing_attachment && is_flagged_questionable)
//          {
//              LL_DEBUGS("Avatar") << "ATT was flagged questionable but is now "
//                                  << (is_wearing_attachment ? "attached " : "")
//                                  <<"removing flag after "
//                                  << timer.getElapsedTimeF32() << " item "
//                                  << inv_item->getName() << " id " << item_id << LL_ENDL;
//              mQuestionableCOFLinks.removeTime(item_id);
//          }
//      }
//  }
//
//  for(LLItemRequestTimes::iterator it = mQuestionableCOFLinks.begin();
//      it != mQuestionableCOFLinks.end(); )
//  {
//      LLItemRequestTimes::iterator curr_it = it;
//      ++it;
//      const LLUUID& item_id = curr_it->first;
//      LLViewerInventoryItem *inv_item = gInventory.getItem(item_id);
//      if (curr_it->second.getElapsedTimeF32() > MAX_BAD_COF_TIME)
//      {
//          if (LLAppearanceMgr::instance().isLinkedInCOF(item_id))
//          {
//              LL_DEBUGS("Avatar") << "ATT Linked in COF but not attached or requested, deleting link after "
//                                  << curr_it->second.getElapsedTimeF32() << " seconds for "
//                                  << (inv_item ? inv_item->getName() : "UNKNOWN") << " id " << item_id << LL_ENDL;
//              LLAppearanceMgr::instance().removeCOFItemLinks(item_id);
//          }
//          mQuestionableCOFLinks.erase(curr_it);
//          continue;
//      }
//  }
//}

void LLAttachmentsMgr::spamStatusInfo()
{
#if 0
    static LLTimer spam_timer;
    const F32 spam_frequency = 100.0F;

    if (spam_timer.getElapsedTimeF32() > spam_frequency)
    {
        spam_timer.reset();

        LLInventoryModel::cat_array_t cat_array;
        LLInventoryModel::item_array_t item_array;
        gInventory.collectDescendents(LLAppearanceMgr::instance().getCOF(),
                                      cat_array,item_array,LLInventoryModel::EXCLUDE_TRASH);
        for (S32 i=0; i<item_array.size(); i++)
        {
            const LLViewerInventoryItem* inv_item = item_array.at(i).get();
            if (inv_item->getType() == LLAssetType::AT_OBJECT)
            {
                LL_DEBUGS("Avatar") << "item_id: " << inv_item->getUUID()
                                    << " linked_item_id: " << inv_item->getLinkedUUID()
                                    << " name: " << inv_item->getName()
                                    << " parent: " << inv_item->getParentUUID()
                                    << LL_ENDL;
            }
        }
    }
#endif
}

// [SL:KB] - Patch: Appearance-PhantomAttach | Checked: Catznip-5.0
void LLAttachmentsMgr::refreshAttachments()
{
    if (!isAgentAvatarValid())
        return;

    for (const auto& kvpAttachPt : gAgentAvatarp->mAttachmentPoints)
    {
        for (const LLViewerObject* pAttachObj : kvpAttachPt.second->mAttachedObjects)
        {
            const LLUUID& idItem = pAttachObj->getAttachmentItemID();
            if ( (mAttachmentRequests.wasRequestedRecently(idItem)) || (pAttachObj->isTempAttachment()) )
                continue;

            const auto result = tryAddAttachmentRequest(idItem, (U8)kvpAttachPt.first, true, true);
            if (!result.accepted())
            {
                LL_WARNS("Avatar") << "Attachment refresh paused before admission; worn source remains unchanged" << LL_ENDL;
                return;
            }
        }
    }
}
// [/SL:KB]
