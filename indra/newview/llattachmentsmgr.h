/**
 * @file llattachmentsmgr.h
 * @brief Batches up attachment requests and sends them all
 * in one message.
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

#ifndef LL_LLATTACHMENTSMGR_H
#define LL_LLATTACHMENTSMGR_H

#include "llsingleton.h"
#include "lladmission.h"
#include "lluuid.h"
#include <array>

//--------------------------------------------------------------------------------
// LLAttachmentsMgr
//
// This class manages batching up of requests at two stages of
// attachment rezzing.
//
// First, attachments requested to rez get saved in
// mPendingAttachments and sent as a single
// RezMultipleAttachmentsFromInv request. This batching is needed
// mainly because of weaknessing the UI element->inventory item
// handling, such that we don't always know when we are requesting
// multiple items. Now they just pile up and get swept into a single
// request during the idle loop.
//
// Second, after attachments arrive, we need to generate COF links for
// them. There are both efficiency and UI correctness reasons why it
// is better to request all the COF links at once and run a single
// callback after they all complete. Given the vagaries of the
// attachment system, there is no guarantee that we will get all the
// attachments we ask for, but we frequently do. So in the common case
// that all the desired attachments arrive fairly quickly, we generate
// a single batched request for COF links. If attachments arrive late
// or not at all, we will still issue COF link requests once a timeout
// value has been exceeded.
//
// To handle attachments that never arrive, we forget about requests
// that exceed a timeout value.
//--------------------------------------------------------------------------------
class LLAttachmentsMgr: public LLSingleton<LLAttachmentsMgr>
{
    LLSINGLETON(LLAttachmentsMgr);
    virtual ~LLAttachmentsMgr();

public:
    // Stores info for attachments that will be requested during idle.
    struct AttachmentsInfo
    {
        LLUUID mItemID;
        U8 mAttachmentPt = 0;
        bool mAdd = false;
        bool mNeedsWatchdog = false;
        bool mWatchdogAdd = false;
        bool mRlvForce = false;
        bool mPaused = false;
        U8 mDeferrals = 0;
        F64 mNext = 0;
        U64 mToken = 0;
    };
    // Fixed records include queued, submitted and uncertain requests. A send or
    // timeout never frees write ownership; an observed arrival releases it.
    class attachments_vec_t
    {
        enum class State { Empty, Queued, Submitted, Uncertain };
        struct Entry { AttachmentsInfo info; State state = State::Empty; };
    public:
        static constexpr size_t CAPACITY = 256;
        static constexpr size_t MAX_ID_BYTES = CAPACITY * sizeof(LLUUID);
        static constexpr size_t MAX_RECORD_BYTES = CAPACITY * (sizeof(Entry) + sizeof(size_t));
        size_t size() const noexcept { return mQueued; }
        bool empty() const noexcept { return mQueued == 0; }
        size_t retainedSize() const noexcept { return mRetained; }
        size_t idBytes() const noexcept { return mRetained * sizeof(LLUUID); }
        size_t retainedBytes() const noexcept { return mRetained * sizeof(Entry) + mQueued * sizeof(size_t); }
        AttachmentsInfo& front() { return at(0); }
        AttachmentsInfo& at(size_t index)
        { llassert(index < mQueued); return mEntries[mOrder[(mHead + index) % CAPACITY]].info; }
        [[nodiscard]] bool push_back(const AttachmentsInfo& info) noexcept
        {
            if (mRetained == CAPACITY || idBytes() + sizeof(LLUUID) > MAX_ID_BYTES
                || retainedBytes() + sizeof(Entry) + sizeof(size_t) > MAX_RECORD_BYTES) return false;
            for (size_t index = 0; index < CAPACITY; ++index)
            {
                auto& entry = mEntries[index];
                if (entry.state != State::Empty) continue;
                entry.info = info;
                entry.info.mToken = ++mGeneration;
                entry.state = State::Queued;
                mOrder[(mHead + mQueued) % CAPACITY] = index;
                ++mQueued;
                ++mRetained;
                return true;
            }
            return false;
        }
        void pop_front() noexcept { retireFront(State::Submitted); }
        void uncertain_front() noexcept { retireFront(State::Uncertain); }
        AttachmentsInfo* find(const LLUUID& id) noexcept
        { for (auto& entry : mEntries) if (entry.state != State::Empty && entry.info.mItemID == id) return &entry.info; return nullptr; }
        AttachmentsInfo* queued(U64 token) noexcept
        { for (auto& entry : mEntries) if (entry.state == State::Queued && entry.info.mToken == token) return &entry.info; return nullptr; }
        void complete(const LLUUID& id) noexcept
        {
            for (size_t index = 0; index < CAPACITY; ++index)
            {
                auto& entry = mEntries[index];
                if (entry.state == State::Empty || entry.info.mItemID != id) continue;
                if (entry.state == State::Queued)
                {
                    for (size_t position = 0; position < mQueued; ++position)
                    {
                        if (mOrder[(mHead + position) % CAPACITY] != index) continue;
                        for (size_t next = position + 1; next < mQueued; ++next)
                            mOrder[(mHead + next - 1) % CAPACITY] = mOrder[(mHead + next) % CAPACITY];
                        --mQueued;
                        break;
                    }
                }
                entry = Entry();
                --mRetained;
                return;
            }
        }
    private:
        void retireFront(State state) noexcept
        {
            llassert(mQueued != 0);
            mEntries[mOrder[mHead]].state = state;
            mHead = (mHead + 1) % CAPACITY;
            --mQueued;
        }
        std::array<Entry, CAPACITY> mEntries;
        std::array<size_t, CAPACITY> mOrder{};
        size_t mHead = 0, mQueued = 0, mRetained = 0;
        U64 mGeneration = 0;
    };

    // Accepted transfers one fixed ID/point/flags record; it is not server
    // completion. Refusal leaves the source untouched and invokes no callback.
    LLAdmission tryAddAttachmentRequest(const LLUUID& item_id, U8 attachment_pt,
                                       bool add, bool rlv_force = false);
    void resumeAttachmentRequest(U64 token, bool resume);

// [RLVa:KB] - Checked: 2010-09-13 (RLVa-1.2.1)
    void addAttachmentRequest(const LLUUID& item_id,
                              const U8 attachment_pt,
                              const bool add, const bool fRlvForce = false);
// [/RLVa:KB]
//  void addAttachmentRequest(const LLUUID& item_id,
//                              const U8 attachment_pt,
//                              const bool add);
    void onAttachmentRequested(const LLUUID& item_id);
    void requestAttachments(attachments_vec_t& attachment_requests);
    static void onIdle(void *);

    void onAttachmentArrived(const LLUUID& inv_item_id);

    void onDetachRequested(const LLUUID& inv_item_id);
    void onDetachCompleted(const LLUUID& inv_item_id);

    bool isAttachmentStateComplete() const;

// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-2.1
public:
    void clearPendingAttachmentLink(const LLUUID& idItem);
    bool getPendingAttachments(std::set<LLUUID>& ids) const;
    void refreshAttachments();
protected:
    void onRegisterAttachmentComplete(const LLUUID& idAttachLink);
    friend class LLRegisterAttachmentCallback;
// [/SL:KB]

private:

    class LLItemRequestTimes: public std::map<LLUUID,LLTimer>
    {
    public:
        LLItemRequestTimes(const std::string& op_name, F32 timeout);
        void addTime(const LLUUID& inv_item_id);
        void removeTime(const LLUUID& inv_item_id);
        bool wasRequestedRecently(const LLUUID& item_id) const;
        bool getTime(const LLUUID& inv_item_id, LLTimer& timer) const;

    private:
        F32 mTimeout;
        std::string mOpName;
    };

    void removeAttachmentRequestTime(const LLUUID& inv_item_id);
    void onIdle();
    void requestPendingAttachments();
    bool prepareAttachmentRequest(AttachmentsInfo& info);
    void pauseAttachmentRequest(AttachmentsInfo& info, bool uncertain);
    void linkRecentlyArrivedAttachments();
    void expireOldAttachmentRequests();
    void expireOldDetachRequests();
//    void checkInvalidCOFLinks();
    void spamStatusInfo();

    // Attachments that we are planning to rez but haven't requested from the server yet.
    attachments_vec_t mPendingAttachments;

    // Attachments that have been requested from server but have not arrived yet.
    LLItemRequestTimes mAttachmentRequests;

    // Attachments that have been requested to detach but have not gone away yet.
    LLItemRequestTimes mDetachRequests;

    // Attachments that have arrived but have not been linked in the COF yet.
    std::set<LLUUID> mRecentlyArrivedAttachments;
    LLTimer mCOFLinkBatchTimer;

// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-2.1
    // Attachments that have pending link creation
    std::set<LLUUID> mPendingAttachLinks;
// [/SL:KB]

//    // Attachments that are linked in the COF but may be invalid.
//  LLItemRequestTimes mQuestionableCOFLinks;
};

#endif
