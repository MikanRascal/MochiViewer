/**
 * @file llappearancemgr.cpp
 * @brief Manager for initiating appearance changes on the viewer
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

#include <boost/lexical_cast.hpp>
#include "llaccordionctrltab.h"
#include "llagent.h"
#include "llagentcamera.h"
#include "llagentwearables.h"
#include "llappearancelistener.h"
#include "llappearancemgr.h"
#include "slbridge.h"
#include "llattachmentsmgr.h"
#include "llcommandhandler.h"
#include "lleventtimer.h"
#include "llfloatersidepanelcontainer.h"
#include "llgesturemgr.h"
#include "llinventorybridge.h"
#include "llinventoryfunctions.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llinventoryobserver.h"
#include "llmd5.h"
#include "llnotificationsutil.h"
#include "llmd5.h"
#include "lloutfitobserver.h"
#include "lloutfitslist.h"
#include "llselectmgr.h"
#include "llsidepanelappearance.h"
#include "llviewerobjectlist.h"
#include "llvoavatar.h"
#include "llvoavatarself.h"
#include "llviewerregion.h"
#include "llwearablelist.h"
#include "llsdutil.h"
#include "llsdserialize.h"
#include "llhttpretrypolicy.h"
#include "llaisapi.h"
#include "llhttpsdhandler.h"
#include "llcorehttputil.h"
#include "llappviewer.h"
#include "llcoros.h"
#include "lleventcoro.h"
#include "lluiusage.h"
// [RLVa:KB] - Checked: 2011-05-22 (RLVa-1.3.1)
#include "rlvactions.h"
#include "rlvhandler.h"
#include "rlvhelper.h"
#include "rlvlocks.h"
// [/RLVa:KB]

#include "llavatarpropertiesprocessor.h"

LLAppearanceListener sAppearanceListener;

namespace
{
    const S32   BAKE_RETRY_MAX_COUNT = 5;
    const F32   BAKE_RETRY_TIMEOUT = 2.0F;
}

// *TODO$: LLInventoryCallback should be deprecated to conform to the new boost::bind/coroutine model.
// temp code in transition
void doAppearanceCb(LLPointer<LLInventoryCallback> cb, LLUUID id)
{
    if (cb.notNull())
        cb->fire(id);
}

std::string self_av_string()
{
    // On logout gAgentAvatarp can already be invalid
    return isAgentAvatarValid() ? gAgentAvatarp->avString() : "";
}

// RAII thingy to guarantee that a variable gets reset when the Setter
// goes out of scope.  More general utility would be handy - TODO:
// check boost.
class BoolSetter
{
public:
    BoolSetter(bool& var):
        mVar(var)
    {
        mVar = true;
    }
    ~BoolSetter()
    {
        mVar = false;
    }
private:
    bool& mVar;
};

char ORDER_NUMBER_SEPARATOR('@');

class LLOutfitUnLockTimer: public LLEventTimer
{
public:
    LLOutfitUnLockTimer(F32 period) : LLEventTimer(period)
    {
        // restart timer on BOF changed event
        LLOutfitObserver::instance().addBOFChangedCallback(boost::bind(
                &LLOutfitUnLockTimer::reset, this));
        stop();
    }

    /*virtual*/
    bool tick()
    {
        if(mEventTimer.hasExpired())
        {
            LLAppearanceMgr::instance().setOutfitLocked(false);
        }
        return false;
    }
    void stop() { mEventTimer.stop(); }
    void start() { mEventTimer.start(); }
    void reset() { mEventTimer.reset(); }
    bool getStarted() { return mEventTimer.getStarted(); }

    LLTimer&  getEventTimer() { return mEventTimer;}
};

// support for secondlife:///app/appearance SLapps
class LLAppearanceHandler : public LLCommandHandler
{
public:
    // requests will be throttled from a non-trusted browser
    LLAppearanceHandler() : LLCommandHandler("appearance", UNTRUSTED_THROTTLE) {}

    bool handle(const LLSD& params,
                const LLSD& query_map,
                const std::string& grid,
                LLMediaCtrl* web)
    {
        // support secondlife:///app/appearance/show, but for now we just
        // make all secondlife:///app/appearance SLapps behave this way
        if (!LLUI::getInstance()->mSettingGroups["config"]->getBOOL("EnableAppearance"))
        {
            LLNotificationsUtil::add("NoAppearance", LLSD(), LLSD(), std::string("SwitchToStandardSkinAndQuit"));
            return true;
        }

        LLFloaterSidePanelContainer::showPanel("appearance", LLSD());
        return true;
    }
};

LLAppearanceHandler gAppearanceHandler;


LLUUID findDescendentCategoryIDByName(const LLUUID& parent_id, const std::string& name)
{
    LLInventoryModel::cat_array_t cat_array;
    LLInventoryModel::item_array_t item_array;
    LLNameCategoryCollector has_name(name);
    gInventory.collectDescendentsIf(parent_id,
                                    cat_array,
                                    item_array,
                                    LLInventoryModel::EXCLUDE_TRASH,
                                    has_name);
    if (0 == cat_array.size())
        return LLUUID();
    else
    {
        LLViewerInventoryCategory *cat = cat_array.at(0);
        if (cat)
            return cat->getUUID();
        else
        {
            LL_WARNS() << "null cat" << LL_ENDL;
            return LLUUID();
        }
    }
}

// We want this to be much lower (e.g. 15.0 is usually fine), bumping
// up for now until we can diagnose some cases of very slow response
// to requests.
// A phase action runs explicitly after every receipt in its source, never in
// a destructor. These actions capture fixed IDs/flags only. The parent source
// retains its cursor until the child builder returns a real admission result.
class LLAppearanceAfterMutation : public LLInventoryCallback
{
public:
    LLAppearanceAfterMutation(nullary_func_t action, bool needsAdmission = true)
        : mAction(std::move(action)), mNeedsAdmission(needsAdmission) {}
    void fire(const LLUUID& id) override { if (id.isNull()) mFailed = true; }
    bool failed() const { return mFailed; }
    bool needsAdmission() const { return mNeedsAdmission; }
    void run() { mAction(); }
private:
    nullary_func_t mAction;
    bool mNeedsAdmission, mFailed = false;
};

// Whole producer batches own immutable rows, callback and stable prefix here.
// Native operations retain only a fixed weak receipt. A terminal NULL or an
// accepted operation without a receipt is a verification hold, never a retry.
struct LLAppearanceMgr::MutationBudget { size_t count = 0, bytes = 0; };
struct LLAppearanceMgr::MutationSource
{
    struct Lease
    {
        std::shared_ptr<MutationBudget> budget;
        size_t bytes = 0;
        ~Lease() { if (budget) { budget->bytes -= bytes; --budget->count; } }
    } lease;
    enum class Kind { Remove, Link, Copy, Slam, Update, UpdateServer, Category, ResolveCof, ReadCategory, LibraryCategory };
    struct Row
    {
        Kind kind;
        LLUUID id, destination, owner, thumbnail, label;
        std::string name;
        LLSD data;
        LLPointer<LLViewerInventoryItem> snapshot;
        LLFolderType::EType folderType = LLFolderType::FT_NONE;
        bool immediate = false, createdDestination = false, notify = true, published = false, callbackNotified = false;
        Row(Kind k, const LLUUID& value):kind(k),id(value){}
    };
    struct Receipt : LLInventoryCallback
    {
        std::weak_ptr<MutationSource> owner;
        size_t row, generation;
        bool fired = false;
        Receipt(const std::shared_ptr<MutationSource>& source):owner(source),row(source->cursor),generation(source->generation){}
        void fire(const LLUUID& id) override
        {
            if (fired) return;
            fired = true;
            const auto source = owner.lock();
            if (!source || source->cancelled || !source->waiting || source->cursor != row || source->generation != generation) return;
            source->waiting = false;
            if (id.isNull())
            {
                source->uncertain = source->paused = source->notice = true;
                if (source->finalCallback && !source->finalNotified)
                { source->finalNotified = true; source->finalCallback->fire(LLUUID::null); }
                if (source->callback && !source->failedNotified)
                { source->failedNotified = true; source->callback->fire(LLUUID::null); }
                return;
            }
            const auto& step = source->rows[row];
            if (step.kind == Kind::Category || step.kind == Kind::LibraryCategory) source->createdFolder = id;
            source->labelPending = step.label;
            source->timer.setTimerExpirySec(0.f);
            ++source->cursor; // commit before arbitrary callback/reentry/allocation
            if (step.notify && source->callback && !(step.kind == Kind::Update && step.snapshot))
                source->callback->fire(id);
        }
    };
    LLUUID token, createdFolder, prompt, labelPending, finishID;
    std::vector<Row> rows;
    size_t cursor = 0, generation = 0, callbackBytes = 0, finalBytes = 0;
    size_t sequence = 0; // admission order; sources are serviced oldest first (#1771)
    LLPointer<LLInventoryCallback> callback, receipt, finalCallback;
    LLTimer timer;
    unsigned allocationAttempts = 0;
    bool waiting = false, paused = false, uncertain = false, notice = false;
    bool cancelled = false, failedNotified = false, finished = false;
    bool move = false, closer = false, avatarMoved = false, outfitCreated = false, showPanel = false;
    bool wearCategory = false, append = false, updateBaseName = false, shallowContents = false;
    bool prepareWear = false, copyWear = false, finalNotified = false;
    LLUUID finalID;
};

LLAdmission LLAppearanceMgr::mutationAdmissionResult(const LLAdmission& status)
{
    if (!mMutationContinuation.expired()) mMutationContinuationStatus = status;
    return status;
}

LLAdmission LLAppearanceMgr::admitMutationSource(const std::shared_ptr<MutationSource>& source,
    const LLPointer<LLInventoryCallback>& callback, size_t callbackBytes) try
{
    if (mMutationsClosed || gDisconnected || LLApp::isExiting()) return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::Closed));
    if (source->rows.size() > 1024 || callbackBytes > MAX_MUTATION_BYTES - 4096)
        return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::TooLarge));
    if (const auto current = mMutationContinuation.lock())
        if (callback.get() == current->callback.get() && !callbackBytes) callbackBytes = current->callbackBytes;
    const auto parent = mMutationContinuation.lock();
    const size_t finalBytes = parent ? parent->finalBytes : source->finalBytes;
    if (finalBytes > MAX_MUTATION_BYTES - 4096 - callbackBytes)
        return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::TooLarge));
    size_t bytes = 4096 + callbackBytes + finalBytes;
    const auto charge = [&](size_t part)
    { if (part > MAX_MUTATION_BYTES - bytes) return false; bytes += part; return true; };
    if (!charge(source->rows.capacity() * sizeof(MutationSource::Row))) return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::TooLarge));
    for (const auto& row : source->rows)
    {
        size_t payload = 0;
        if (!row.data.retainedBytes(MAX_MUTATION_BYTES - bytes, payload) || !charge(payload) || !charge(row.name.capacity()))
            return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::TooLarge));
        if (row.snapshot && (!charge(sizeof(LLViewerInventoryItem)) || !charge(row.snapshot->getName().capacity()) ||
            !charge(row.snapshot->getActualDescription().capacity()))) return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::TooLarge));
    }
    if (!mMutationBudget) mMutationBudget = std::make_shared<MutationBudget>();
    if (const auto current = mMutationContinuation.lock())
    {
        if (mMutationContinuationAdopted || current->cancelled ||
            bytes > MAX_MUTATION_BYTES - (mMutationBudget->bytes - current->lease.bytes))
            return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::Busy));
        // Reuse this source's slot for the next phase. A full source table cannot
        // deadlock all completed parents waiting for an extra child slot.
        current->callback = callback; current->callbackBytes = callbackBytes;
        current->receipt = nullptr;
        current->rows.swap(source->rows);
        current->cursor = 0; ++current->generation;
        current->createdFolder = source->createdFolder;
        current->labelPending.setNull();
        current->finishID = source->finishID;
        current->move = source->move; current->closer = source->closer;
        current->avatarMoved = source->avatarMoved;
        current->outfitCreated = source->outfitCreated; current->showPanel = source->showPanel;
        current->wearCategory = source->wearCategory; current->append = source->append;
        current->updateBaseName = source->updateBaseName; current->shallowContents = source->shallowContents;
        current->prepareWear = source->prepareWear; current->copyWear = source->copyWear;
        current->waiting = current->paused = current->uncertain = current->notice = current->finished = false;
        current->allocationAttempts = 0;
        mMutationBudget->bytes -= current->lease.bytes;
        current->lease.bytes = bytes; mMutationBudget->bytes += bytes;
        current->timer.setTimerExpirySec(0.f);
        mMutationContinuationAdopted = true;
        return mutationAdmissionResult(LLAdmission::admitted(current->token));
    }
    // #1771: a full service table is not a refusal. The whole, unsent source
    // waits its turn in FIFO order (it is promoted, never re-sent). Only the
    // byte budget or a full wait queue refuses, and that refusal is still
    // before any part of the operation starts.
    if (mMutationBudget->count >= MAX_MUTATION_SOURCES + MAX_MUTATION_WAITING
        || bytes > MAX_MUTATION_BYTES - mMutationBudget->bytes)
        return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::Busy));
    std::shared_ptr<MutationSource>* target = nullptr;
    bool waiting = false;
    if (!mMutationWaitingCount) // never jump ahead of sources already waiting
        for (auto& slot : mMutationSources) if (!slot) { target = &slot; break; }
    if (!target && mMutationWaitingCount < MAX_MUTATION_WAITING)
    {
        target = &mMutationWaiting[(mMutationWaitingHead + mMutationWaitingCount) % MAX_MUTATION_WAITING];
        waiting = true;
    }
    if (!target) return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::Busy));
    // No allocation from here on: acceptance cannot be half-done.
    source->token.generate();
    source->sequence = ++mMutationSequence;
    source->callback = callback; source->callbackBytes = callbackBytes; // borrowed graph only taken on acceptance
    source->lease.budget = mMutationBudget; source->lease.bytes = bytes;
    ++mMutationBudget->count; mMutationBudget->bytes += bytes;
    source->timer.setTimerExpirySec(0.f);
    if (waiting) ++mMutationWaitingCount;
    *target = source;
    return mutationAdmissionResult(LLAdmission::admitted(source->token));
}
catch (const std::bad_alloc&) { return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }

bool LLAppearanceMgr::mutationPrompt(const LLSD& notification, const LLSD& response)
{
    if (!instanceExists()) return false;
    const LLUUID token = notification["payload"]["appearance_source"].asUUID();
    for (const auto& source : instance().mMutationSources)
    {
        if (!source || source->token != token || source->prompt != notification["id"].asUUID()) continue;
        source->prompt.setNull();
        const bool yes = LLNotificationsUtil::getSelectedOption(notification, response) == 0;
        if (source->uncertain) { if (yes) source->cancelled = true; }
        else if (yes) { source->paused = false; source->allocationAttempts = 0; source->timer.setTimerExpirySec(0.f); }
        else source->cancelled = true;
        return false;
    }
    return false;
}

void LLAppearanceMgr::pauseMutationSource(const std::shared_ptr<MutationSource>& source,
    const LLAdmission& status, bool uncertain)
{
    source->timer.setTimerExpirySec(0.25f);
    if (!uncertain && status.retryLater())
    {
        if (status.code() == LLAdmission::Code::Busy) return;
        if (++source->allocationAttempts < 3) return;
    }
    source->paused = true; source->uncertain |= uncertain;
    if (source->prompt.notNull()) return;
    try
    {
        LLSD args, payload;
        args["MESSAGE"] = source->uncertain
            ? "An outfit write has an uncertain server outcome and has not been repeated. Read your inventory and outfit before continuing. Yes releases tracking after verification; Cancel keeps the hold."
            : "An outfit write is paused with its original payload, callback and unsent cursor retained. Retry unsent work? Cancel discards only unsent work.";
        payload["appearance_source"] = source->token;
        const auto prompt = LLNotificationsUtil::add("GenericAlertYesCancel", args, payload, &LLAppearanceMgr::mutationPrompt);
        if (prompt) source->prompt = prompt->getID();
    }
    catch (const std::bad_alloc&) { source->notice = true; }
}

void LLAppearanceMgr::serviceMutationSources()
{
    if (mServicingMutations || mMutationsClosed || gDisconnected || LLApp::isExiting()) return;
    struct Guard { bool& value; Guard(bool& v):value(v){value=true;} ~Guard(){value=false;} } guard(mServicingMutations);
    promoteWaitingMutationSources();
    // Oldest admission first, so a source never overtakes an earlier one that
    // was promoted into a higher slot (#1771). Sources admitted by callbacks
    // during this pass wait for the next one.
    std::array<size_t, MAX_MUTATION_SOURCES> order{};
    size_t active = 0;
    for (size_t i = 0; i < MAX_MUTATION_SOURCES; ++i) if (mMutationSources[i]) order[active++] = i;
    std::sort(order.begin(), order.begin() + active, [this](size_t a, size_t b)
        { return mMutationSources[a]->sequence < mMutationSources[b]->sequence; });
    unsigned budget = 8;
    for (size_t index = 0; index < active; ++index)
    {
        auto& slot = mMutationSources[order[index]];
        const auto source = slot;
        if (!source) continue;
        if (source->cancelled || source->finished)
        {
            source->cancelled = true;
            if (!source->finished && !source->failedNotified && source->callback)
            { source->failedNotified = true; source->callback->fire(LLUUID::null); }
            if (!source->finished && source->finalCallback && !source->finalNotified)
            { source->finalNotified = true; source->finalCallback->fire(LLUUID::null); }
            source->callback = nullptr; source->receipt = nullptr; source->finalCallback = nullptr;
            if (slot == source) slot.reset();
            continue;
        }
        if (!source->timer.hasExpired()) continue;
        if (source->notice)
        { source->notice = false; pauseMutationSource(source, LLAdmission::refused(LLAdmission::Code::Unavailable), source->uncertain); }
        if (source->paused || !budget) continue;
        --budget;
        try { serviceMutationSource(source); }
        catch (const std::bad_alloc&)
        { pauseMutationSource(source, LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
    }
}

void LLAppearanceMgr::promoteWaitingMutationSources()
{
    // Moves whole, unsent sources into free slots in admission order. Nothing
    // is sent here, so this is never a retry of a write.
    for (auto& slot : mMutationSources)
    {
        if (!mMutationWaitingCount) return;
        if (slot) continue;
        auto& head = mMutationWaiting[mMutationWaitingHead];
        slot = std::move(head);
        head.reset();
        mMutationWaitingHead = (mMutationWaitingHead + 1) % MAX_MUTATION_WAITING;
        --mMutationWaitingCount;
    }
}

void LLAppearanceMgr::serviceMutationSource(const std::shared_ptr<MutationSource>& source)
{
    using Kind = MutationSource::Kind;
    if (source->waiting)
    { pauseMutationSource(source, LLAdmission::refused(LLAdmission::Code::Unavailable), true); return; }
    if (source->labelPending.notNull())
    { gInventory.addChangedMask(LLInventoryObserver::LABEL, source->labelPending); source->labelPending.setNull(); }
    if (source->cursor < source->rows.size())
    {
        auto& row = source->rows[source->cursor];
        const LLUUID destination = row.createdDestination ? source->createdFolder : row.destination;
        if (row.kind == Kind::ResolveCof)
        {
            const auto* item = gInventory.getItem(row.id);
            if (!item) { pauseMutationSource(source, LLAdmission::refused(LLAdmission::Code::Busy)); return; }
            mMutationContinuation = source;
            mMutationContinuationAdopted = false;
            mMutationContinuationStatus = LLAdmission::refused(LLAdmission::Code::Unavailable);
            struct ClearContinuation { LLAppearanceMgr& owner; ~ClearContinuation(){owner.mMutationContinuation.reset();} } clear{*this};
            addCOFItemLink(item, source->callback, row.name);
            if (!mMutationContinuationAdopted) pauseMutationSource(source, mMutationContinuationStatus);
            return;
        }
        if (row.kind == Kind::UpdateServer)
        {
            const auto status = row.snapshot->updateServer(false);
            if (!status.accepted()) { pauseMutationSource(source, status); return; }
            ++source->cursor; // both swap writes must be admitted before any model publication
            return;
        }
        if (row.kind == Kind::Remove && !gInventory.getItem(row.id))
        {
            // #1771: the link is already gone from the model (the COF slam or an
            // earlier source removed it). Removal is already true, so nothing is
            // sent; do not hold the slot behind a paused prompt.
            if (row.label.notNull()) source->labelPending = row.label;
            ++source->cursor;
            source->timer.setTimerExpirySec(0.f);
            return;
        }
        const auto* old = static_cast<MutationSource::Receipt*>(source->receipt.get());
        if (!old || old->row != source->cursor) source->receipt = new MutationSource::Receipt(source);
        auto status = LLAdmission::refused(LLAdmission::Code::Unsupported);
        source->waiting = true;
        switch (row.kind)
        {
            case Kind::Remove: status = remove_inventory_item(row.id, source->receipt, row.immediate); break;
            case Kind::Link:
                status = row.snapshot ? link_inventory_object(destination, row.snapshot, source->receipt)
                    : link_inventory_object(destination, row.id, source->receipt); break;
            case Kind::Copy: status = copy_inventory_item(gAgent.getID(), row.owner, row.id, destination, row.name, source->receipt); break;
            case Kind::Slam: status = slam_inventory_folder(destination, row.data, source->receipt); break;
            case Kind::Update:
                status = row.snapshot ? update_inventory_item(row.snapshot, source->receipt)
                    : update_inventory_item(row.id, row.data, source->receipt); break;
            case Kind::ReadCategory:
            {
                const LLUUID category = row.id;
                nullary_func_t callback = [weak = std::weak_ptr<MutationSource>(source), receipt = source->receipt, category]
                {
                    const auto owned = weak.lock();
                    const auto* tracker = static_cast<MutationSource::Receipt*>(receipt.get());
                    if (!owned || owned->cancelled || tracker->fired || tracker->generation != owned->generation ||
                        tracker->row != owned->cursor || !owned->waiting) return;
                    if (!gInventory.getCategory(category) || !gInventory.isCategoryComplete(category))
                    { owned->waiting = false; owned->paused = owned->notice = true; owned->timer.setTimerExpirySec(0.f); return; }
                    receipt.get()->fire(category);
                };
                if (AISAPI::isAvailable()) status = LLInventoryModelBackgroundFetch::instance().fetchFolderAndLinks(category, callback);
                else
                {
                    // This is a bounded read observer, not a void write whose
                    // admission is being inferred. The owning source already exists.
                    auto* local = gInventory.getCategory(category);
                    if (local && category == getCOF()) local->setFetching(LLViewerInventoryCategory::FETCH_NONE);
                    callAfterCategoryFetch(category, callback);
                    if (source->waiting) source->timer.setTimerExpirySec(30.f);
                    return;
                }
                break;
            }
            case Kind::LibraryCategory:
            {
                AISAPI::completion_t callback = [weak = std::weak_ptr<MutationSource>(source), receipt = source->receipt](const LLUUID& id)
                { if (const auto owned = weak.lock()) { if (!owned->cancelled) receipt.get()->fire(id); } };
                status = AISAPI::CopyLibraryCategory(row.id, destination, false, callback);
                break;
            }
            case Kind::Category:
            {
                inventory_func_type callback = [weak = std::weak_ptr<MutationSource>(source), receipt = source->receipt](const LLUUID& id)
                { if (const auto owned = weak.lock()) { if (!owned->cancelled) receipt.get()->fire(id); } };
                status = gInventory.createNewCategory(destination, row.folderType, row.name, callback, row.thumbnail);
                break;
            }
            case Kind::UpdateServer: case Kind::ResolveCof: break;
        }
        if (!status.accepted()) { source->waiting = false; pauseMutationSource(source, status); }
        else if (source->waiting) source->timer.setTimerExpirySec(30.f);
        return;
    }
    for (auto& row : source->rows)
    {
        if (row.kind != Kind::Update || !row.snapshot) continue;
        if (!row.published)
        {
            gInventory.updateItem(row.snapshot, LLInventoryObserver::INTERNAL);
            row.published = true; // native receipt/cursor already committed, local OOM never resends
        }
        if (row.notify && source->callback && !row.callbackNotified)
        {
            row.callbackNotified = true;
            source->callback->fire(row.id);
        }
    }
    if (source->move)
    {
        for (const auto& row : source->rows) gInventory.updateItem(row.snapshot);
        if (!source->avatarMoved)
        {
            source->avatarMoved = true;
            if (gAgentWearables.moveWearable(source->rows.front().snapshot, source->closer))
                gAgentAvatarp->wearableUpdated(source->rows.front().snapshot->getWearableType());
        }
        setOutfitDirty(true); gInventory.notifyObservers();
    }
    const auto callback = source->callback;
    auto* phase = dynamic_cast<LLAppearanceAfterMutation*>(callback.get());
    if (source->outfitCreated || source->wearCategory || source->shallowContents || source->prepareWear || (phase && phase->needsAdmission()))
    {
        if (phase && phase->failed()) { pauseMutationSource(source, LLAdmission::refused(LLAdmission::Code::Unavailable), true); return; }
        struct ContinuationGuard
        {
            LLAppearanceMgr& mgr;
            ContinuationGuard(LLAppearanceMgr& owner, const std::shared_ptr<MutationSource>& pending):mgr(owner)
            { mgr.mMutationContinuation = pending; mgr.mMutationContinuationAdopted = false;
              mgr.mMutationContinuationStatus = LLAdmission::refused(LLAdmission::Code::Unavailable); }
            ~ContinuationGuard() { mgr.mMutationContinuation.reset(); }
        } continuation(*this, source);
        if (source->prepareWear) wearCategoryFinal(source->finishID, source->copyWear, source->append);
        else if (source->shallowContents) shallowCopyCategoryContents(source->finishID, source->createdFolder, source->callback);
        else if (source->outfitCreated) onOutfitFolderCreated(source->createdFolder, source->showPanel);
        else if (source->wearCategory) wearInventoryCategoryOnAvatar(gInventory.getCategory(source->createdFolder), source->append);
        else phase->run();
        if (!mMutationContinuationAdopted) pauseMutationSource(source, mMutationContinuationStatus);
        return;
    }
    source->finished = true;
    if (source->finalCallback && !source->finalNotified)
    { source->finalNotified = true; source->finalCallback->fire(source->finalID); }
    if (phase && !phase->failed()) phase->run();
    if (source->updateBaseName)
    {
        const auto* category = gInventory.getCategory(source->finishID);
        updatePanelOutfitName(category ? category->getName() : std::string());
    }
}

class LLWearCategoryAfterCopy: public LLInventoryCallback
{
public:
    LLWearCategoryAfterCopy(bool append):
        mAppend(append)
    {}

    // virtual
    void fire(const LLUUID& id)
    {
        // Wear the inventory category.
        LLInventoryCategory* cat = gInventory.getCategory(id);
        LLAppearanceMgr::instance().wearInventoryCategoryOnAvatar(cat, mAppend);
    }

private:
    bool mAppend;
};

class LLTrackPhaseWrapper : public LLInventoryCallback
{
public:
    LLTrackPhaseWrapper(const std::string& phase_name, LLPointer<LLInventoryCallback> cb = NULL, bool start_now = true):
        mTrackingPhase(phase_name),
        mCB(cb)
    {
        if (start_now) start();
    }

    void start()
    {
        if (mStarted) return;
        selfStartPhase(mTrackingPhase);
        mStarted = true;
    }

    // virtual
    void fire(const LLUUID& id)
    {
        if (mCB)
        {
            mCB->fire(id);
        }
    }

    // virtual
    ~LLTrackPhaseWrapper()
    {
        if (mStarted) selfStopPhase(mTrackingPhase);
    }

protected:
    bool mStarted = false;
    std::string mTrackingPhase;
    LLPointer<LLInventoryCallback> mCB;
};

LLUpdateAppearanceOnDestroy::LLUpdateAppearanceOnDestroy(bool enforce_item_restrictions,
                                                         bool enforce_ordering,
                                                         nullary_func_t post_update_func
    ):
    mFireCount(0),
    mEnforceItemRestrictions(enforce_item_restrictions),
    mEnforceOrdering(enforce_ordering),
    mPostUpdateFunc(post_update_func)
{
    selfStartPhase("update_appearance_on_destroy");
}

void LLUpdateAppearanceOnDestroy::fire(const LLUUID& inv_item)
{
    if (inv_item.isNull()) { mFailed = true; return; }
    LLViewerInventoryItem* item = (LLViewerInventoryItem*)gInventory.getItem(inv_item);
    const std::string item_name = item ? item->getName() : "ITEM NOT FOUND";
#ifndef LL_RELEASE_FOR_DOWNLOAD
    LL_DEBUGS("Avatar") << self_av_string() << "callback fired [ name:" << item_name << " UUID:" << inv_item << " count:" << mFireCount << " ] " << LL_ENDL;
#endif
    mFireCount++;
}

LLUpdateAppearanceOnDestroy::~LLUpdateAppearanceOnDestroy()
{
    selfStopPhase("update_appearance_on_destroy");
    // Always the second pass unless cancelled or failed: the normal case (a COF with nothing
    // to remove or reorder) fires no callback at all, and gating on a fire left the login
    // outfit unloaded ("Your clothing is still downloading").
    if (!mFailed && !LLApp::isExiting())
    {
        // speculative fix for MAINT-1150
        LL_INFOS("Avatar") << self_av_string() << "done update appearance on destroy" << LL_ENDL;

        //avoid calling an update inside coroutine
        bool force_restrictions(mEnforceItemRestrictions);
        bool enforce_ordering(mEnforceOrdering);
        nullary_func_t post_update_func(mPostUpdateFunc);
        doOnIdleOneTime([force_restrictions,enforce_ordering,post_update_func]()
        {
            LLAppearanceMgr::instance().updateAppearanceFromCOF(force_restrictions, enforce_ordering, post_update_func);
        });
    }
}

LLUpdateAppearanceAndEditWearableOnDestroy::LLUpdateAppearanceAndEditWearableOnDestroy(const LLUUID& item_id):
    mItemID(item_id)
{
}

LLRequestServerAppearanceUpdateOnDestroy::~LLRequestServerAppearanceUpdateOnDestroy()
{
    if (!mFailed && !LLApp::isExiting())   // (a no-op mutation fires nothing; still update)
    {
        LLAppearanceMgr::instance().requestServerAppearanceUpdate();
    }
}

void edit_wearable_and_customize_avatar(LLUUID item_id)
{
    // Start editing the item if previously requested.
    gAgentWearables.editWearableIfRequested(item_id);

    // TODO: camera mode may not be changed if a debug setting is tweaked
    if( gAgentCamera.cameraCustomizeAvatar() )
    {
        // If we're in appearance editing mode, the current tab may need to be refreshed
        LLSidepanelAppearance *panel = dynamic_cast<LLSidepanelAppearance*>(
            LLFloaterSidePanelContainer::getPanel("appearance"));
        if (panel)
        {
            panel->showDefaultSubpart();
        }
    }
}

LLUpdateAppearanceAndEditWearableOnDestroy::~LLUpdateAppearanceAndEditWearableOnDestroy()
{
    if (!mFailed && !LLApp::isExiting())   // (a no-op mutation fires nothing; still update)
    {
        LLAppearanceMgr::instance().updateAppearanceFromCOF(
            true,true,
            boost::bind(edit_wearable_and_customize_avatar, mItemID));
    }
}

class LLBrokenLinkObserver : public LLInventoryObserver
{
public:
    LLUUID mUUID;
    bool mEnforceItemRestrictions;
    bool mEnforceOrdering;
    nullary_func_t mPostUpdateFunc;

    LLBrokenLinkObserver(const LLUUID& uuid,
                          bool enforce_item_restrictions ,
                          bool enforce_ordering ,
                          nullary_func_t post_update_func) :
        mUUID(uuid),
        mEnforceItemRestrictions(enforce_item_restrictions),
        mEnforceOrdering(enforce_ordering),
        mPostUpdateFunc(post_update_func)
    {
    }
    /* virtual */ void changed(U32 mask);
    void postProcess();
};

void LLBrokenLinkObserver::changed(U32 mask)
{
    if (mask & LLInventoryObserver::REBUILD)
    {
        // This observer should be executed after LLInventoryPanel::itemChanged(),
        // but if it isn't, consider calling updateAppearanceFromCOF with a delay
        const uuid_set_t& changed_item_ids = gInventory.getChangedIDs();
        for (uuid_set_t::const_iterator it = changed_item_ids.begin(); it != changed_item_ids.end(); ++it)
        {
            const LLUUID& id = *it;
            if (id == mUUID)
            {
                // Might not be processed yet and it is not a
                // good idea to update appearane here, postpone.
                doOnIdleOneTime([this]()
                                {
                                    postProcess();
                                });

                gInventory.removeObserver(this);
                return;
            }
        }
    }
}

void LLBrokenLinkObserver::postProcess()
{
    LLViewerInventoryItem* item = gInventory.getItem(mUUID);
    llassert(item && !item->getIsBrokenLink()); // the whole point was to get a correct link
    if (item && item->getIsBrokenLink())
    {
        LL_INFOS_ONCE("Avatar") << "Outfit link broken despite being regenerated" << LL_ENDL;
        LL_DEBUGS("Avatar", "Inventory") << "Outfit link " << mUUID << " \"" << item->getName() << "\" is broken despite being regenerated" << LL_ENDL;
    }

    LLAppearanceMgr::instance().updateAppearanceFromCOF(
        mEnforceItemRestrictions ,
        mEnforceOrdering ,
        mPostUpdateFunc);
    delete this;
}


struct LLFoundData
{
    LLFoundData() :
        mAssetType(LLAssetType::AT_NONE),
        mWearableType(LLWearableType::WT_INVALID),
        mWearable(NULL) {}

    LLFoundData(const LLUUID& item_id,
                const LLUUID& asset_id,
                const std::string& name,
                const LLAssetType::EType& asset_type,
                const LLWearableType::EType& wearable_type,
                const bool is_replacement = false
        ) :
        mItemID(item_id),
        mAssetID(asset_id),
        mName(name),
        mAssetType(asset_type),
        mWearableType(wearable_type),
        mWearable( NULL ),
        mIsReplacement(is_replacement) {}

    LLUUID mItemID;
    LLUUID mAssetID;
    std::string mName;
    LLAssetType::EType mAssetType;
    LLWearableType::EType mWearableType;
    LLViewerWearable* mWearable;
    bool mIsReplacement;
    LLViewerWearable* mDuplicateOriginal = nullptr; // cache-owned source, including pre-copy OOM
    LLViewerWearable* mPreparedWearable = nullptr; // cache-owned original prepared copy
    LLPointer<LLInventoryCallback> mPreparedCallback;
    bool mPreparedUpdateAdmitted = false, mPreparedPaused = false;
    unsigned mPreparedAllocationAttempts = 0;
    LLTimer mPreparedTimer;
};


class LLWearableHoldingPattern
{
    LOG_CLASS(LLWearableHoldingPattern);

public:
    LLWearableHoldingPattern();
    ~LLWearableHoldingPattern();

    LLAdmission prepareDuplicateAsset(LLFoundData& data, LLViewerWearable* wearable);
    LLAdmission pauseDuplicateAsset(LLFoundData& data, const LLAdmission& status);
    void commitDuplicateAsset(const LLUUID& item, const LLUUID& original, LLViewerWearable* prepared);
    static void serviceRecoveries();
    void serviceRecoverySources();
    void queueRecoveredLink(LLWearableType::EType type, LLViewerWearable* wearable, const LLUUID& item);
    std::weak_ptr<void> recoveryLifetime() const { return mRecoveryLife; }
    bool pollFetchCompletion();
    void onFetchCompletion();
    bool isFetchCompleted();
    bool isTimedOut();

    void checkMissingWearables();
    bool pollMissingWearables();
    bool isMissingCompleted();
    void recoverMissingWearable(LLWearableType::EType type);
//  void clearCOFLinksForMissingWearables();

    void onWearableAssetFetch(LLViewerWearable *wearable);
    void onAllComplete();

// [SL:KB] - Patch: Appearance-COFCorruption | Checked: 2010-04-14 (Catznip-2.0)
    bool pollStopped();
// [/SL:KB]

    typedef std::list<LLFoundData> found_list_t;
    found_list_t& getFoundList();
    void eraseTypeToLink(LLWearableType::EType type);
    void eraseTypeToRecover(LLWearableType::EType type);
//  void setObjItems(const LLInventoryModel::item_array_t& items);
    void setGestItems(const LLInventoryModel::item_array_t& items);
    bool isMostRecent();
    void handleLateArrivals();
    void resetTime(F32 timeout);
    static S32 countActive() { return static_cast<S32>(sActiveHoldingPatterns.size()); }
    S32 index() { return mIndex; }

private:
    struct RecoverySource
    {
        std::function<void(const LLUUID&, LLViewerWearable*)> createCallback;
        LLPointer<LLInventoryCallback> linkCallback;
        LLUUID item;
        LLViewerWearable* wearable = nullptr; // cache-owned; never captured without weak owner
        bool create = false, link = false, paused = false, createAdmitted = false, linkAdmitted = false;
        unsigned allocationAttempts = 0;
        LLTimer timer;
    };
    std::array<RecoverySource, LLWearableType::WT_COUNT> mRecoverySources{};
    std::shared_ptr<int> mRecoveryLife = std::make_shared<int>(0);
    static LLWearableHoldingPattern* sRecoveryOwner;
    size_t mPreparedAssetCount = 0; // at most1024 prepared fixed callback/model identities
    found_list_t mFoundList;
//  LLInventoryModel::item_array_t mObjItems;
    LLInventoryModel::item_array_t mGestItems;
    typedef std::set<S32> type_set_t;
    type_set_t mTypesToRecover;
    type_set_t mTypesToLink;
    S32 mResolved;
    LLTimer mWaitTime;
    bool mFired;
    typedef std::set<LLWearableHoldingPattern*> type_set_hp;
    static type_set_hp sActiveHoldingPatterns;
    static S32 sNextIndex;
    S32 mIndex;
    bool mIsMostRecent;
    std::set<LLViewerWearable*> mLateArrivals;
    bool mIsAllComplete;
};

LLWearableHoldingPattern::type_set_hp LLWearableHoldingPattern::sActiveHoldingPatterns;
S32 LLWearableHoldingPattern::sNextIndex = 0;
LLWearableHoldingPattern* LLWearableHoldingPattern::sRecoveryOwner = nullptr;

LLWearableHoldingPattern::LLWearableHoldingPattern():
    mResolved(0),
    mFired(false),
    mIsMostRecent(true),
    mIsAllComplete(false)
{
    if (countActive()>0)
    {
        LL_INFOS() << "Creating LLWearableHoldingPattern when "
                   << countActive()
                   << " other attempts are active."
                   << " Flagging others as invalid."
                   << LL_ENDL;
        for (type_set_hp::iterator it = sActiveHoldingPatterns.begin();
             it != sActiveHoldingPatterns.end();
             ++it)
        {
            (*it)->mIsMostRecent = false;
        }

    }
    sRecoveryOwner = this;
    mIndex = sNextIndex++;
    sActiveHoldingPatterns.insert(this);
    LL_DEBUGS("Avatar") << "HP " << index() << " created" << LL_ENDL;
    selfStartPhase("holding_pattern");
}

LLWearableHoldingPattern::~LLWearableHoldingPattern()
{
    mRecoveryLife.reset(); // invalidate cached/source callbacks before any owner state dies
    if (sRecoveryOwner == this) sRecoveryOwner = nullptr;
    sActiveHoldingPatterns.erase(this);
    if (isMostRecent())
    {
        selfStopPhase("holding_pattern");
    }
    LL_DEBUGS("Avatar") << "HP " << index() << " deleted" << LL_ENDL;
}

bool LLWearableHoldingPattern::isMostRecent()
{
    return mIsMostRecent;
}

LLWearableHoldingPattern::found_list_t& LLWearableHoldingPattern::getFoundList()
{
    return mFoundList;
}

void LLWearableHoldingPattern::eraseTypeToLink(LLWearableType::EType type)
{
    mTypesToLink.erase(type);
}

void LLWearableHoldingPattern::eraseTypeToRecover(LLWearableType::EType type)
{
    mTypesToRecover.erase(type);
}

// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-2.1
//void LLWearableHoldingPattern::setObjItems(const LLInventoryModel::item_array_t& items)
//{
//  mObjItems = items;
//}

void LLWearableHoldingPattern::setGestItems(const LLInventoryModel::item_array_t& items)
{
    mGestItems = items;
}

bool LLWearableHoldingPattern::isFetchCompleted()
{
    return (mResolved >= (S32)getFoundList().size()); // have everything we were waiting for?
}

bool LLWearableHoldingPattern::isTimedOut()
{
    return mWaitTime.hasExpired();
}

void LLWearableHoldingPattern::checkMissingWearables()
{
    if (!isMostRecent())
    {
        // runway why don't we actually skip here?
        LL_WARNS() << self_av_string() << "skipping because LLWearableHolding pattern is invalid (superceded by later outfit request)" << LL_ENDL;
    }

    std::vector<S32> found_by_type(LLWearableType::WT_COUNT,0);
    std::vector<S32> requested_by_type(LLWearableType::WT_COUNT,0);
    for (found_list_t::iterator it = getFoundList().begin(); it != getFoundList().end(); ++it)
    {
        LLFoundData &data = *it;
        if (data.mWearableType < LLWearableType::WT_COUNT)
            requested_by_type[data.mWearableType]++;
        if (data.mWearable)
            found_by_type[data.mWearableType]++;
    }

    for (S32 type = 0; type < LLWearableType::WT_COUNT; ++type)
    {
        if (requested_by_type[type] > found_by_type[type])
        {
            LL_WARNS() << self_av_string() << "got fewer wearables than requested, type " << type << ": requested " << requested_by_type[type] << ", found " << found_by_type[type] << LL_ENDL;
        }
        if (found_by_type[type] > 0)
            continue;
        if (
            // If at least one wearable of certain types (pants/shirt/skirt)
            // was requested but none was found, create a default asset as a replacement.
            // In all other cases, don't do anything.
            // For critical types (shape/hair/skin/eyes), this will keep the avatar as a cloud
            // due to logic in LLVOAvatarSelf::getHasMissingParts().
            // For non-critical types (tatoo, socks, etc.) the wearable will just be missing.
            (requested_by_type[type] > 0) &&
            ((type == LLWearableType::WT_PANTS) || (type == LLWearableType::WT_SHIRT) || (type == LLWearableType::WT_SKIRT)))
        {
            mTypesToRecover.insert(type);
            mTypesToLink.insert(type);
            recoverMissingWearable((LLWearableType::EType)type);
            LL_WARNS() << self_av_string() << "need to replace " << type << LL_ENDL;
        }
    }

    resetTime(60.0F);

    if (isMostRecent())
    {
        selfStartPhase("get_missing_wearables_2");
    }
    if (!pollMissingWearables())
    {
        doOnIdleRepeating(boost::bind(&LLWearableHoldingPattern::pollMissingWearables,this));
    }
}

void LLWearableHoldingPattern::onAllComplete()
{
    if (isAgentAvatarValid())
    {
        gAgentAvatarp->outputRezTiming("Agent wearables fetch complete");
    }

    if (!isMostRecent())
    {
        // runway need to skip here?
        LL_WARNS() << self_av_string() << "skipping because LLWearableHolding pattern is invalid (superceded by later outfit request)" << LL_ENDL;
    }

    // Activate all gestures in this folder
    if (mGestItems.size() > 0)
    {
        LL_DEBUGS("Avatar") << self_av_string() << "Activating " << mGestItems.size() << " gestures" << LL_ENDL;

        LLGestureMgr::instance().activateGestures(mGestItems);

        // Update the inventory item labels to reflect the fact
        // they are active.
        LLViewerInventoryCategory* catp =
            gInventory.getCategory(LLAppearanceMgr::instance().getCOF());

        if (catp)
        {
            gInventory.updateCategory(catp);
            gInventory.notifyObservers();
        }
    }

    if (isAgentAvatarValid())
    {
//      LL_DEBUGS("Avatar") << self_av_string() << "Updating " << mObjItems.size() << " attachments" << LL_ENDL;
//      LLAgentWearables::llvo_vec_t objects_to_remove;
//      LLAgentWearables::llvo_vec_t objects_to_retain;
//      LLInventoryModel::item_array_t items_to_add;
//
//      LLAgentWearables::findAttachmentsAddRemoveInfo(mObjItems,
//                                                     objects_to_remove,
//                                                     objects_to_retain,
//                                                     items_to_add);
//
//      LL_DEBUGS("Avatar") << self_av_string() << "Removing " << objects_to_remove.size()
//                          << " attachments" << LL_ENDL;
//
//      // Here we remove the attachment pos overrides for *all*
//      // attachments, even those that are not being removed. This is
//      // needed to get joint positions all slammed down to their
//      // pre-attachment states.
//      gAgentAvatarp->clearAttachmentOverrides();
//
//      if (objects_to_remove.size() || items_to_add.size())
//      {
//          LL_DEBUGS("Avatar") << "ATT will remove " << objects_to_remove.size()
//                              << " and add " << items_to_add.size() << " items" << LL_ENDL;
//      }
//
//      // Take off the attachments that will no longer be in the outfit.
//      LLAgentWearables::userRemoveMultipleAttachments(objects_to_remove);

        // Update wearables.
        LL_INFOS("Avatar") << self_av_string() << "HP " << index() << " updating agent wearables with "
                           << mResolved << " wearable items " << LL_ENDL;
        LLAppearanceMgr::instance().updateAgentWearables(this);

//      // Restore attachment pos overrides for the attachments that
//      // are remaining in the outfit.
//      for (LLAgentWearables::llvo_vec_t::iterator it = objects_to_retain.begin();
//           it != objects_to_retain.end();
//           ++it)
//      {
//          LLViewerObject *objectp = *it;
//            if (!objectp->isAnimatedObject())
//            {
//                gAgentAvatarp->addAttachmentOverridesForObject(objectp);
//            }
//      }
//
//      // Add new attachments to match those requested.
//      LL_DEBUGS("Avatar") << self_av_string() << "Adding " << items_to_add.size() << " attachments" << LL_ENDL;
//      LLAgentWearables::userAttachMultipleAttachments(items_to_add);
    }

    if (isFetchCompleted() && isMissingCompleted())
    {
        // Only safe to delete if all wearable callbacks and all missing wearables completed.
        delete this;
    }
    else
    {
        mIsAllComplete = true;
        handleLateArrivals();
    }
}

void LLWearableHoldingPattern::onFetchCompletion()
{
    if (isMostRecent())
    {
        selfStopPhase("get_wearables_2");
    }

    if (!isMostRecent())
    {
        // runway skip here?
        LL_WARNS() << self_av_string() << "skipping because LLWearableHolding pattern is invalid (superceded by later outfit request)" << LL_ENDL;
    }

    checkMissingWearables();
}

// Runs as an idle callback until all wearables are fetched (or we time out).
bool LLWearableHoldingPattern::pollFetchCompletion()
{
    if (!isMostRecent())
    {
        // runway skip here?
        LL_WARNS() << self_av_string() << "skipping because LLWearableHolding pattern is invalid (superceded by later outfit request)" << LL_ENDL;

// [SL:KB] - Patch: Appearance-COFCorruption | Checked: 2010-04-14 (Catznip-2.0)
        // If we were signalled to stop then we shouldn't do anything else except poll for when it's safe to delete ourselves
        doOnIdleRepeating(boost::bind(&LLWearableHoldingPattern::pollStopped, this));
        return true;
// [/SL:KB]
    }

    bool completed = isFetchCompleted();
    bool timed_out = isTimedOut();
    bool done = completed || timed_out;

    if (done)
    {
        LL_INFOS("Avatar") << self_av_string() << "HP " << index() << " polling, done status: " << completed << " timed out " << timed_out
                << " elapsed " << mWaitTime.getElapsedTimeF32() << LL_ENDL;

        mFired = true;

        if (timed_out)
        {
            LL_WARNS() << self_av_string() << "Exceeded max wait time for wearables, updating appearance based on what has arrived" << LL_ENDL;
        }

        onFetchCompletion();
    }
    return done;
}

void recovered_item_link_cb(const LLUUID& item_id, LLWearableType::EType type, LLViewerWearable *wearable, LLWearableHoldingPattern* holder)
{
    if (!holder->isMostRecent())
    {
        LL_WARNS() << "HP " << holder->index() << " skipping because LLWearableHolding pattern is invalid (superceded by later outfit request)" << LL_ENDL;
        // runway skip here?
    }

    LL_INFOS("Avatar") << "HP " << holder->index() << " recovered item link for type " << type << LL_ENDL;
    holder->eraseTypeToLink(type);
    // Add wearable to FoundData for actual wearing
    LLViewerInventoryItem *item = gInventory.getItem(item_id);
    LLViewerInventoryItem *linked_item = item ? item->getLinkedItem() : NULL;

    if (linked_item)
    {
        gInventory.addChangedMask(LLInventoryObserver::LABEL, linked_item->getUUID());

        if (item)
        {
            LLFoundData found(linked_item->getUUID(),
                              linked_item->getAssetUUID(),
                              linked_item->getName(),
                              linked_item->getType(),
                              linked_item->isWearableType() ? linked_item->getWearableType() : LLWearableType::WT_INVALID,
                              true // is replacement
                );
            found.mWearable = wearable;
            holder->getFoundList().push_front(found);
        }
        else
        {
            LL_WARNS() << self_av_string() << "inventory link not found for recovered wearable" << LL_ENDL;
        }
    }
    else
    {
        LL_WARNS() << self_av_string() << "HP " << holder->index() << " inventory link not found for recovered wearable" << LL_ENDL;
    }
}

void recovered_item_cb(const LLUUID& item, LLWearableType::EType type, LLViewerWearable* wearable, LLWearableHoldingPattern* holder)
{
    if (item.notNull() && holder->isMostRecent()) holder->queueRecoveredLink(type, wearable, item);
}

void LLWearableHoldingPattern::recoverMissingWearable(LLWearableType::EType type)
{
    if (!isMostRecent() || type < 0 || type >= LLWearableType::WT_COUNT) return;
    auto& source = mRecoverySources[type];
    if (source.create || source.link || source.wearable || source.createAdmitted || source.linkAdmitted) return;
    source.create = true; source.timer.setTimerExpirySec(0.f);
    serviceRecoverySources();
}

void LLWearableHoldingPattern::serviceRecoveries()
{
    // One latest derived recovery owner, fixed WT_COUNT records; no new idle
    // closures, retry container or timer registration on an allocation failure.
    if (sRecoveryOwner) sRecoveryOwner->serviceRecoverySources();
}

void LLWearableHoldingPattern::queueRecoveredLink(LLWearableType::EType type, LLViewerWearable* wearable, const LLUUID& item)
{
    if (!isMostRecent() || item.isNull() || !wearable) return;
    auto& source = mRecoverySources[type];
    source.create = false; source.createCallback = {};
    source.item = item; source.wearable = wearable;
    wearable->setItemID(item); // real confirmed create receipt, never source admission
    eraseTypeToRecover(type);
    source.link = true; source.timer.setTimerExpirySec(0.f);
}

void LLWearableHoldingPattern::serviceRecoverySources()
{
    if (!isMostRecent())
    {
        // Superseded recovery is derived work. Native admitted writes stay
        // core-owned and finish in Lost And Found; no item is deleted or resent.
        mRecoveryLife.reset();
        for (auto& source : mRecoverySources) source = RecoverySource();
        mTypesToRecover.clear(); mTypesToLink.clear();
        return;
    }
    if (gDisconnected || LLApp::isExiting()) return;
    for (auto& data : mFoundList)
    {
        if (!data.mDuplicateOriginal || data.mPreparedUpdateAdmitted) continue;
        const auto status = prepareDuplicateAsset(data, data.mDuplicateOriginal);
        if (!status.accepted() && !status.retryLater()) inventory_operation_admitted(status);
    }
    for (size_t i = 0; i < mRecoverySources.size(); ++i)
    {
        auto& source = mRecoverySources[i];
        if ((!source.create && !source.link) || source.paused || !source.timer.hasExpired()) continue;
        const auto type = static_cast<LLWearableType::EType>(i);
        auto status = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
        try
        {
            if (source.create)
            {
                if (!source.createCallback)
                    source.createCallback = [weak = recoveryLifetime(), this, type](const LLUUID& id, LLViewerWearable* wearable)
                    { if (!weak.expired()) recovered_item_cb(id, type, wearable, this); };
                const auto parent = gInventory.findCategoryUUIDForType(LLFolderType::FT_LOST_AND_FOUND);
                status = gAgentWearables.tryCreateWearableForRecovery(type, parent, recoveryLifetime(), source.createCallback);
            }
            else
            {
                if (!source.linkCallback)
                    source.linkCallback = new LLBoostFuncInventoryCallback([weak = recoveryLifetime(), this, type, wearable = source.wearable](const LLUUID& id)
                    { if (!weak.expired() && isMostRecent() && id.notNull()) recovered_item_link_cb(id, type, wearable, this); });
                status = LLAppearanceMgr::instance().tryAddCOFItemLink(source.item, source.linkCallback);
            }
        }
        catch (const std::bad_alloc&) {}
        if (status.accepted())
        {
            // Entire source now owns the original callback. Accepted creation or
            // linking is NEVER retried while waiting for a receipt/unknown outcome.
            if (source.create) { source.createAdmitted = true; source.create = false; source.createCallback = {}; }
            else { source.linkAdmitted = true; source.link = false; source.linkCallback = nullptr; }
            source.allocationAttempts = 0;
            continue;
        }
        source.timer.setTimerExpirySec(0.25f);
        if (status.retryLater() && (status.code() == LLAdmission::Code::Busy || ++source.allocationAttempts < 3)) continue;
        source.paused = true;
        LL_WARNS("Inventory") << "Derived wearable recovery paused; original source and unsent phase retained" << LL_ENDL;
        try
        {
            LLSD args; args["MESSAGE"] = "Missing-wearable recovery is paused with its original source retained. Read your outfit state and wear the outfit again to retry unsent recovery. No admitted write has been repeated.";
            LLNotificationsUtil::add("GenericAlert", args);
        }
        catch (const std::bad_alloc&) {} // notice is rederivable; retained source is untouched
    }
}

bool LLWearableHoldingPattern::isMissingCompleted()
{
    return mTypesToLink.size()==0 && mTypesToRecover.size()==0;
}

//void LLWearableHoldingPattern::clearCOFLinksForMissingWearables()
//{
//  for (found_list_t::iterator it = getFoundList().begin(); it != getFoundList().end(); ++it)
//  {
//      LLFoundData &data = *it;
//      if ((data.mWearableType < LLWearableType::WT_COUNT) && (!data.mWearable))
//      {
//          // Wearable link that was never resolved; remove links to it from COF
//          LL_INFOS("Avatar") << self_av_string() << "HP " << index() << " removing link for unresolved item " << data.mItemID.asString() << LL_ENDL;
//          LLAppearanceMgr::instance().removeCOFItemLinks(data.mItemID);
//      }
//  }
//}

// [SL:KB] - Patch: Appearance-COFCorruption | Checked: 2010-04-14 (Catznip-2.0)
bool LLWearableHoldingPattern::pollStopped()
{
    serviceRecoverySources();
    // We have to keep on polling until we're sure that all callbacks have completed or they'll cause a crash
    if ( (isFetchCompleted()) && (isMissingCompleted()) )
    {
        delete this;
        return true;
    }
    return false;
}
// [/SL:KB]

bool LLWearableHoldingPattern::pollMissingWearables()
{
    if (!isMostRecent())
    {
        // runway skip here?
        LL_WARNS() << self_av_string() << "skipping because LLWearableHolding pattern is invalid (superceded by later outfit request)" << LL_ENDL;

// [SL:KB] - Patch: Appearance-COFCorruption | Checked: 2010-04-14 (Catznip-2.0)
        // If we were signalled to stop then we shouldn't do anything else except poll for when it's safe to delete ourselves
        doOnIdleRepeating(boost::bind(&LLWearableHoldingPattern::pollStopped, this));
        return true;
// [/SL:KB]
    }

    bool timed_out = isTimedOut();
    bool missing_completed = isMissingCompleted();
    bool done = timed_out || missing_completed;

    if (!done)
    {
        LL_INFOS("Avatar") << self_av_string() << "HP " << index() << " polling missing wearables, waiting for items " << mTypesToRecover.size()
                << " links " << mTypesToLink.size()
                << " wearables, timed out " << timed_out
                << " elapsed " << mWaitTime.getElapsedTimeF32()
                << " done " << done << LL_ENDL;
    }

    if (done)
    {
        if (isMostRecent())
        {
            selfStopPhase("get_missing_wearables_2");
        }

        gAgentAvatarp->debugWearablesLoaded();

        // BAP - if we don't call clearCOFLinksForMissingWearables()
        // here, we won't have to add the link back in later if the
        // wearable arrives late.  This is to avoid corruption of
        // wearable ordering info.  Also has the effect of making
        // unworn item links visible in the COF under some
        // circumstances.

        //clearCOFLinksForMissingWearables();
        onAllComplete();
    }
    return done;
}

// Handle wearables that arrived after the timeout period expired.
void LLWearableHoldingPattern::handleLateArrivals()
{
    // Only safe to run if we have previously finished the missing
    // wearables and other processing - otherwise we could be in some
    // intermediate state - but have not been superceded by a later
    // outfit change request.
    if (mLateArrivals.size() == 0)
    {
        // Nothing to process.
        return;
    }
    if (!isMostRecent())
    {
        LL_WARNS() << self_av_string() << "Late arrivals not handled - outfit change no longer valid" << LL_ENDL;
    }
    if (!mIsAllComplete)
    {
        LL_WARNS() << self_av_string() << "Late arrivals not handled - in middle of missing wearables processing" << LL_ENDL;
    }

    LL_INFOS("Avatar") << self_av_string() << "HP " << index() << " need to handle " << mLateArrivals.size() << " late arriving wearables" << LL_ENDL;

    // Update mFoundList using late-arriving wearables.
    std::set<LLWearableType::EType> replaced_types;
    for (LLWearableHoldingPattern::found_list_t::iterator iter = getFoundList().begin();
         iter != getFoundList().end(); ++iter)
    {
        LLFoundData& data = *iter;
        for (std::set<LLViewerWearable*>::iterator wear_it = mLateArrivals.begin();
             wear_it != mLateArrivals.end();
             ++wear_it)
        {
            LLViewerWearable *wearable = *wear_it;

            if(wearable->getAssetID() == data.mAssetID)
            {
                data.mWearable = wearable;

                replaced_types.insert(data.mWearableType);

                // BAP - if we didn't call
                // clearCOFLinksForMissingWearables() earlier, we
                // don't need to restore the link here.  Fixes
                // wearable ordering problems.

                // LLAppearanceMgr::instance().addCOFItemLink(data.mItemID,false);

                // BAP failing this means inventory or asset server
                // are corrupted in a way we don't handle.
                llassert((data.mWearableType < LLWearableType::WT_COUNT) && (wearable->getType() == data.mWearableType));
                break;
            }
        }
    }

    // Remove COF links for any default wearables previously used to replace the late arrivals.
    // All this pussyfooting around with a while loop and explicit
    // iterator incrementing is to allow removing items from the list
    // without clobbering the iterator we're using to navigate.
    LLWearableHoldingPattern::found_list_t::iterator iter = getFoundList().begin();
    while (iter != getFoundList().end())
    {
        LLFoundData& data = *iter;

        // If an item of this type has recently shown up, removed the corresponding replacement wearable from COF.
        if (data.mWearable && data.mIsReplacement &&
            replaced_types.find(data.mWearableType) != replaced_types.end())
        {
            LLAppearanceMgr::instance().removeCOFItemLinks(data.mItemID);
            std::list<LLFoundData>::iterator clobber_ator = iter;
            ++iter;
            getFoundList().erase(clobber_ator);
        }
        else
        {
            ++iter;
        }
    }

    // Clear contents of late arrivals.
    mLateArrivals.clear();

    // Update appearance based on mFoundList
    LLAppearanceMgr::instance().updateAgentWearables(this);
}

void LLWearableHoldingPattern::resetTime(F32 timeout)
{
    mWaitTime.reset();
    mWaitTime.setTimerExpirySec(timeout);
}

LLAdmission LLWearableHoldingPattern::prepareDuplicateAsset(LLFoundData& data, LLViewerWearable* wearable) try
{
    if (data.mPreparedUpdateAdmitted) return LLAdmission::admitted(data.mItemID);
    if (data.mPreparedPaused || (data.mDuplicateOriginal && !data.mPreparedTimer.hasExpired()))
        return LLAdmission::refused(LLAdmission::Code::Busy);
    if (!isMostRecent() || gDisconnected) return LLAdmission::refused(LLAdmission::Code::Closed);
    data.mDuplicateOriginal = wearable;
    if (!data.mPreparedWearable)
    {
        if (mPreparedAssetCount >= 1024) return pauseDuplicateAsset(data, LLAdmission::refused(LLAdmission::Code::TooLarge));
        data.mPreparedWearable = LLWearableList::instance().createCopy(wearable, wearable->getName());
        ++mPreparedAssetCount;
    }
    const auto* original = gInventory.getItem(data.mItemID);
    if (!original) return pauseDuplicateAsset(data, LLAdmission::refused(LLAdmission::Code::Unavailable));
    LLPointer<LLViewerInventoryItem> snapshot = new LLViewerInventoryItem(original);
    snapshot->setAssetUUID(data.mPreparedWearable->getAssetID());
    snapshot->setTransactionID(data.mPreparedWearable->getTransactionID());
    if (!data.mPreparedCallback)
        data.mPreparedCallback = new LLBoostFuncInventoryCallback(
            [weak = recoveryLifetime(), this, item = data.mItemID, originalAsset = data.mAssetID,
                prepared = data.mPreparedWearable](const LLUUID& id)
            { if (!weak.expired() && id.notNull()) commitDuplicateAsset(item, originalAsset, prepared); });
    const auto status = LLAppearanceMgr::instance().tryUpdateWearableAsset(snapshot, data.mPreparedCallback);
    if (status.accepted())
    {
        data.mPreparedUpdateAdmitted = true; // source owns original update and callback, NEVER replay
        data.mPreparedCallback = nullptr;
    }
    return status.accepted() ? status : pauseDuplicateAsset(data, status);
}
catch (const std::bad_alloc&) { return pauseDuplicateAsset(data, LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }

LLAdmission LLWearableHoldingPattern::pauseDuplicateAsset(LLFoundData& data, const LLAdmission& status)
{
    data.mPreparedTimer.setTimerExpirySec(0.25f);
    if (status.retryLater() && (status.code() == LLAdmission::Code::Busy || ++data.mPreparedAllocationAttempts < 3)) return status;
    data.mPreparedPaused = true;
    LL_WARNS("Inventory") << "Duplicate wearable update paused with prepared source retained" << LL_ENDL;
    try
    {
        LLSD args; args["MESSAGE"] = "A duplicate-wearable update is paused with its prepared asset retained. Read your outfit state before retrying. No admitted update has been repeated.";
        LLNotificationsUtil::add("GenericAlert", args);
    }
    catch (const std::bad_alloc&) {} // notice only, original intent stays retained
    return status;
}

void LLWearableHoldingPattern::commitDuplicateAsset(const LLUUID& item, const LLUUID& original,
    LLViewerWearable* prepared)
{
    if (!isMostRecent()) return;
    for (auto& data : mFoundList)
        if (data.mItemID == item && data.mAssetID == original && data.mPreparedWearable == prepared)
        {
            data.mWearable = prepared; data.mAssetID = prepared->getAssetID();
            if (mIsAllComplete) LLAppearanceMgr::instance().updateAgentWearables(this);
            return;
        }
}

void LLWearableHoldingPattern::onWearableAssetFetch(LLViewerWearable *wearable)
{
    if (!isMostRecent())
    {
        LL_WARNS() << self_av_string() << "skipping because LLWearableHolding pattern is invalid (superceded by later outfit request)" << LL_ENDL;
    }

    mResolved += 1;  // just counting callbacks, not successes.
    LL_DEBUGS("Avatar") << self_av_string() << "HP " << index() << " resolved " << mResolved << "/" << getFoundList().size() << LL_ENDL;
    if (!wearable)
    {
        LL_WARNS() << self_av_string() << "no wearable found" << LL_ENDL;
    }

    if (mFired)
    {
        LL_WARNS() << self_av_string() << "called after holder fired" << LL_ENDL;
        if (wearable)
        {
            mLateArrivals.insert(wearable);
            if (mIsAllComplete)
            {
                handleLateArrivals();
            }
        }
        return;
    }

    if (!wearable)
    {
        return;
    }

    U32 use_count = 0;
    for (LLWearableHoldingPattern::found_list_t::iterator iter = getFoundList().begin();
        iter != getFoundList().end(); ++iter)
    {
        LLFoundData& data = *iter;
        if (wearable->getAssetID() == data.mAssetID)
        {
            // Failing this means inventory or asset server are corrupted in a way we don't handle.
            if ((data.mWearableType >= LLWearableType::WT_COUNT) || (wearable->getType() != data.mWearableType))
            {
                LL_WARNS() << self_av_string() << "recovered wearable but type invalid. inventory wearable type: " << data.mWearableType << " asset wearable type: " << wearable->getType() << LL_ENDL;
                break;
            }

            if (use_count == 0)
            {
                data.mWearable = wearable;
                use_count++;
            }
            else
            {
                LLViewerInventoryItem* wearable_item = gInventory.getItem(data.mItemID);
                if (wearable_item && wearable_item->isFinished() && wearable_item->getPermissions().allowModifyBy(gAgentID))
                {
                    // We can't edit and do some other interactions with same asset twice, copy it
                    // Note: can't update incomplete items. Usually attached from previous viewer build, but
                    // consider adding fetch and completion callback
                    const auto status = prepareDuplicateAsset(data, wearable);
                    if (status.accepted()) ++use_count;
                    else if (!status.retryLater()) inventory_operation_admitted(status);
                }
                else
                {
                    // Note: technically a bug, LLViewerWearable can identify only one item id at a time,
                    // yet we are tying it to multiple items here.
                    // LLViewerWearable need to support more then one item.
                    LL_WARNS() << "Same LLViewerWearable is used by multiple items! " << wearable->getAssetID() << LL_ENDL;
                    data.mWearable = wearable;
                }
            }
        }
    }

    if (use_count > 1)
    {
        LL_WARNS() << "Copying wearable, multiple asset id uses! " << wearable->getAssetID() << LL_ENDL;
        gInventory.notifyObservers();
    }
}

static void onWearableAssetFetch(LLViewerWearable* wearable, void* data)
{
    LLWearableHoldingPattern* holder = (LLWearableHoldingPattern*)data;
    holder->onWearableAssetFetch(wearable);
}


static void removeDuplicateItems(LLInventoryModel::item_array_t& items)
{
    LLInventoryModel::item_array_t new_items;
    std::set<LLUUID> items_seen;
    std::deque<LLViewerInventoryItem*> tmp_list;
    // Traverse from the front and keep the first of each item
    // encountered, so we actually keep the *last* of each duplicate
    // item.  This is needed to give the right priority when adding
    // duplicate items to an existing outfit.
    for (S32 i = static_cast<S32>(items.size()) - 1; i >= 0; i--)
    {
        LLViewerInventoryItem *item = items.at(i);
        LLUUID item_id = item->getLinkedUUID();
        if (items_seen.find(item_id)!=items_seen.end())
            continue;
        items_seen.insert(item_id);
        tmp_list.push_front(item);
    }
    for (std::deque<LLViewerInventoryItem*>::iterator it = tmp_list.begin();
         it != tmp_list.end();
         ++it)
    {
        new_items.push_back(*it);
    }
    items = new_items;
}

//=========================================================================

const std::string LLAppearanceMgr::sExpectedTextureName = "OutfitPreview";

// [SL:KB] - Patch: Appearance-WearableDuplicateAssets | Checked: 2015-06-30 (Catznip-3.7)
static void removeDuplicateWearableItemsByAssetID(LLInventoryModel::item_array_t& items)
{
    std::set<LLUUID> idsAsset;
    items.erase(std::remove_if(items.begin(), items.end(),
        [&idsAsset](const LLViewerInventoryItem* pItem)
        {
            if (pItem->isWearableType())
            {
                const LLUUID& idAsset = pItem->getAssetUUID();
                if ( (idAsset.notNull()) &&  (idsAsset.end() != idsAsset.find(idAsset)) )
                    return true;
                idsAsset.insert(idAsset);
            }
            return false;
        }), items.end());
}
// [/SL:KB]

const LLUUID LLAppearanceMgr::getCOF() const
{
    return mCOFID;
}

S32 LLAppearanceMgr::getCOFVersion() const
{
    LLViewerInventoryCategory *cof = gInventory.getCategory(getCOF());
    if (cof)
    {
        return cof->getVersion();
    }
    else
    {
        return LLViewerInventoryCategory::VERSION_UNKNOWN;
    }
}

void LLAppearanceMgr::initCOFID()
{
    mCOFID = gInventory.findCategoryUUIDForType(LLFolderType::FT_CURRENT_OUTFIT);
}

// The base outfit link only depends on the COF contents, on the linked folders'
// preferred types and on their parents (trash check), so the answer is reused while
// the inventory structure generation is unchanged (any add/remove/move/update/change
// mask bumps it). Client-only cache; nothing is sent to the server from here.
const LLViewerInventoryItem* LLAppearanceMgr::getBaseOutfitLink()
{
    const LLUUID cof_id = getCOF();
    const U64 generation = gInventory.getStructureGeneration();
    if (mBaseOutfitCacheValid && mBaseOutfitCacheGeneration == generation && mBaseOutfitCacheCOF == cof_id)
    {
        const LLViewerInventoryItem* cached = mBaseOutfitCacheLinkID.notNull() ? gInventory.getItem(mBaseOutfitCacheLinkID) : nullptr;
        // Defensive: a non-null answer must still be a link sitting in the COF.
        if (mBaseOutfitCacheLinkID.isNull() || (cached && cached->getParentUUID() == cof_id))
        {
            if (LLInventoryModel::verifyCaches())
            {
                const LLViewerInventoryItem* slow = getBaseOutfitLinkUncached();
                if (slow != cached)
                {
                    LL_WARNS("InventoryCacheVerify") << "getBaseOutfitLink mismatch: cached "
                        << mBaseOutfitCacheLinkID << " actual " << (slow ? slow->getUUID() : LLUUID::null)
                        << " generation " << generation << LL_ENDL;
                    return slow;
                }
            }
            return cached;
        }
    }

    const LLViewerInventoryItem* result = getBaseOutfitLinkUncached();
    mBaseOutfitCacheValid = true;
    mBaseOutfitCacheGeneration = generation;
    mBaseOutfitCacheCOF = cof_id;
    mBaseOutfitCacheLinkID = result ? result->getUUID() : LLUUID::null;
    return result;
}

const LLViewerInventoryItem* LLAppearanceMgr::getBaseOutfitLinkUncached()
{
    const LLUUID& current_outfit_cat = getCOF();
    LLInventoryModel::cat_array_t cat_array;
    LLInventoryModel::item_array_t item_array;
    // Can't search on FT_OUTFIT since links to categories return FT_CATEGORY for type since they don't
    // return preferred type.
    LLIsType is_category( LLAssetType::AT_CATEGORY );
    gInventory.collectDescendentsIf(current_outfit_cat,
                                    cat_array,
                                    item_array,
                                    false,
                                    is_category);
    for (LLInventoryModel::item_array_t::const_iterator iter = item_array.begin();
         iter != item_array.end();
         iter++)
    {
        const LLViewerInventoryItem *item = (*iter);
        const LLViewerInventoryCategory *cat = item->getLinkedCategory();
        if (cat && cat->getPreferredType() == LLFolderType::FT_OUTFIT)
        {
            const LLUUID parent_id = cat->getParentUUID();
            LLViewerInventoryCategory*  parent_cat =  gInventory.getCategory(parent_id);
            // if base outfit moved to trash it means that we don't have base outfit
            if (parent_cat != NULL && parent_cat->getPreferredType() == LLFolderType::FT_TRASH)
            {
                return NULL;
            }
            return item;
        }
    }
    return NULL;
}

bool LLAppearanceMgr::getBaseOutfitName(std::string& name)
{
    const LLViewerInventoryItem* outfit_link = getBaseOutfitLink();
    if(outfit_link)
    {
        const LLViewerInventoryCategory *cat = outfit_link->getLinkedCategory();
        if (cat)
        {
            name = cat->getName();
            return true;
        }
    }
    return false;
}

const LLUUID LLAppearanceMgr::getBaseOutfitUUID()
{
    const LLViewerInventoryItem* outfit_link = getBaseOutfitLink();
    if (!outfit_link || !outfit_link->getIsLinkType()) return LLUUID::null;

    const LLViewerInventoryCategory* outfit_cat = outfit_link->getLinkedCategory();
    if (!outfit_cat) return LLUUID::null;

    if (outfit_cat->getPreferredType() != LLFolderType::FT_OUTFIT)
    {
        LL_WARNS() << "Expected outfit type:" << LLFolderType::FT_OUTFIT << " but got type:" << outfit_cat->getType() << " for folder name:" << outfit_cat->getName() << LL_ENDL;
        return LLUUID::null;
    }

    return outfit_cat->getUUID();
}

void wear_on_avatar_cb(const LLUUID& inv_item, bool do_replace = false)
{
    if (inv_item.isNull())
        return;

    LLViewerInventoryItem *item = gInventory.getItem(inv_item);
    if (item)
    {
        LLAppearanceMgr::instance().wearItemOnAvatar(inv_item, true, do_replace);
    }
}

struct LLAppearanceMgr::ItemWearBudget
{
    size_t count = 0, bytes = 0;
};

struct LLAppearanceMgr::ItemWearAdmission
{
    // First member is destroyed last, after all captured owners/storage. This
    // keeps quota live through callback destruction/reentry and retired jobs.
    struct Lease
    {
        std::shared_ptr<ItemWearBudget> budget;
        size_t bytes = 0;
        ~Lease() { if (budget) { budget->bytes -= bytes; --budget->count; } }
        void reserve(const std::shared_ptr<ItemWearBudget>& owner, size_t charge)
        { budget = owner; bytes = charge; budget->bytes += charge; ++budget->count; }
        void add(size_t charge) { bytes += charge; budget->bytes += charge; }
        void release(size_t charge) { bytes -= charge; budget->bytes -= charge; }
    } lease;
    enum class Stage { Start, CopyReady, CopyWait, Plan, RemoveReady, RemoveWait,
        LinkReady, LinkWait, AttachReady, Done };
    enum class ReceiptKind { Copy, Remove, Link };
    struct Row
    {
        LLUUID original, resolved;
        bool replace = false;
        bool immediateDelete = false;
        Stage stage = Stage::Start;
        uuid_vec_t removals;
        size_t removeCursor = 0;
        LLPointer<LLInventoryCallback> receipt;
    };
    struct Receipt : LLInventoryCallback
    {
        std::weak_ptr<ItemWearAdmission> owner;
        size_t row;
        ReceiptKind kind;
        size_t step;
        bool terminal = false;
        Receipt(const std::shared_ptr<ItemWearAdmission>& source, size_t index, ReceiptKind k)
            : owner(source), row(index), kind(k), step(source->rows[index].removeCursor) {}
        void fire(const LLUUID& id) override
        {
            const auto source = owner.lock();
            if (terminal || !source || row >= source->rows.size() || source->cancelled) return;
            auto& entry = source->rows[row];
            const Stage expected = kind == ReceiptKind::Copy ? Stage::CopyWait
                : kind == ReceiptKind::Remove ? Stage::RemoveWait : Stage::LinkWait;
            if (entry.stage != expected || (kind == ReceiptKind::Remove && entry.removeCursor != step)) return;
            terminal = true; // duplicate/late callback can never advance a later phase
            if (id.isNull())
            {
                source->uncertain = true;
                source->needsNotice = true;
                return; // an accepted failure is not permission to resend
            }
            if (kind == ReceiptKind::Copy)
            {
                entry.resolved = id; // preserve confirmed library copy through later Busy
                entry.stage = Stage::Plan;
            }
            else if (kind == ReceiptKind::Remove)
            {
                ++entry.removeCursor;
                entry.stage = Stage::RemoveReady;
            }
            else
            {
                entry.stage = Stage::Done; // commit before arbitrary callback reentry/allocation
                auto callback = source->callback;
                if (callback) callback->fire(id);
            }
            source->timer.setTimerExpirySec(0.f);
        }
    };
    LLUUID id;
    uuid_vec_t ids;
    std::vector<Row> rows;
    size_t cursor = 0, charge = 0, callbackBytes = 0;
    const LLInventoryCallback* callbackIdentity = nullptr;
    LLPointer<LLInventoryCallback> callback;
    bool doUpdate = false, replace = false;
    bool paused = false, uncertain = false, cancelled = false, needsNotice = false;
    U32 allocationAttempts = 0;
    LLTimer timer;
    LLUUID prompt;
};

LLAdmission LLAppearanceMgr::tryWearItemsOnAvatar(const uuid_vec_t& ids,
    bool do_update, bool replace, const LLPointer<LLInventoryCallback>& cb,
    size_t retainedCallbackBytes) try
{
    if (mStoppingItemWear || !mActive || LLApp::isExiting() || gDisconnected) return LLAdmission::refused(LLAdmission::Code::Closed);
    if (ids.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (ids.size() > MAX_ITEM_WEAR_IDS || retainedCallbackBytes > ITEM_WEAR_BYTE_LIMIT - 4096)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    for (size_t i = 0; i < mItemWearCount; ++i)
    {
        const auto& source = mItemWearJobs[(mItemWearHead + i) % MAX_ITEM_WEAR_JOBS];
        if (source->ids == ids && source->doUpdate == do_update && source->replace == replace)
        {
            if (source->callbackIdentity != cb.get() || source->callbackBytes != retainedCallbackBytes)
                return LLAdmission::refused(LLAdmission::Code::Busy);
            if (!source->uncertain)
            {
                source->paused = false;
                source->allocationAttempts = 0;
                source->timer.setTimerExpirySec(0.f);
            }
            return LLAdmission::admitted(source->id);
        }
    }
    if (!mItemWearBudget) mItemWearBudget = std::make_shared<ItemWearBudget>();
    if (mItemWearCount == MAX_ITEM_WEAR_JOBS || mItemWearBudget->count == MAX_ITEM_WEAR_JOBS)
        return LLAdmission::refused(LLAdmission::Code::Busy);
    const size_t estimate = sizeof(ItemWearAdmission) + ids.size() *
        (sizeof(LLUUID) + sizeof(ItemWearAdmission::Row)) + 4096 + retainedCallbackBytes;
    if (estimate > ITEM_WEAR_BYTE_LIMIT || mItemWearBudget->bytes > ITEM_WEAR_BYTE_LIMIT - estimate)
        return LLAdmission::refused(LLAdmission::Code::Busy);
    auto source = std::make_shared<ItemWearAdmission>();
    source->ids = ids;
    source->rows.reserve(ids.size());
    for (size_t i = 0; i < ids.size(); ++i)
    {
        ItemWearAdmission::Row row;
        row.original = row.resolved = ids[i];
        row.replace = replace && i == 0;
        source->rows.push_back(row);
    }
    source->charge = sizeof(ItemWearAdmission) + source->ids.capacity() * sizeof(LLUUID)
        + source->rows.capacity() * sizeof(ItemWearAdmission::Row) + 4096 + retainedCallbackBytes;
    if (source->charge > ITEM_WEAR_BYTE_LIMIT || mItemWearBudget->bytes > ITEM_WEAR_BYTE_LIMIT - source->charge)
        return LLAdmission::refused(LLAdmission::Code::Busy);
    source->id.generate();
    source->doUpdate = do_update;
    source->replace = replace;
    source->callbackIdentity = cb.get();
    source->callbackBytes = retainedCallbackBytes;
    source->lease.reserve(mItemWearBudget, source->charge);
    source->callback = cb; // borrowed source is retained only after all refusal gates
    source->timer.setTimerExpirySec(0.f);
    const LLUUID token = source->id;
    mItemWearJobs[(mItemWearHead + mItemWearCount) % MAX_ITEM_WEAR_JOBS] = std::move(source);
    ++mItemWearCount; // Accepted source ownership, BEFORE any local/COF change
    return LLAdmission::admitted(token);
}
catch (const std::bad_alloc&)
{
    return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
}

LLAdmission LLAppearanceMgr::tryWearItemOnAvatar(const LLUUID& id, bool do_update,
    bool replace, const LLPointer<LLInventoryCallback>& cb, size_t retainedCallbackBytes) try
{
    uuid_vec_t ids; ids.push_back(id);
    return tryWearItemsOnAvatar(ids, do_update, replace, cb, retainedCallbackBytes);
}
catch (const std::bad_alloc&)
{
    return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
}

void LLAppearanceMgr::wearItemsOnAvatar(const uuid_vec_t& ids, bool do_update,
    bool replace, LLPointer<LLInventoryCallback> cb)
{
    const auto admission = tryWearItemsOnAvatar(ids, do_update, replace, cb);
    if (!admission.accepted()) inventory_operation_admitted(admission);
}

void LLAppearanceMgr::wearItemOnAvatar(const LLUUID& id, bool do_update,
    bool replace, LLPointer<LLInventoryCallback> cb)
{
    const auto admission = tryWearItemOnAvatar(id, do_update, replace, cb);
    if (!admission.accepted()) inventory_operation_admitted(admission);
}

bool LLAppearanceMgr::itemWearPrompt(const LLSD& notification, const LLSD& response)
{
    if (!LLAppearanceMgr::instanceExists()) return false;
    auto& mgr = LLAppearanceMgr::instance();
    const LLUUID id = notification["payload"]["wear_source"].asUUID();
    for (size_t i = 0; i < mgr.mItemWearCount; ++i)
    {
        const auto& source = mgr.mItemWearJobs[(mgr.mItemWearHead + i) % MAX_ITEM_WEAR_JOBS];
        if (source->id != id || source->prompt != notification["id"].asUUID()) continue;
        source->prompt.setNull();
        const bool yes = LLNotificationsUtil::getSelectedOption(notification, response) == 0;
        if (source->uncertain || !yes)
        {
            if (source->uncertain && !yes) return false; // keep the read/verification hold
            source->cancelled = true; // explicit discard of tracking/unsent suffix, never replay
            auto callback = source->callback;
            if (callback) callback->fire(LLUUID::null);
        }
        else
        {
            source->paused = false;
            source->allocationAttempts = 0;
            source->timer.setTimerExpirySec(0.f);
        }
        return false;
    }
    return false;
}

void LLAppearanceMgr::pauseItemWearAdmission(const std::shared_ptr<ItemWearAdmission>& source,
    const LLAdmission& status, bool uncertain)
{
    source->timer.setTimerExpirySec(0.25f);
    if (!uncertain && status.retryLater())
    {
        if (status.code() == LLAdmission::Code::Busy) return;
        if (++source->allocationAttempts < 3) return;
    }
    source->paused = true;
    source->uncertain |= uncertain;
    if (source->prompt.notNull()) return;
    try
    {
        LLSD args, payload;
        args["MESSAGE"] = source->uncertain
            ? "A wear operation has an uncertain server outcome. It has not been repeated. Read your outfit state before continuing. Yes releases tracking after verification; Cancel keeps it."
            : "A wear operation is paused with its original IDs and callback retained. Retry its unsent work? Cancel discards only unsent work; admitted steps are never replayed.";
        payload["wear_source"] = source->id;
        const auto prompt = LLNotificationsUtil::add("GenericAlertYesCancel", args, payload, &LLAppearanceMgr::itemWearPrompt);
        if (prompt) source->prompt = prompt->getID();
    }
    catch (const std::bad_alloc&) {}
}

void LLAppearanceMgr::serviceItemWearAdmissions()
{
    if (mServicingItemWear || !mItemWearCount || LLApp::isExiting() || gDisconnected) return;
    struct Guard { bool& flag; Guard(bool& value):flag(value){flag=true;} ~Guard(){flag=false;} } guard(mServicingItemWear);
    const auto source = mItemWearJobs[mItemWearHead];
    if (source->needsNotice)
    {
        source->needsNotice = false;
        pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::Unavailable), true);
    }
    if (source->cancelled || source->cursor == source->rows.size())
    {
        const auto prompt = LLNotifications::instance().find(source->prompt);
        source->prompt.setNull();
        if (prompt) { try { LLNotifications::instance().cancel(prompt); } catch (const std::bad_alloc&) {} }
        source->callback = nullptr; // lease keeps quota live through arbitrary destructor reentry
        if (!mItemWearCount || mItemWearJobs[mItemWearHead] != source) return; // cleanup/reentry retired it
        uuid_vec_t().swap(source->ids);
        std::vector<ItemWearAdmission::Row>().swap(source->rows);
        mItemWearJobs[mItemWearHead].reset();
        mItemWearHead = (mItemWearHead + 1) % MAX_ITEM_WEAR_JOBS;
        --mItemWearCount;
        return;
    }
    if (source->paused && !source->uncertain && source->cursor < source->rows.size()
        && source->rows[source->cursor].stage == ItemWearAdmission::Stage::AttachReady
        && attachment_rez_has_admission(source->rows[source->cursor].resolved))
    {
        source->paused = false; // consume an already-owned child receipt, never resend
        source->allocationAttempts = 0;
        source->timer.setTimerExpirySec(0.f);
    }
    if (source->paused || !source->timer.hasExpired()) return;
    try { serviceItemWearAdmission(source); }
    catch (const std::bad_alloc&)
    { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
}

void LLAppearanceMgr::serviceItemWearAdmission(const std::shared_ptr<ItemWearAdmission>& source)
{
    using Stage = ItemWearAdmission::Stage;
    using Kind = ItemWearAdmission::ReceiptKind;
    if (getCOF().isNull())
    { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::Busy)); return; }
    size_t turns = 0;
    while (source->cursor < source->rows.size() && turns++ < 16)
    {
        auto& row = source->rows[source->cursor];
        if (row.stage == Stage::Done)
        {
            const size_t bytes = row.removals.capacity() * sizeof(LLUUID);
            uuid_vec_t().swap(row.removals);
            source->charge -= bytes; source->lease.release(bytes);
            row.receipt = nullptr;
            ++source->cursor;
            continue;
        }
        if (row.stage == Stage::CopyWait || row.stage == Stage::RemoveWait || row.stage == Stage::LinkWait) return;
        if (row.stage == Stage::AttachReady)
        {
            const auto admission = try_rez_attachment(row.resolved, nullptr, row.replace);
            if (admission.accepted()) { row.stage = Stage::Done; continue; }
            if (admission.code() == LLAdmission::Code::Busy && attachment_rez_waiting_for_user(row.resolved))
            { source->timer.setTimerExpirySec(0.25f); return; }
            pauseItemWearAdmission(source, admission);
            return;
        }
        auto* item = gInventory.getItem(row.resolved);
        if (!item || row.resolved.isNull())
        { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::Unavailable)); return; }
        if (row.stage == Stage::Start)
        {
            if (gInventory.isObjectDescendentOf(row.original, gInventory.getLibraryRootFolderID())) row.stage = Stage::CopyReady;
            else row.stage = Stage::Plan;
        }
        if (row.stage == Stage::CopyReady)
        {
            if (!row.receipt) row.receipt = new ItemWearAdmission::Receipt(source, source->cursor, Kind::Copy);
            row.stage = Stage::CopyWait;
            const auto admission = copy_inventory_item(gAgent.getID(), item->getPermissions().getOwner(),
                row.original, LLUUID::null, std::string(), row.receipt);
            if (!admission.accepted()) { row.stage = Stage::CopyReady; pauseItemWearAdmission(source, admission); }
            return;
        }
        if (row.stage == Stage::Plan)
        {
            row.receipt = nullptr;
            if (!gInventory.isObjectDescendentOf(row.resolved, gInventory.getRootFolderID())
                || gInventory.isObjectDescendentOf(row.resolved, gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH)))
            { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::Unsupported)); return; }
            if (isLinkedInCOF(row.resolved)) { row.stage = Stage::Done; continue; }
            if (rlv_handler_t::isEnabled() && !rlvPredCanWearItem(item, row.replace ? RLV_WEAR_REPLACE : RLV_WEAR_ADD))
            { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::Unsupported)); return; }
            if (item->getType() == LLAssetType::AT_OBJECT) { row.stage = Stage::AttachReady; continue; }
            if (item->getType() != LLAssetType::AT_CLOTHING && item->getType() != LLAssetType::AT_BODYPART)
            { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::Unsupported)); return; }
            if (item->getType() == LLAssetType::AT_CLOTHING && !gAgentWearables.areWearablesLoaded())
            { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::Busy)); return; }
            const auto type = item->getWearableType();
            const S32 count = gAgentWearables.getWearableCount(type);
            LLUUID replaced;
            const bool bodypart = item->getType() == LLAssetType::AT_BODYPART;
            if (!bodypart && ((row.replace && count) || !gAgentWearables.canAddWearable(type)) && count)
                replaced = gAgentWearables.getWearableItemID(type, count - 1);
            LLInventoryModel::cat_array_t* cats;
            LLInventoryModel::item_array_t* links;
            gInventory.getDirectDescendentsOf(getCOF(), cats, links);
            const size_t countLinks = links ? links->size() : 0;
            if (countLinks > MAX_ITEM_WEAR_IDS)
            { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
            const size_t reserve = countLinks * sizeof(LLUUID);
            if (mItemWearBudget->bytes > ITEM_WEAR_BYTE_LIMIT - reserve)
            { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::Busy)); return; }
            uuid_vec_t planned;
            planned.reserve(countLinks);
            const size_t actual = planned.capacity() * sizeof(LLUUID);
            if (actual > ITEM_WEAR_BYTE_LIMIT || mItemWearBudget->bytes > ITEM_WEAR_BYTE_LIMIT - actual)
            { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::Busy)); return; }
            if (links) for (const auto& link : *links)
            {
                if (link->getIsLinkType() && ((bodypart && link->getWearableType() == type)
                    || (replaced.notNull() && link->getLinkedUUID() == replaced)))
                {
                    if (rlv_handler_t::isEnabled() && !rlvPredCanRemoveItem(link))
                    { pauseItemWearAdmission(source, LLAdmission::refused(LLAdmission::Code::Unsupported)); return; }
                    planned.push_back(link->getUUID());
                }
            }
            LLPointer<LLInventoryCallback> update;
            if (!source->callback && source->doUpdate)
                update = new LLUpdateAppearanceAndEditWearableOnDestroy(row.resolved);
            // Commit the read-only plan once, after every allocating step.
            row.removals = std::move(planned);
            source->lease.add(actual); source->charge += actual;
            if (update) source->callback = update;
            row.immediateDelete = !bodypart;
            row.stage = Stage::RemoveReady;
        }
        if (row.stage == Stage::RemoveReady)
        {
            if (row.removeCursor == row.removals.size())
            { row.receipt = nullptr; row.stage = Stage::LinkReady; continue; }
            const auto* previous = static_cast<ItemWearAdmission::Receipt*>(row.receipt.get());
            if (!previous || previous->kind != Kind::Remove || previous->step != row.removeCursor)
                row.receipt = new ItemWearAdmission::Receipt(source, source->cursor, Kind::Remove);
            row.stage = Stage::RemoveWait;
            const auto admission = remove_inventory_item(row.removals[row.removeCursor], row.receipt, row.immediateDelete);
            if (!admission.accepted()) { row.stage = Stage::RemoveReady; pauseItemWearAdmission(source, admission); }
            return;
        }
        if (row.stage == Stage::LinkReady)
        {
            if (!row.receipt) row.receipt = new ItemWearAdmission::Receipt(source, source->cursor, Kind::Link);
            row.stage = Stage::LinkWait;
            const auto admission = link_inventory_object(getCOF(), row.resolved, row.receipt);
            if (!admission.accepted()) { row.stage = Stage::LinkReady; pauseItemWearAdmission(source, admission); }
            return;
        }

    }
    source->timer.setTimerExpirySec(0.f);
}

// Update appearance from outfit folder.
void LLAppearanceMgr::changeOutfit(bool proceed, const LLUUID& category, bool append)
{
    if (!proceed)
        return;
    LLAppearanceMgr::instance().updateCOF(category,append);
}

void LLAppearanceMgr::replaceCurrentOutfit(const LLUUID& new_outfit)
{
    LLViewerInventoryCategory* cat = gInventory.getCategory(new_outfit);
    wearInventoryCategory(cat, false, false);
}

// Remove existing photo link from outfit folder.
void LLAppearanceMgr::removeOutfitPhoto(const LLUUID& outfit_id)
{
    LLInventoryModel::cat_array_t sub_cat_array;
    LLInventoryModel::item_array_t outfit_item_array;
    gInventory.collectDescendents(
        outfit_id,
        sub_cat_array,
        outfit_item_array,
        LLInventoryModel::EXCLUDE_TRASH);
    for (LLViewerInventoryItem* outfit_item : outfit_item_array)
    {
        LLViewerInventoryItem* linked_item = outfit_item->getLinkedItem();
        if (linked_item != NULL)
        {
            if (linked_item->getActualType() == LLAssetType::AT_TEXTURE)
            {
                gInventory.removeItem(outfit_item->getUUID());
            }
        }
        else if (outfit_item->getActualType() == LLAssetType::AT_TEXTURE)
        {
            gInventory.removeItem(outfit_item->getUUID());
        }
    }
}

// Open outfit renaming dialog.
void LLAppearanceMgr::renameOutfit(const LLUUID& outfit_id)
{
    LLViewerInventoryCategory* cat = gInventory.getCategory(outfit_id);
    if (!cat)
    {
        return;
    }

    LLSD args;
    args["NAME"] = cat->getName();

    LLSD payload;
    payload["cat_id"] = outfit_id;

    LLNotificationsUtil::add("RenameOutfit", args, payload, boost::bind(onOutfitRename, _1, _2));
}

// User typed new outfit name.
// static
void LLAppearanceMgr::onOutfitRename(const LLSD& notification, const LLSD& response)
{
    S32 option = LLNotificationsUtil::getSelectedOption(notification, response);
    if (option != 0) return; // canceled

    std::string outfit_name = response["new_name"].asString();
    LLStringUtil::trim(outfit_name);
    if (!outfit_name.empty())
    {
        LLUUID cat_id = notification["payload"]["cat_id"].asUUID();
        rename_category(&gInventory, cat_id, outfit_name);
    }
}

void LLAppearanceMgr::setOutfitLocked(bool locked)
{
    if (mOutfitLocked == locked)
    {
        return;
    }

    mOutfitLocked = locked;
    if (locked)
    {
        mUnlockOutfitTimer->reset();
        mUnlockOutfitTimer->start();
    }
    else
    {
        mUnlockOutfitTimer->stop();
    }

    LLOutfitObserver::instance().notifyOutfitLockChanged();
}

void LLAppearanceMgr::addCategoryToCurrentOutfit(const LLUUID& cat_id)
{
    LLViewerInventoryCategory* cat = gInventory.getCategory(cat_id);
    wearInventoryCategory(cat, false, true);
}

void LLAppearanceMgr::takeOffOutfit(const LLUUID& cat_id)
{
    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    LLFindWearablesEx collector(/*is_worn=*/ true, /*include_body_parts=*/ false);

    gInventory.collectDescendentsIf(cat_id, cats, items, false, collector);

    LLInventoryModel::item_array_t::const_iterator it = items.begin();
    const LLInventoryModel::item_array_t::const_iterator it_end = items.end();
    uuid_vec_t uuids_to_remove;
    for( ; it_end != it; ++it)
    {
        LLViewerInventoryItem* item = *it;
        uuids_to_remove.push_back(item->getUUID());
    }
    removeItemsFromAvatar(uuids_to_remove);

    // deactivate all gestures in the outfit folder
    LLInventoryModel::item_array_t gest_items;
    getDescendentsOfAssetType(cat_id, gest_items, LLAssetType::AT_GESTURE);
    uuid_vec_t gest_ids;
    for(S32 i = 0; i  < gest_items.size(); ++i)
    {
        gest_ids.push_back(gest_items[i]->getLinkedUUID());
    }
    LLGestureMgr::instance().deactivateGestures(gest_ids);
}

// Create a copy of src_id + contents as a subfolder of dst_id.
void LLAppearanceMgr::shallowCopyCategory(const LLUUID& src_id, const LLUUID& dst_id,
    LLPointer<LLInventoryCallback> cb) try
{
    const auto* category = gInventory.getCategory(src_id);
    if (!category) { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::Unavailable)); return; }
    auto source = std::make_shared<MutationSource>();
    source->shallowContents = true; source->finishID = src_id;
    source->rows.emplace_back(MutationSource::Kind::Category, src_id);
    auto& row = source->rows.back(); row.notify = false;
    row.destination = dst_id.isNull() ? gInventory.getRootFolderID() : dst_id;
    row.name = category->getName(); row.thumbnail = category->getThumbnailUUID();
    const auto status = admitMutationSource(source, cb);
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

void LLAppearanceMgr::slamCategoryLinks(const LLUUID& src_id, const LLUUID& dst_id,
                                        bool include_folder_links, LLPointer<LLInventoryCallback> cb)
try
{
    LLInventoryModel::cat_array_t* cats;
    LLInventoryModel::item_array_t* items;
    LLSD contents = LLSD::emptyArray();
    gInventory.getDirectDescendentsOf(src_id, cats, items);
    if (!cats || !items)
    {
        // NULL means the call failed -- cats/items map doesn't exist (note: this does NOT mean
        // that the cat just doesn't have any items or subfolders).
        LLViewerInventoryCategory* category = gInventory.getCategory(src_id);
        if (category)
        {
            LL_WARNS() << "Category '" << category->getName() << "' descendents corrupted, linking content failed." << LL_ENDL;
        }
        else
        {
            LL_WARNS() << "Category could not be retrieved, linking content failed." << LL_ENDL;
        }
        llassert(cats != NULL && items != NULL);

        return;
    }

    if (items->size() > 1024) { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    LL_INFOS() << "copying " << items->size() << " items" << LL_ENDL;
    for (LLInventoryModel::item_array_t::const_iterator iter = items->begin();
         iter != items->end();
         ++iter)
    {
        const LLViewerInventoryItem* item = (*iter);
        switch (item->getActualType())
        {
            case LLAssetType::AT_LINK:
            {
                LL_DEBUGS("Avatar") << "linking inventory item " << item->getName() << LL_ENDL;
                //getActualDescription() is used for a new description
                //to propagate ordering information saved in descriptions of links
                LLSD item_contents;
                item_contents["name"] = item->getName();
                item_contents["desc"] = item->getActualDescription();
                item_contents["linked_id"] = item->getLinkedUUID();
                item_contents["type"] = LLAssetType::AT_LINK;
                contents.append(item_contents);
                break;
            }
            case LLAssetType::AT_LINK_FOLDER:
            {
                LLViewerInventoryCategory *catp = item->getLinkedCategory();
                if (catp && include_folder_links)
                {
                    LL_DEBUGS("Avatar") << "linking inventory folder " << item->getName() << LL_ENDL;
                    LLSD base_contents;
                    base_contents["name"] = catp->getName();
                    base_contents["desc"] = ""; // categories don't have descriptions.
                    base_contents["linked_id"] = catp->getLinkedUUID();
                    base_contents["type"] = LLAssetType::AT_LINK_FOLDER;
                    contents.append(base_contents);
                }
                break;
            }
            default:
            {
                // Linux refuses to compile unless all possible enums are handled. Really, Linux?
                break;
            }
        }
    }
    LLInvCreateLog::Site inv_site("outfit folder copy"); // #461
    auto source = std::make_shared<MutationSource>();
    source->rows.emplace_back(MutationSource::Kind::Slam, dst_id);
    source->rows.back().destination = dst_id;
    source->rows.back().data = contents;
    const auto status = admitMutationSource(source, cb);
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }
// Copy contents of src_id to dst_id.
void LLAppearanceMgr::shallowCopyCategoryContents(const LLUUID& src_id, const LLUUID& dst_id,
                                                      LLPointer<LLInventoryCallback> cb)
try
{
    auto source = std::make_shared<MutationSource>();
    LLInventoryModel::cat_array_t* cats = nullptr;
    LLInventoryModel::item_array_t* items = nullptr;
    gInventory.getDirectDescendentsOf(src_id, cats, items);
    if (!items || items->size() > 1024)
    { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    for (const auto& item : *items)
    {
        const auto type = item->getActualType();
        if (type == LLAssetType::AT_LINK_FOLDER)
        {
            const auto* category = item->getLinkedCategory();
            if (!category || category->getPreferredType() == LLFolderType::FT_OUTFIT) continue;
        }
        else if (type != LLAssetType::AT_LINK && type != LLAssetType::AT_CLOTHING && type != LLAssetType::AT_OBJECT &&
            type != LLAssetType::AT_BODYPART && type != LLAssetType::AT_GESTURE) continue;
        const bool link = type == LLAssetType::AT_LINK || type == LLAssetType::AT_LINK_FOLDER;
        source->rows.emplace_back(link ? MutationSource::Kind::Link : MutationSource::Kind::Copy, item->getUUID());
        auto& row = source->rows.back(); row.destination = dst_id;
        if (link) row.snapshot = new LLViewerInventoryItem(item);
        else { row.owner = item->getPermissions().getOwner(); row.name = item->getName(); }
    }
    const auto status = admitMutationSource(source, cb);
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

bool LLAppearanceMgr::getCanMakeFolderIntoOutfit(const LLUUID& folder_id)
{
    // These are the wearable items that are required for considering this
    // folder as containing a complete outfit.
    U32 required_wearables = 0;
    required_wearables |= 1LL << LLWearableType::WT_SHAPE;
    required_wearables |= 1LL << LLWearableType::WT_SKIN;
    required_wearables |= 1LL << LLWearableType::WT_HAIR;
    required_wearables |= 1LL << LLWearableType::WT_EYES;

    // These are the wearables that the folder actually contains.
    U32 folder_wearables = 0;
    LLInventoryModel::cat_array_t* cats;
    LLInventoryModel::item_array_t* items;
    gInventory.getDirectDescendentsOf(folder_id, cats, items);
    for (LLInventoryModel::item_array_t::const_iterator iter = items->begin();
         iter != items->end();
         ++iter)
    {
        const LLViewerInventoryItem* item = (*iter);
        if (item->isWearableType())
        {
            const LLWearableType::EType wearable_type = item->getWearableType();
            folder_wearables |= 1LL << wearable_type;
        }
    }

    // If the folder contains the required wearables, return true.
    return ((required_wearables & folder_wearables) == required_wearables);
}

bool LLAppearanceMgr::getCanRemoveOutfit(const LLUUID& outfit_cat_id)
{
    // Disallow removing the base outfit.
    if (outfit_cat_id == getBaseOutfitUUID())
    {
        return false;
    }

    // Check if the outfit folder itself is removable.
    if (!get_is_category_removable(&gInventory, outfit_cat_id))
    {
        return false;
    }

    // Check for the folder's non-removable descendants.
    LLFindNonRemovableObjects filter_non_removable;
    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    gInventory.collectDescendentsIf(outfit_cat_id, cats, items, false, filter_non_removable);
    if (!cats.empty() || !items.empty())
    {
        return false;
    }

    return true;
}

// static
bool LLAppearanceMgr::getCanRemoveFromCOF(const LLUUID& outfit_cat_id)
{
    if (gAgentWearables.isCOFChangeInProgress())
    {
        return false;
    }
// [RLVa:KB] - Checked: RLVa-2.0.3
    if ( (RlvActions::isRlvEnabled()) && (RlvFolderLocks::instance().isLockedFolder(outfit_cat_id, RLV_LOCK_REMOVE)) )
    {
        return false;
    }
// [/RLVa:KB]

    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    LLFindWearablesEx is_worn(/*is_worn=*/ true, /*include_body_parts=*/ false);
    gInventory.collectDescendentsIf(outfit_cat_id,
        cats,
        items,
        LLInventoryModel::EXCLUDE_TRASH,
        is_worn);
    return items.size() > 0;
}

// static
bool LLAppearanceMgr::getCanAddToCOF(const LLUUID& outfit_cat_id)
{
    if (gAgentWearables.isCOFChangeInProgress())
    {
        return false;
    }

// [RLVa:KB] - Checked: RLVa-2.0.3
    if ( (RlvActions::isRlvEnabled()) && (RlvFolderLocks::instance().isLockedFolder(outfit_cat_id, RLV_LOCK_ADD)) )
    {
        return false;
    }
// [/RLVa:KB]

    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    LLFindWearablesEx not_worn(/*is_worn=*/ false, /*include_body_parts=*/ false);
    gInventory.collectDescendentsIf(outfit_cat_id,
        cats,
        items,
        LLInventoryModel::EXCLUDE_TRASH,
        not_worn);

    return items.size() > 0;
}

bool LLAppearanceMgr::getCanReplaceCOF(const LLUUID& outfit_cat_id)
{
    // Don't allow wearing anything while we're changing appearance.
    if (gAgentWearables.isCOFChangeInProgress())
    {
        return false;
    }

// [RLVa:KB] - Checked: RLVa-2.0.3
    // Block "Replace Current Outfit" if the user can't wear the new folder
    if ( (RlvActions::isRlvEnabled()) && (RlvFolderLocks::instance().isLockedFolder(outfit_cat_id, RLV_LOCK_ADD)) )
    {
        return false;
    }
// [/RLVa:KB]

    // Check whether it's the base outfit.
    if (outfit_cat_id.isNull())
    {
        return false;
    }

    // Check whether the outfit contains any wearables
    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    LLFindWearables is_wearable;
    gInventory.collectDescendentsIf(outfit_cat_id,
        cats,
        items,
        LLInventoryModel::EXCLUDE_TRASH,
        is_wearable);

    return items.size() > 0;
}

// Moved from LLWearableList::ContextMenu for wider utility.
bool LLAppearanceMgr::canAddWearables(const uuid_vec_t& item_ids, bool warn_on_type_mismatch) const
{
    // TODO: investigate wearables may not be loaded at this point EXT-8231

    U32 n_objects = 0;
    U32 n_clothes = 0;

    // Count given clothes (by wearable type) and objects.
    for (uuid_vec_t::const_iterator it = item_ids.begin(); it != item_ids.end(); ++it)
    {
        const LLViewerInventoryItem* item = gInventory.getItem(*it);
        if (!item)
        {
            return false;
        }

        if (item->getType() == LLAssetType::AT_OBJECT)
        {
            ++n_objects;
        }
        else if (item->getType() == LLAssetType::AT_CLOTHING)
        {
            ++n_clothes;
        }
        else if (item->getType() == LLAssetType::AT_BODYPART || item->getType() == LLAssetType::AT_GESTURE)
        {
            return isAgentAvatarValid();
        }
        else
        {
            if (warn_on_type_mismatch)
            {
            LL_WARNS() << "Unexpected wearable type" << LL_ENDL;
            }
            return false;
        }
    }

    // Check whether we can add all the objects.
    if (!isAgentAvatarValid() || !gAgentAvatarp->canAttachMoreObjects(n_objects))
    {
        return false;
    }

    // Check whether we can add all the clothes.
    U32 sum_clothes = n_clothes + gAgentWearables.getClothingLayerCount();
    return sum_clothes <= LLAgentWearables::MAX_CLOTHING_LAYERS;
}

void LLAppearanceMgr::purgeBaseOutfitLink(const LLUUID& category, LLPointer<LLInventoryCallback> cb)
try
{
    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    gInventory.collectDescendents(category, cats, items,
                                  LLInventoryModel::EXCLUDE_TRASH);
    auto source = std::make_shared<MutationSource>();
    if (items.size() > 1024) { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    for (S32 i = 0; i < items.size(); ++i)
    {
        LLViewerInventoryItem *item = items.at(i);
        if (item->getActualType() != LLAssetType::AT_LINK_FOLDER)
            continue;
        LLViewerInventoryCategory* catp = item->getLinkedCategory();
        if(catp && catp->getPreferredType() == LLFolderType::FT_OUTFIT)
        {
            source->rows.emplace_back(MutationSource::Kind::Remove, item->getUUID());
        }
    }
    const auto status = admitMutationSource(source, cb);
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

// Keep the last N wearables of each type.  For viewer 2.0, N is 1 for
// both body parts and clothing items.
void LLAppearanceMgr::filterWearableItems(
    LLInventoryModel::item_array_t& items, S32 max_per_type, S32 max_total)
{
    // Restrict by max total items first.
    if ((max_total > 0) && (items.size() > max_total))
    {
        LLInventoryModel::item_array_t items_to_keep;
        for (S32 i=0; i<max_total; i++)
        {
            items_to_keep.push_back(items[i]);
        }
        items = items_to_keep;
    }

    if (max_per_type > 0)
    {
        // Divvy items into arrays by wearable type.
        std::vector<LLInventoryModel::item_array_t> items_by_type(LLWearableType::WT_COUNT);
        divvyWearablesByType(items, items_by_type);

        // rebuild items list, retaining the last max_per_type of each array
        items.clear();
        for (S32 i=0; i<LLWearableType::WT_COUNT; i++)
        {
            S32 size = (S32)items_by_type[i].size();
            if (size <= 0)
                continue;
//            S32 start_index = llmax(0,size-max_per_type);
// [SL:KB] - Patch: Appearance-Misc | Checked: 2010-05-11 (Catznip-2.0)
            S32 start_index = llmax(0, size - ((LLWearableType::instance().getAllowMultiwear((LLWearableType::EType)i)) ? max_per_type : 1));
// [/SL:KB[
            for (S32 j = start_index; j<size; j++)
            {
                items.push_back(items_by_type[i][j]);
            }
        }
    }
}

//void LLAppearanceMgr::updateCOF(const LLUUID& category, bool append)
// [RLVa:KB] - Checked: 2010-03-05 (RLVa-1.2.0)
void LLAppearanceMgr::updateCOF(const LLUUID& category, bool append)
{
    LLViewerInventoryCategory *pcat = gInventory.getCategory(category);
    if (!pcat)
    {
        LL_WARNS() << "no category found for id " << category << LL_ENDL;
        return;
    }
    LL_INFOS("Avatar") << self_av_string() << "starting, cat '" << (pcat ? pcat->getName() : "[UNKNOWN]") << "'" << LL_ENDL;

    LLInventoryModel::item_array_t body_items_new, wear_items_new, obj_items_new, gest_items_new;
    getDescendentsOfAssetType(category, body_items_new, LLAssetType::AT_BODYPART);
    getDescendentsOfAssetType(category, wear_items_new, LLAssetType::AT_CLOTHING);
    getDescendentsOfAssetType(category, obj_items_new, LLAssetType::AT_OBJECT);
    getDescendentsOfAssetType(category, gest_items_new, LLAssetType::AT_GESTURE);
    updateCOF(body_items_new, wear_items_new, obj_items_new, gest_items_new, append, category);
}

void LLAppearanceMgr::updateCOF(LLInventoryModel::item_array_t& body_items_new,
                                LLInventoryModel::item_array_t& wear_items_new,
                                LLInventoryModel::item_array_t& obj_items_new,
                                LLInventoryModel::item_array_t& gest_items_new,
                                bool append /*=false*/, const LLUUID& idOutfit /*=LLUUID::null*/, LLPointer<LLInventoryCallback> link_waiter /*= NULL*/)
// [/RLVa:KB]
try
{
//  LLViewerInventoryCategory *pcat = gInventory.getCategory(category);
//  if (!pcat)
//  {
//      LL_WARNS() << "no category found for id " << category << LL_ENDL;
//      return;
//  }
//  LL_INFOS("Avatar") << self_av_string() << "starting, cat '" << (pcat ? pcat->getName() : "[UNKNOWN]") << "'" << LL_ENDL;
// [RLVa:KB] - Checked: 2010-03-26 (RLVa-1.2.0)
    LL_INFOS("Avatar") << "starting" << LL_ENDL;
// [/RLVa:KB]

    const LLUUID cof = getCOF();

    // Collect and filter descendents to determine new COF contents.

    //
    // - Body parts: always include COF contents as a fallback in case any required parts are missing.
    //
    // Preserve body parts from COF if appending.
    LLInventoryModel::item_array_t body_items;
    getDescendentsOfAssetType(cof, body_items, LLAssetType::AT_BODYPART);
//  getDescendentsOfAssetType(category, body_items, LLAssetType::AT_BODYPART);
// [RLVa:KB] - Checked: RLVa-2.0.3
    // Filter out any new body parts that can't be worn before adding them
    if ( (RlvActions::isRlvEnabled()) && ((gRlvWearableLocks.hasLockedWearableType(RLV_LOCK_ANY)) || (RlvFolderLocks::instance().hasLockedFolder(RLV_LOCK_ADD))) )
        body_items_new.erase(std::remove_if(body_items_new.begin(), body_items_new.end(), RlvPredCanNotWearItem(RLV_WEAR_REPLACE)), body_items_new.end());
    body_items.insert(body_items.end(), body_items_new.begin(), body_items_new.end());
// [/RLVa:KB]
    // NOTE-RLVa: we don't actually want to favour COF body parts over the folder's body parts (if only because it breaks force wear)
//  if (append)
//      reverse(body_items.begin(), body_items.end());
    // Reduce body items to max of one per type.
    removeDuplicateItems(body_items);
    filterWearableItems(body_items, 1, 0);

    //
    // - Wearables: include COF contents only if appending.
    //
    LLInventoryModel::item_array_t wear_items;
    if (append)
        getDescendentsOfAssetType(cof, wear_items, LLAssetType::AT_CLOTHING);
// [RLVa:KB] - Checked: RLVa-2.0.3
    else if ( (RlvActions::isRlvEnabled()) && ((gRlvWearableLocks.hasLockedWearableType(RLV_LOCK_ANY)) || (RlvFolderLocks::instance().hasLockedFolder(RLV_LOCK_REMOVE))) )
    {
        // Make sure that all currently locked clothing layers remain in COF when replacing
        getDescendentsOfAssetType(cof, wear_items, LLAssetType::AT_CLOTHING);
        wear_items.erase(std::remove_if(wear_items.begin(), wear_items.end(), RlvPredCanRemoveItem()), wear_items.end());
    }
// [/RLVa:KB]
//  getDescendentsOfAssetType(category, wear_items, LLAssetType::AT_CLOTHING);
// [RLVa:KB] - Checked: RLVa-2.0.3
    // Filter out any new wearables that can't be worn before adding them
    if ( (RlvActions::isRlvEnabled()) && ((gRlvWearableLocks.hasLockedWearableType(RLV_LOCK_ANY)) || (RlvFolderLocks::instance().hasLockedFolder(RLV_LOCK_ADD))) )
        wear_items_new.erase(std::remove_if(wear_items_new.begin(), wear_items_new.end(), RlvPredCanNotWearItem(RLV_WEAR)), wear_items_new.end());
    wear_items.insert(wear_items.end(), wear_items_new.begin(), wear_items_new.end());
// [/RLVa:KB]
    // Reduce wearables to max of one per type.
    removeDuplicateItems(wear_items);
// [SL:KB] - Patch: Appearance-WearableDuplicateAssets | Checked: 2011-07-24 (Catznip-2.6.0e) | Added: Catznip-2.6.0e
    removeDuplicateWearableItemsByAssetID(wear_items);
// [/SL:KB]
    filterWearableItems(wear_items, 0, LLAgentWearables::MAX_CLOTHING_LAYERS);

    //
    // - Attachments: include COF contents only if appending.
    //
    LLInventoryModel::item_array_t obj_items;
    if (append)
        getDescendentsOfAssetType(cof, obj_items, LLAssetType::AT_OBJECT);
// [RLVa:KB] - Checked: RLVa-2.0.3
    else if ( (RlvActions::isRlvEnabled()) && ((gRlvAttachmentLocks.hasLockedAttachmentPoint(RLV_LOCK_ANY)) || (RlvFolderLocks::instance().hasLockedFolder(RLV_LOCK_REMOVE))) )
    {
        // Make sure that all currently locked attachments remain in COF when replacing
        getDescendentsOfAssetType(cof, obj_items, LLAssetType::AT_OBJECT);
        obj_items.erase(std::remove_if(obj_items.begin(), obj_items.end(), RlvPredCanRemoveItem()), obj_items.end());
    }
// [/RLVa:KB]
//  getDescendentsOfAssetType(category, obj_items, LLAssetType::AT_OBJECT);
// [RLVa:KB] - Checked: RLVa-2.0.3
    // Filter out any new attachments that can't be worn before adding them
    if ( (RlvActions::isRlvEnabled()) && ((gRlvAttachmentLocks.hasLockedAttachmentPoint(RLV_LOCK_ANY)) || (RlvFolderLocks::instance().hasLockedFolder(RLV_LOCK_ADD))) )
        obj_items_new.erase(std::remove_if(obj_items_new.begin(), obj_items_new.end(), RlvPredCanNotWearItem(RLV_WEAR)), obj_items_new.end());
    obj_items.insert(obj_items.end(), obj_items_new.begin(), obj_items_new.end());
// [/RLVa:KB]
    removeDuplicateItems(obj_items);

    //
    // - Gestures: include COF contents only if appending.
    //
    LLInventoryModel::item_array_t gest_items;
    if (append)
        getDescendentsOfAssetType(cof, gest_items, LLAssetType::AT_GESTURE);
//  getDescendentsOfAssetType(category, gest_items, LLAssetType::AT_GESTURE);
// [RLVa:KB] - Checked: 2010-03-05 (RLVa-1.2.0)
    gest_items.insert(gest_items.end(), gest_items_new.begin(), gest_items_new.end());
// [/RLVa:KB]
    removeDuplicateItems(gest_items);

    if (body_items.size() + wear_items.size() + obj_items.size() + gest_items.size() > 1023)
    { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    // Create links to new COF contents.
    LLInventoryModel::item_array_t all_items;
    std::copy(body_items.begin(), body_items.end(), std::back_inserter(all_items));
    std::copy(wear_items.begin(), wear_items.end(), std::back_inserter(all_items));
    std::copy(obj_items.begin(), obj_items.end(), std::back_inserter(all_items));
    std::copy(gest_items.begin(), gest_items.end(), std::back_inserter(all_items));

    // Find any wearables that need description set to enforce ordering.
    desc_map_t desc_map;
    getWearableOrderingDescUpdates(wear_items, desc_map);

    // Will link all the above items.
    // link_waiter enforce flags are false because we've already fixed everything up in updateCOF().
//  LLPointer<LLInventoryCallback> link_waiter = new LLUpdateAppearanceOnDestroy(false,false);
// [RLVa:KB] Checked: 2015-05-05 (RLVa-1.4.12)
    if (!link_waiter)
        link_waiter = new LLUpdateAppearanceOnDestroy(false, false);
// [/RLVa:KB]
    LLSD contents = LLSD::emptyArray();

    for (LLInventoryModel::item_array_t::const_iterator it = all_items.begin();
         it != all_items.end(); ++it)
    {
        LLSD item_contents;
        LLInventoryItem *item = *it;

        std::string desc;
        desc_map_t::const_iterator desc_iter = desc_map.find(item->getUUID());
        if (desc_iter != desc_map.end())
        {
            desc = desc_iter->second;
            LL_DEBUGS("Avatar") << item->getName() << " overriding desc to: " << desc
                                << " (was: " << item->getActualDescription() << ")" << LL_ENDL;
        }
        else
        {
            desc = item->getActualDescription();
        }

        item_contents["name"] = item->getName();
        item_contents["desc"] = desc;
        item_contents["linked_id"] = item->getLinkedUUID();
        item_contents["type"] = LLAssetType::AT_LINK;
        contents.append(item_contents);
    }
//  const LLUUID& base_id = append ? getBaseOutfitUUID() : category;
//  LLViewerInventoryCategory *base_cat = gInventory.getCategory(base_id);
// [RLVa:KB] - Checked: 2014-11-02 (RLVa-1.4.11)
    const LLUUID& base_id = (append) ? getBaseOutfitUUID() : idOutfit;
    LLViewerInventoryCategory* base_cat = (base_id.notNull()) ? gInventory.getCategory(base_id) : NULL;
// [/RLVa:KB]
    if (base_cat && (base_cat->getPreferredType() == LLFolderType::FT_OUTFIT))
    {
        LLSD base_contents;
        base_contents["name"] = base_cat->getName();
        base_contents["desc"] = "";
        base_contents["linked_id"] = base_cat->getLinkedUUID();
        base_contents["type"] = LLAssetType::AT_LINK_FOLDER;
        contents.append(base_contents);
    }
    if (gSavedSettings.getBOOL("DebugAvatarAppearanceMessage"))
    {
        dump_sequential_xml(gAgentAvatarp->getDebugName() + "_slam_request", contents);
    }
    LLInvCreateLog::Site inv_site("COF rebuild"); // #461
    auto source = std::make_shared<MutationSource>();
    source->rows.emplace_back(MutationSource::Kind::Slam, getCOF());
    source->rows.back().destination = getCOF(); source->rows.back().data = contents;
    const auto status = admitMutationSource(source, link_waiter);
    if (!status.accepted()) { inventory_operation_admitted(status); return; }
    // Deactivate currently active gestures in the COF, if replacing outfit
    if (!append)
    {
        LLInventoryModel::item_array_t gest_items;
        getDescendentsOfAssetType(cof, gest_items, LLAssetType::AT_GESTURE);
        uuid_vec_t gest_ids;
        for(S32 i = 0; i  < gest_items.size(); ++i)
        {
            gest_ids.push_back(gest_items.at(i)->getLinkedUUID());
        }
        LLGestureMgr::instance().deactivateGestures(gest_ids);
    }



    LL_DEBUGS("Avatar") << self_av_string() << "waiting for LLUpdateAppearanceOnDestroy" << LL_ENDL;
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

void LLAppearanceMgr::updatePanelOutfitName(const std::string& name)
{
    LLSidepanelAppearance* panel_appearance =
        dynamic_cast<LLSidepanelAppearance *>(LLFloaterSidePanelContainer::getPanel("appearance"));
    if (panel_appearance)
    {
        panel_appearance->refreshCurrentOutfitName(name);
    }
}

void LLAppearanceMgr::createBaseOutfitLink(const LLUUID& category, LLPointer<LLInventoryCallback> link_waiter)
try
{
    const auto* category_item = gInventory.getCategory(category);
    if (!category_item || category_item->getPreferredType() != LLFolderType::FT_OUTFIT) return;
    auto source = std::make_shared<MutationSource>();
    source->updateBaseName = true; source->finishID = category;
    source->rows.emplace_back(MutationSource::Kind::Link, category);
    source->rows.back().destination = getCOF();
    LLInventoryModel::cat_array_t cats; LLInventoryModel::item_array_t items;
    gInventory.collectDescendents(getCOF(), cats, items, LLInventoryModel::EXCLUDE_TRASH);
    if (items.size() > 1023) { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    for (const auto& item : items)
    {
        const auto* linked = item->getLinkedCategory();
        if (linked && linked->getPreferredType() == LLFolderType::FT_OUTFIT)
            source->rows.emplace_back(MutationSource::Kind::Remove, item->getUUID());
    }
    const auto status = admitMutationSource(source, link_waiter);
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

void LLAppearanceMgr::updateAgentWearables(LLWearableHoldingPattern* holder)
{
    LL_DEBUGS("Avatar") << "updateAgentWearables()" << LL_ENDL;
    LLInventoryItem::item_array_t items;
    std::vector< LLViewerWearable* > wearables;
    wearables.reserve(32);
// [RLVa:KB] - Checked: 2011-03-31 (RLVa-1.3.0)
    uuid_vec_t idsCurrent; LLInventoryModel::item_array_t itemsNew;
    if (rlv_handler_t::isEnabled())
    {
        // Collect the item UUIDs of all currently worn wearables
        gAgentWearables.getWearableItemIDs(idsCurrent);
    }
// [/RLVa:KB]

    // For each wearable type, find the wearables of that type.
    for( S32 i = 0; i < LLWearableType::WT_COUNT; i++ )
    {
        for (LLWearableHoldingPattern::found_list_t::iterator iter = holder->getFoundList().begin();
             iter != holder->getFoundList().end(); ++iter)
        {
            LLFoundData& data = *iter;
            LLViewerWearable* wearable = data.mWearable;
            if( wearable && ((S32)wearable->getType() == i) )
            {
                LLViewerInventoryItem* item = (LLViewerInventoryItem*)gInventory.getItem(data.mItemID);
                if( item && (item->getAssetUUID() == wearable->getAssetID()) )
                {
// [RLVa:KB] - Checked: 2010-03-19 (RLVa-1.2.0)
                    // TODO-RLVa: [RLVa-1.2.1] This is fall-back code so if we don't ever trigger this code it can just be removed
                    //   -> one way to trigger the assertion:
                    //          1) "Replace Outfit" on a folder with clothing and an attachment that goes @addoutfit=n
                    //          2) updateCOF will add/link the items into COF => no @addoutfit=n present yet => allowed
                    //          3) llOwnerSay("@addoutfit=n") executes
                    //          4) code below runs => @addoutfit=n conflicts with adding new wearables
                    //     => if it's left as-is then the wearables won't get worn (but remain in COF which causes issues of its own)
                    //     => if it's changed to debug-only then we make tge assumption that anything that makes it into COF is always OK
#ifdef RLV_DEBUG
                    // NOTE: make sure we don't accidentally block setting the initial wearables
                    if ( (rlv_handler_t::isEnabled()) && (RLV_WEAR_LOCKED == gRlvWearableLocks.canWear(wearable->getType())) &&
                         (!gAgentWearables.getWearableFromItemID(item->getUUID())) && (gAgentWearables.areWearablesLoaded()) )
                    {
                        RLV_VERIFY(RLV_WEAR_LOCKED == gRlvWearableLocks.canWear(wearable->getType()));
                        continue;
                    }
#endif // RLV_DEBUG
// [/RLVa:KB]
                    items.push_back(item);
                    wearables.push_back(wearable);
// [RLVa:KB] - Checked: 2011-03-31 (RLVa-1.3.0)
                    if ( (rlv_handler_t::isEnabled()) && (gAgentWearables.areInitalWearablesLoaded()) )
                    {
                        // Remove the wearable from current item UUIDs if currently worn and requested, otherwise mark it as a new item
                        uuid_vec_t::iterator itItemID = std::find(idsCurrent.begin(), idsCurrent.end(), item->getUUID());
                        if (idsCurrent.end() != itItemID)
                            idsCurrent.erase(itItemID);
                        else
                            itemsNew.push_back(item);
                    }
// [/RLVa:KB]
                }
            }
        }
    }

// [RLVa:KB] - Checked: 2011-03-31 (RLVa-1.3.0)
    if ( (rlv_handler_t::isEnabled()) && (gAgentWearables.areInitalWearablesLoaded()) )
    {
        // We need to report removals before additions or scripts will get confused
        for (uuid_vec_t::const_iterator itItemID = idsCurrent.begin(); itItemID != idsCurrent.end(); ++itItemID)
        {
            const LLWearable* pWearable = gAgentWearables.getWearableFromItemID(*itItemID);
            if (pWearable)
                RlvBehaviourNotifyHandler::onTakeOff(pWearable->getType(), true);
        }
        for (size_t idxItem = 0, cntItem = itemsNew.size(); idxItem < cntItem; idxItem++)
        {
            RlvBehaviourNotifyHandler::onWear(itemsNew.at(idxItem)->getWearableType(), true);
        }
    }
// [/RLVa:KB]

    if(wearables.size() > 0)
    {
        gAgentWearables.setWearableOutfit(items, wearables);
    }
}

S32 LLAppearanceMgr::countActiveHoldingPatterns()
{
    return LLWearableHoldingPattern::countActive();
}

static void remove_non_link_items(LLInventoryModel::item_array_t &items)
{
    LLInventoryModel::item_array_t pruned_items;
    for (LLInventoryModel::item_array_t::const_iterator iter = items.begin();
         iter != items.end();
         ++iter)
    {
        const LLViewerInventoryItem *item = (*iter);
        if (item && item->getIsLinkType())
        {
            pruned_items.push_back((*iter));
        }
    }
    items = pruned_items;
}

//a predicate for sorting inventory items by actual descriptions
bool sort_by_actual_description(const LLInventoryItem* item1, const LLInventoryItem* item2)
{
    if (!item1 || !item2)
    {
        LL_WARNS() << "either item1 or item2 is NULL" << LL_ENDL;
        return true;
    }

    return item1->getActualDescription() < item2->getActualDescription();
}

void item_array_diff(LLInventoryModel::item_array_t& full_list,
                     LLInventoryModel::item_array_t& keep_list,
                     LLInventoryModel::item_array_t& kill_list)

{
    for (LLInventoryModel::item_array_t::iterator it = full_list.begin();
         it != full_list.end();
         ++it)
    {
        LLViewerInventoryItem *item = *it;
        if (std::find(keep_list.begin(), keep_list.end(), item) == keep_list.end())
        {
            kill_list.push_back(item);
        }
    }
}

S32 LLAppearanceMgr::findExcessOrDuplicateItems(const LLUUID& cat_id,
                                                 LLAssetType::EType type,
                                                 S32 max_items_per_type,
                                                 S32 max_items_total,
                                                 LLInventoryObject::object_list_t& items_to_kill)
{
    S32 to_kill_count = 0;

    LLInventoryModel::item_array_t items;
    getDescendentsOfAssetType(cat_id, items, type);
    LLInventoryModel::item_array_t curr_items = items;
    removeDuplicateItems(items);
    if (max_items_per_type > 0 || max_items_total > 0)
    {
        filterWearableItems(items, max_items_per_type, max_items_total);
    }
    LLInventoryModel::item_array_t kill_items;
    item_array_diff(curr_items,items,kill_items);
    for (LLInventoryModel::item_array_t::iterator it = kill_items.begin();
         it != kill_items.end();
         ++it)
    {
        items_to_kill.push_back(LLPointer<LLInventoryObject>(*it));
        to_kill_count++;
    }
    return to_kill_count;
}


void LLAppearanceMgr::findAllExcessOrDuplicateItems(const LLUUID& cat_id,
                                                    LLInventoryObject::object_list_t& items_to_kill)
{
    findExcessOrDuplicateItems(cat_id,LLAssetType::AT_BODYPART,
                               1, 0, items_to_kill);
    findExcessOrDuplicateItems(cat_id,LLAssetType::AT_CLOTHING,
                               0, LLAgentWearables::MAX_CLOTHING_LAYERS, items_to_kill);
    findExcessOrDuplicateItems(cat_id,LLAssetType::AT_OBJECT,
                               0, 0, items_to_kill);
}

void LLAppearanceMgr::enforceCOFItemRestrictions(LLPointer<LLInventoryCallback> cb)
try
{
    LLInventoryObject::object_list_t items_to_kill;
    findAllExcessOrDuplicateItems(getCOF(), items_to_kill);
    if (items_to_kill.size()>0)
    {
        // Remove duplicate or excess wearables. Should normally be enforced at the UI level, but
        // this should catch anything that gets through.
        if (items_to_kill.size() > 1024) { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
        auto source = std::make_shared<MutationSource>();
        for (const auto& item : items_to_kill) source->rows.emplace_back(MutationSource::Kind::Remove, item->getUUID());
        const auto status = admitMutationSource(source, cb);
        if (!status.accepted()) inventory_operation_admitted(status);
    }
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

bool sort_by_linked_uuid(const LLViewerInventoryItem* item1, const LLViewerInventoryItem* item2)
{
    if (!item1 || !item2)
    {
        LL_WARNS() << "item1, item2 cannot be null, something is very wrong" << LL_ENDL;
        return true;
    }

    return item1->getLinkedUUID() < item2->getLinkedUUID();
}

void get_sorted_base_and_cof_items(LLInventoryModel::item_array_t& cof_item_array, LLInventoryModel::item_array_t& outfit_item_array)
{
    LLUUID base_outfit_id = LLAppearanceMgr::instance().getBaseOutfitUUID();

    if (base_outfit_id.notNull())
    {
        LLIsValidItemLink collector;
        LLInventoryModel::cat_array_t sub_cat_array;

        gInventory.collectDescendents(base_outfit_id,
            sub_cat_array,
            outfit_item_array,
            LLInventoryModel::EXCLUDE_TRASH);

        LLInventoryModel::cat_array_t cof_cats;

        gInventory.collectDescendentsIf(LLAppearanceMgr::instance().getCOF(), cof_cats, cof_item_array,
            LLInventoryModel::EXCLUDE_TRASH, collector);

        for (U32 i = 0; i < outfit_item_array.size(); ++i)
        {
            LLViewerInventoryItem* linked_item = outfit_item_array.at(i)->getLinkedItem();
            if (linked_item != NULL && linked_item->getActualType() == LLAssetType::AT_TEXTURE)
            {
                outfit_item_array.erase(outfit_item_array.begin() + i);
                break;
            }
        }

        std::sort(cof_item_array.begin(), cof_item_array.end(), sort_by_linked_uuid);
        std::sort(outfit_item_array.begin(), outfit_item_array.end(), sort_by_linked_uuid);
    }
}


void LLAppearanceMgr::updateAppearanceFromCOF(bool enforce_item_restrictions,
                                              bool enforce_ordering,
                                              nullary_func_t post_update_func)
{
    if (mIsInUpdateAppearanceFromCOF)
    {
        LL_WARNS() << "Called updateAppearanceFromCOF inside updateAppearanceFromCOF, skipping" << LL_ENDL;
        return;
    }

    LL_DEBUGS("Avatar") << self_av_string() << "starting" << LL_ENDL;

    if (gInventory.hasPosiblyBrockenLinks())
    {
        // Inventory has either broken links or links that
        // haven't loaded yet.
        // Check if LLAppearanceMgr needs to wait.
        LLUUID current_outfit_id = getCOF();
        LLInventoryModel::item_array_t cof_items;
        LLInventoryModel::cat_array_t cof_cats;
        LLFindBrokenLinks is_brocken_link;
        gInventory.collectDescendentsIf(current_outfit_id,
            cof_cats,
            cof_items,
            LLInventoryModel::EXCLUDE_TRASH,
            is_brocken_link);

        if (cof_items.size() > 0)
        {
            // Some links haven't loaded yet, but fetch isn't complete so
            // links are likely fine and we will have to wait for them to
            // load
            if (LLInventoryModelBackgroundFetch::getInstance()->folderFetchActive())
            {

                LLBrokenLinkObserver* observer = new LLBrokenLinkObserver(cof_items.front()->getUUID(),
                                                                            enforce_item_restrictions,
                                                                            enforce_ordering,
                                                                            post_update_func);
                gInventory.addObserver(observer);
                return;
            }
        }
    }

    if (enforce_item_restrictions)
    {
        // The point here is just to call
        // updateAppearanceFromCOF() again after excess items
        // have been removed. That time we will set
        // enforce_item_restrictions to false so we don't get
        // caught in a perpetual loop.
        LLPointer<LLInventoryCallback> cb(
            new LLUpdateAppearanceOnDestroy(false, enforce_ordering, post_update_func));
        enforceCOFItemRestrictions(cb);
        return;
    }

    if (enforce_ordering)
    {
        //checking integrity of the COF in terms of ordering of wearables,
        //checking and updating links' descriptions of wearables in the COF (before analyzed for "dirty" state)
// [SL:KB] - Patch: Appearance-AISFilter | Checked: 2015-03-01 (Catznip-3.7)
        // Ordering information is pre-applied locally so no reason to reason to wait on the inventory backend
        updateClothingOrderingInfo(LLUUID::null);
// [/SL:KB]

//      // As with enforce_item_restrictions handling above, we want
//      // to wait for the update callbacks, then (finally!) call
//      // updateAppearanceFromCOF() with no additional COF munging needed.
//      LLPointer<LLInventoryCallback> cb(
//          new LLUpdateAppearanceOnDestroy(false, false, post_update_func));
//      updateClothingOrderingInfo(LLUUID::null, cb);
//      return;
    }

    if (!validateClothingOrderingInfo())
    {

        LLInventoryModel::item_array_t outfit_item_array;
        LLInventoryModel::item_array_t cof_item_array;
        get_sorted_base_and_cof_items(cof_item_array, outfit_item_array);

        if (outfit_item_array.size() == cof_item_array.size())
        {
            for (U32 i = 0; i < cof_item_array.size(); ++i)
            {
                LLViewerInventoryItem *cof_it = cof_item_array.at(i);
                LLViewerInventoryItem *base_it = outfit_item_array.at(i);

                if (cof_it->getActualDescription() != base_it->getActualDescription())
                {
                    if (cof_it->getLinkedUUID() == base_it->getLinkedUUID())
                    {
                        cof_it->setDescription(base_it->getActualDescription());
                        gInventory.updateItem(cof_it);
                    }
                }
            }
            // #358: no updateIsDirty() here; it runs unconditionally below, and nothing reads
            // mOutfitIsDirty in between, so this call only repeated two COF/outfit collects.
        }

    }

    BoolSetter setIsInUpdateAppearanceFromCOF(mIsInUpdateAppearanceFromCOF);
    selfStartPhase("update_appearance_from_cof");

    // update dirty flag to see if the state of the COF matches
    // the saved outfit stored as a folder link
    updateIsDirty();

    // Send server request for appearance update
    if (gAgent.getRegion() && gAgent.getRegion()->getCentralBakeVersion())
    {
        requestServerAppearanceUpdate();
    }

    LLUUID current_outfit_id = getCOF();

    // Find all the wearables that are in the COF's subtree.
    LL_DEBUGS() << "LLAppearanceMgr::updateFromCOF()" << LL_ENDL;
    LLInventoryModel::item_array_t wear_items;
    LLInventoryModel::item_array_t obj_items;
    LLInventoryModel::item_array_t gest_items;
    getUserDescendents(current_outfit_id, wear_items, obj_items, gest_items);
    // Get rid of non-links in case somehow the COF was corrupted.
    remove_non_link_items(wear_items);
    remove_non_link_items(obj_items);
    remove_non_link_items(gest_items);
// [SL:KB] - Patch: Apperance-Misc | Checked: 2010-11-24 (Catznip-2.4)
    // Since we're following folder links we might have picked up new duplicates, or exceeded MAX_CLOTHING_LAYERS
    removeDuplicateItems(wear_items);
    removeDuplicateItems(obj_items);
    removeDuplicateItems(gest_items);
    filterWearableItems(wear_items, LLAgentWearables::MAX_CLOTHING_LAYERS, LLAgentWearables::MAX_CLOTHING_LAYERS);
// [/SL:KB]
// [SL:KB] - Patch: Appearance-WearableDuplicateAssets | Checked: 2011-07-24 (Catznip-2.6.0e) | Added: Catznip-2.6.0e
    // Wearing two wearables that share the same asset causes some issues
    removeDuplicateWearableItemsByAssetID(wear_items);
// [/SL:KB]

    dumpItemArray(wear_items,"asset_dump: wear_item");
    dumpItemArray(obj_items,"asset_dump: obj_item");

    LLViewerInventoryCategory *cof = gInventory.getCategory(current_outfit_id);
    if (!gInventory.isCategoryComplete(current_outfit_id))
    {
        LL_WARNS() << "COF info is not complete. Version " << cof->getVersion()
                << " descendent_count " << cof->getDescendentCount()
                << " viewer desc count " << cof->getViewerDescendentCount() << LL_ENDL;
    }

// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-2.2
    // Update attachments to match those requested.
    if (isAgentAvatarValid())
    {
        // Include attachments which should be in COF but don't have their link created yet
        std::set<LLUUID> pendingAttachments;
        if (LLAttachmentsMgr::instance().getPendingAttachments(pendingAttachments))
        {
            for (const LLUUID& idAttachItem : pendingAttachments)
            {
                if ( (!gAgentAvatarp->isWearingAttachment(idAttachItem)) || (isLinkedInCOF(idAttachItem)) )
                {
                    LLAttachmentsMgr::instance().clearPendingAttachmentLink(idAttachItem);
                    continue;
                }

                LLViewerInventoryItem* pAttachItem = gInventory.getItem(idAttachItem);
                if (pAttachItem)
                {
                    obj_items.push_back(pAttachItem);
                }
            }
        }

        // (Start of LL code from LLWearableHoldingPattern::onAllComplete())
        LL_DEBUGS("Avatar") << self_av_string() << "Updating " << obj_items.size() << " attachments" << LL_ENDL;

        LLAgentWearables::llvo_vec_t objects_to_remove;
        LLAgentWearables::llvo_vec_t objects_to_retain;
        LLInventoryModel::item_array_t items_to_add;
        LLAgentWearables::findAttachmentsAddRemoveInfo(obj_items, objects_to_remove, objects_to_retain, items_to_add);

        // Here we remove the attachment pos overrides for *all*
        // attachments, even those that are not being removed. This is
        // needed to get joint positions all slammed down to their
        // pre-attachment states.
        gAgentAvatarp->clearAttachmentOverrides();
        // (End of LL code)

        // Take off the attachments that will no longer be in the outfit.
        // (but don't remove attachments until avatar is fully loaded - should reduce random attaching/detaching/reattaching at log-on)
        if (gAgentAvatarp->isFullyLoaded())
        {
            LL_DEBUGS("Avatar") << self_av_string() << "Removing " << objects_to_remove.size() << " attachments" << LL_ENDL;
            LLAgentWearables::userRemoveMultipleAttachments(objects_to_remove);
        }

        // (Start of LL code from LLWearableHoldingPattern::onAllComplete())
        // Restore attachment pos overrides for the attachments that are remaining in the outfit.
        for (LLAgentWearables::llvo_vec_t::iterator it = objects_to_retain.begin(); it != objects_to_retain.end(); ++it)
        {
            LLViewerObject *objectp = *it;
            if (!objectp->isAnimatedObject())
            {
                gAgentAvatarp->addAttachmentOverridesForObject(objectp);
            }
        }

        // Add new attachments to match those requested.
        LL_DEBUGS("Avatar") << self_av_string() << "Adding " << items_to_add.size() << " attachments" << LL_ENDL;
        LLAgentWearables::userAttachMultipleAttachments(items_to_add);
        // (End of LL code)
    }
// [/SL:KB]

    if(!wear_items.size())
    {
        LLNotificationsUtil::add("CouldNotPutOnOutfit");
        return;
    }

    //preparing the list of wearables in the correct order for LLAgentWearables
    sortItemsByActualDescription(wear_items);


    LL_DEBUGS("Avatar") << "HP block starts" << LL_ENDL;
    LLTimer hp_block_timer;
    LLWearableHoldingPattern* holder = new LLWearableHoldingPattern;

//  holder->setObjItems(obj_items);
    holder->setGestItems(gest_items);

    // Note: can't do normal iteration, because if all the
    // wearables can be resolved immediately, then the
    // callback will be called (and this object deleted)
    // before the final getNextData().

    for(S32 i = 0; i  < wear_items.size(); ++i)
    {
        LLViewerInventoryItem *item = wear_items.at(i);
        LLViewerInventoryItem *linked_item = item ? item->getLinkedItem() : NULL;

        // Fault injection: use debug setting to test asset
        // fetch failures (should be replaced by new defaults in
        // lost&found).
        U32 skip_type = gSavedSettings.getU32("ForceAssetFail");
// [RLVa:KB] - Checked: 2010-12-11 (RLVa-1.2.2)
        U32 missing_type = gSavedSettings.getU32("ForceMissingType");
// [/RLVa:KB]

        if (item && item->getIsLinkType() && linked_item)
        {
            LLFoundData found(linked_item->getUUID(),
                              linked_item->getAssetUUID(),
                              linked_item->getName(),
                              linked_item->getType(),
                              linked_item->isWearableType() ? linked_item->getWearableType() : LLWearableType::WT_INVALID
                );

// [RLVa:KB] - Checked: 2010-12-15 (RLVa-1.2.2)
#ifdef LL_RELEASE_FOR_DOWNLOAD
            // Don't allow forcing an invalid wearable if the initial wearables aren't set yet, or if any wearable type is currently locked
            if ( (!rlv_handler_t::isEnabled()) ||
                 ((gAgentWearables.areInitalWearablesLoaded()) && (!gRlvWearableLocks.hasLockedWearableType(RLV_LOCK_REMOVE))) )
#endif // LL_RELEASE_FOR_DOWNLOAD
            {
                if (missing_type != LLWearableType::WT_INVALID && missing_type == found.mWearableType)
                {
                    continue;
                }
// [/RLVa:KB]
                if (skip_type != LLWearableType::WT_INVALID && skip_type == found.mWearableType)
                {
                    found.mAssetID.generate(); // Replace with new UUID, guaranteed not to exist in DB
                }
// [RLVa:KB] - Checked: 2010-12-15 (RLVa-1.2.2)
            }
// [/RLVa:KB]
            //pushing back, not front, to preserve order of wearables for LLAgentWearables
            holder->getFoundList().push_back(found);
        }
        else
        {
            if (!item)
            {
                LL_WARNS() << "Attempt to wear a null item " << LL_ENDL;
            }
            else if (!linked_item)
            {
                LL_WARNS() << "Attempt to wear a broken link [ name:" << item->getName() << " ] " << LL_ENDL;
            }
        }
    }

    selfStartPhase("get_wearables_2");

    for (LLWearableHoldingPattern::found_list_t::iterator it = holder->getFoundList().begin();
         it != holder->getFoundList().end(); ++it)
    {
        LLFoundData& found = *it;

        LL_DEBUGS() << self_av_string() << "waiting for onWearableAssetFetch callback, asset " << found.mAssetID.asString() << LL_ENDL;

        // Fetch the wearables about to be worn.
        LLWearableList::instance().getAsset(found.mAssetID,
                                            found.mName,
                                            gAgentAvatarp,
                                            found.mAssetType,
                                            onWearableAssetFetch,
                                            (void*)holder);

    }

    holder->resetTime(gSavedSettings.getF32("MaxWearableWaitTime"));
    if (!holder->pollFetchCompletion())
    {
        doOnIdleRepeating(boost::bind(&LLWearableHoldingPattern::pollFetchCompletion,holder));
    }
    post_update_func();

    LL_DEBUGS("Avatar") << "HP block ends, elapsed " << hp_block_timer.getElapsedTimeF32() << LL_ENDL;
}

void LLAppearanceMgr::getDescendentsOfAssetType(const LLUUID& category,
                                                    LLInventoryModel::item_array_t& items,
                                                    LLAssetType::EType type)
{
    LLInventoryModel::cat_array_t cats;
    LLIsType is_of_type(type);
    gInventory.collectDescendentsIf(category,
                                    cats,
                                    items,
                                    LLInventoryModel::EXCLUDE_TRASH,
                                    is_of_type);
}

void LLAppearanceMgr::getUserDescendents(const LLUUID& category,
                                             LLInventoryModel::item_array_t& wear_items,
                                             LLInventoryModel::item_array_t& obj_items,
                                             LLInventoryModel::item_array_t& gest_items)
{
    LLInventoryModel::cat_array_t wear_cats;
    LLFindWearables is_wearable;
    gInventory.collectDescendentsIf(category,
                                    wear_cats,
                                    wear_items,
                                    LLInventoryModel::EXCLUDE_TRASH,
                                    is_wearable);

    LLInventoryModel::cat_array_t obj_cats;
    LLIsType is_object( LLAssetType::AT_OBJECT );
    gInventory.collectDescendentsIf(category,
                                    obj_cats,
                                    obj_items,
                                    LLInventoryModel::EXCLUDE_TRASH,
                                    is_object);

    // Find all gestures in this folder
    LLInventoryModel::cat_array_t gest_cats;
    LLIsType is_gesture( LLAssetType::AT_GESTURE );
    gInventory.collectDescendentsIf(category,
                                    gest_cats,
                                    gest_items,
                                    LLInventoryModel::EXCLUDE_TRASH,
                                    is_gesture);
}

LLAdmission LLAppearanceMgr::tryUpdateWearableAsset(const LLPointer<LLViewerInventoryItem>& snapshot,
    const LLPointer<LLInventoryCallback>& callback) try
{
    auto source = std::make_shared<MutationSource>();
    source->rows.emplace_back(MutationSource::Kind::Update, snapshot->getUUID());
    source->rows.back().snapshot = snapshot;
    return admitMutationSource(source, callback); // fixed-ID/weak-owner callback, no owning graph
}
catch (const std::bad_alloc&)
{ return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }

LLAdmission LLAppearanceMgr::tryFetchCategoryLinks(const LLUUID& category, const nullary_func_t& callback,
    size_t callbackBytes) try
{
    if (!callback) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (callbackBytes > MAX_MUTATION_BYTES - 8192) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    auto source = std::make_shared<MutationSource>();
    source->rows.emplace_back(MutationSource::Kind::ReadCategory, category);
    source->rows.back().notify = false;
    // Caller declares any owning graph; fixed-ID/nonowning callbacks use zero.
    LLPointer<LLInventoryCallback> completion = new LLAppearanceAfterMutation(callback, false);
    return admitMutationSource(source, completion, callbackBytes);
}
catch (const std::bad_alloc&) { return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }

LLAdmission LLAppearanceMgr::tryWearInventoryCategory(LLInventoryCategory* category, bool copy, bool append,
    const LLPointer<LLInventoryCallback>& callback, size_t callbackBytes) try
{
    if (!category) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (callbackBytes > MAX_MUTATION_BYTES - 8192) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    for (const auto& pending : mMutationSources)
        if (pending && !pending->cancelled && !pending->finished && pending->finalID == category->getUUID())
            return LLAdmission::refused(LLAdmission::Code::Busy);
    for (size_t i = 0; i < mMutationWaitingCount; ++i)
    {
        const auto& pending = mMutationWaiting[(mMutationWaitingHead + i) % MAX_MUTATION_WAITING];
        if (pending && !pending->cancelled && pending->finalID == category->getUUID())
            return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    auto source = std::make_shared<MutationSource>();
    source->finalID = category->getUUID(); source->finalCallback = callback; source->finalBytes = callbackBytes;
    source->append = append;
    const bool library = copy && AISAPI::isAvailable();
    source->rows.emplace_back(library ? MutationSource::Kind::LibraryCategory : MutationSource::Kind::ReadCategory, category->getUUID());
    auto& row = source->rows.back(); row.notify = false;
    if (library)
    {
        source->wearCategory = true;
        row.destination = gInventory.findCategoryUUIDForType(LLFolderType::FT_CLOTHING);
        if (row.destination.isNull()) row.destination = gInventory.getRootFolderID();
    }
    else { source->prepareWear = true; source->copyWear = copy; source->finishID = category->getUUID(); }
    const auto status = admitMutationSource(source, LLPointer<LLInventoryCallback>());
    if (status.accepted()) { try { gAgentWearables.notifyLoadingStarted(); } catch (const std::bad_alloc&) {} }
    return status;
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

void LLAppearanceMgr::wearInventoryCategory(LLInventoryCategory* category, bool copy, bool append)
{
    const auto status = tryWearInventoryCategory(category, copy, append);
    if (!status.accepted()) inventory_operation_admitted(status);
}

void LLAppearanceMgr::admitWearCategory()
{
    auto& source = mWearAdmission;
    if (!source.pending || source.paused) return;
    auto result = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    bool copy_from_library = false;
    try
    {
        auto* category = gInventory.getCategory(source.category);
        if (!category || gDisconnected || LLApp::isExiting())
            result = LLAdmission::refused(LLAdmission::Code::Unavailable);
        else if ((copy_from_library = source.copy && AISAPI::isAvailable()))
        {
            LLUUID parent_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_CLOTHING);
            if (parent_id.isNull()) parent_id = gInventory.getRootFolderID();
            if (!source.copyCallback)
            {
                LLPointer<LLInventoryCallback> inner = new LLWearCategoryAfterCopy(source.append);
                source.copyCallback = new LLTrackPhaseWrapper("wear_inventory_category_callback", inner, false);
            }
            AISAPI::completion_t callback = [owned = source.copyCallback](const LLUUID& id)
            { doAppearanceCb(owned, id); };
            result = AISAPI::CopyLibraryCategory(source.category, parent_id, false, callback);
        }
        else
        {
            if (!source.fetchCallback)
            {
                const LLUUID id = source.category;
                const bool copy = source.copy, append = source.append;
                source.fetchCallback = [id, copy, append]
                { LLAppearanceMgr::instance().wearCategoryFinal(id, copy, append); };
            }
            if (AISAPI::isAvailable() && category->getPreferredType() == LLFolderType::FT_OUTFIT)
                result = LLInventoryModelBackgroundFetch::instance().fetchFolderAndLinks(source.category, source.fetchCallback);
            else
            {
                callAfterCategoryFetch(source.category, source.fetchCallback);
                result = LLAdmission::admitted();
            }
        }
    }
    catch (const std::bad_alloc&) {}
    if (result.accepted())
    {
        // Commit source state before UI phases. Allocation in diagnostics or
        // loading decoration must never turn acceptance into a retryable write.
        source.pending = false;
        source.allocationAttempts = 0;
        auto callback = source.copyCallback;
        source.copyCallback = nullptr;
        source.fetchCallback.clear();
        try
        {
            selfClearPhases();
            selfStartPhase("wear_inventory_category");
            gAgentWearables.notifyLoadingStarted();
            if (copy_from_library)
                static_cast<LLTrackPhaseWrapper*>(callback.get())->start();
            else selfStartPhase("wear_inventory_category_fetch");
        }
        catch (const std::bad_alloc&) {} // accepted source never repeats
        return;
    }
    source.timer.setTimerExpirySec(0.25f);
    if (result.code() == LLAdmission::Code::Busy) return;
    if (result.code() == LLAdmission::Code::AllocationDeferred && ++source.allocationAttempts < 3) return;
    source.paused = true;
    inventory_operation_admitted(result);
}

S32 LLAppearanceMgr::getActiveCopyOperations() const
{
    S32 count = 0;
    const auto copying = [](const std::shared_ptr<MutationSource>& source)
    {
        if (source && !source->cancelled && !source->finished)
            for (size_t i = source->cursor; i < source->rows.size(); ++i)
                if (source->rows[i].kind == MutationSource::Kind::Copy) return true;
        return false;
    };
    for (const auto& source : mMutationSources) count += copying(source) ? 1 : 0;
    for (size_t i = 0; i < mMutationWaitingCount; ++i) // #1771: queued sources count too
        count += copying(mMutationWaiting[(mMutationWaitingHead + i) % MAX_MUTATION_WAITING]) ? 1 : 0;
    return count;
}

void LLAppearanceMgr::wearCategoryFinal(const LLUUID& cat_id, bool copy_items, bool append) try
{
    selfStopPhase("wear_inventory_category_fetch");
    const auto* category = gInventory.getCategory(cat_id);
    if (!category || !gInventory.isCategoryComplete(cat_id))
    { inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::Unavailable))); return; }
    if (!copy_items) { wearInventoryCategoryOnAvatar(gInventory.getCategory(cat_id), append); return; }
    LLInventoryModel::cat_array_t* cats = nullptr;
    LLInventoryModel::item_array_t* items = nullptr;
    gInventory.getDirectDescendentsOf(cat_id, cats, items);
    if (!items || items->size() > 1023)
    { inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::TooLarge))); return; }
    auto source = std::make_shared<MutationSource>();
    source->wearCategory = true; source->append = append;
    source->rows.emplace_back(MutationSource::Kind::Category, cat_id);
    auto& folder = source->rows.back(); folder.notify = false;
    folder.name = category->getName(); folder.thumbnail = category->getThumbnailUUID();
    folder.destination = gInventory.findCategoryUUIDForType(!items->empty() && items->front()->getInventoryType() == LLInventoryType::IT_GESTURE
        ? LLFolderType::FT_GESTURE : LLFolderType::FT_CLOTHING);
    if (folder.destination.isNull()) folder.destination = gInventory.getRootFolderID();
    for (const auto& item : *items)
    {
        source->rows.emplace_back(MutationSource::Kind::Copy, item->getUUID());
        auto& row = source->rows.back(); row.createdDestination = true; row.notify = false;
        row.owner = item->getPermissions().getOwner(); row.name = item->getName();
    }
    const auto status = admitMutationSource(source, LLPointer<LLInventoryCallback>());
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

// *NOTE: hack to get from avatar inventory to avatar
void LLAppearanceMgr::wearInventoryCategoryOnAvatar( LLInventoryCategory* category, bool append )
{
    // Avoid unintentionally overwriting old wearables.  We have to do
    // this up front to avoid having to deal with the case of multiple
    // wearables being dirty.
    if (!category) return;

    if ( !LLInventoryCallbackManager::is_instantiated() )
    {
        // shutting down, ignore.
        return;
    }

    LL_INFOS("Avatar") << self_av_string() << "wearInventoryCategoryOnAvatar '" << category->getName()
             << "'" << LL_ENDL;
    LLUIUsage::instance().logCommand("Avatar.WearCategory");

    if (gAgentCamera.cameraCustomizeAvatar())
    {
        // switching to outfit editor should automagically save any currently edited wearable
        LLFloaterSidePanelContainer::showPanel("appearance", LLSD().with("type", "edit_outfit"));
    }

    LLAppearanceMgr::changeOutfit(true, category->getUUID(), append);
}

// FIXME do we really want to search entire inventory for matching name?
void LLAppearanceMgr::wearOutfitByName(const std::string& name)
{
    LL_INFOS("Avatar") << self_av_string() << "Wearing category " << name << LL_ENDL;

    LLInventoryModel::cat_array_t cat_array;
    LLInventoryModel::item_array_t item_array;
    LLNameCategoryCollector has_name(name);
    gInventory.collectDescendentsIf(gInventory.getRootFolderID(),
                                    cat_array,
                                    item_array,
                                    LLInventoryModel::EXCLUDE_TRASH,
                                    has_name);
    bool copy_items = false;
    LLInventoryCategory* cat = NULL;
    if (cat_array.size() > 0)
    {
        // Just wear the first one that matches
        cat = cat_array.at(0);
    }
    else
    {
        gInventory.collectDescendentsIf(LLUUID::null,
                                        cat_array,
                                        item_array,
                                        LLInventoryModel::EXCLUDE_TRASH,
                                        has_name);
        if(cat_array.size() > 0)
        {
            cat = cat_array.at(0);
            copy_items = true;
        }
    }

    if(cat)
    {
        LLAppearanceMgr::wearInventoryCategory(cat, copy_items, false);
    }
    else
    {
        LL_WARNS() << "Couldn't find outfit " <<name<< " in wearOutfitByName()"
                << LL_ENDL;
    }
}

bool areMatchingWearables(const LLViewerInventoryItem *a, const LLViewerInventoryItem *b)
{
    return (a->isWearableType() && b->isWearableType() &&
            (a->getWearableType() == b->getWearableType()));
}

// BAP - note that this runs asynchronously if the item is not already loaded from inventory.
// Dangerous if caller assumes link will exist after calling the function.
LLAdmission LLAppearanceMgr::tryAddCOFItemLink(const LLUUID& item_id, const LLPointer<LLInventoryCallback>& cb,
    const std::string& description, size_t callbackBytes) try
{
    if (const auto* item = gInventory.getItem(item_id)) { return tryAddCOFItemLink(item, cb, description, callbackBytes); }
    if (description.size() > 4096) { return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::TooLarge)); }
    auto source = std::make_shared<MutationSource>();
    source->rows.emplace_back(MutationSource::Kind::ResolveCof, item_id);
    source->rows.back().name = description;
    const auto status = admitMutationSource(source, cb, callbackBytes);
    return status;
}
catch (const std::bad_alloc&)
{ return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }

LLAdmission LLAppearanceMgr::tryAddCOFItemLink(const LLInventoryItem* item, const LLPointer<LLInventoryCallback>& cb,
    const std::string& description, size_t callbackBytes) try
{
    const LLViewerInventoryItem *vitem = dynamic_cast<const LLViewerInventoryItem*>(item);
    if (!vitem)
    {
        LL_WARNS() << "not an llviewerinventoryitem, failed" << LL_ENDL;
        return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::Unavailable));
    }

    auto source = std::make_shared<MutationSource>();
    LLInvCreateLog::Site inv_site("COF link"); // #461

    LLInventoryModel::cat_array_t cat_array;
    LLInventoryModel::item_array_t item_array;
    gInventory.collectDescendents(LLAppearanceMgr::getCOF(),
                                  cat_array,
                                  item_array,
                                  LLInventoryModel::EXCLUDE_TRASH);
    if (item_array.size() > 1023 || description.size() > 4096)
    { return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::TooLarge)); }
    bool linked_already = false;
    for (size_t i=0; i<item_array.size(); i++)
    {
        // Are these links to the same object?
        const LLViewerInventoryItem* inv_item = item_array.at(i).get();
        const LLWearableType::EType wearable_type = inv_item->getWearableType();

        const bool is_body_part =    (wearable_type == LLWearableType::WT_SHAPE)
                                  || (wearable_type == LLWearableType::WT_HAIR)
                                  || (wearable_type == LLWearableType::WT_EYES)
                                  || (wearable_type == LLWearableType::WT_SKIN);

        if (inv_item->getLinkedUUID() == vitem->getLinkedUUID())
        {
            linked_already = true;
        }
        // Are these links to different items of the same body part
        // type? If so, new item will replace old.
        else if ((vitem->isWearableType()) && (vitem->getWearableType() == wearable_type))
        {
            if (is_body_part && inv_item->getIsLinkType())
            {
                source->rows.emplace_back(MutationSource::Kind::Remove, inv_item->getUUID());
            }
            else if (!gAgentWearables.canAddWearable(wearable_type))
            {
                // MULTI-WEARABLES: make sure we don't go over clothing limits
                source->rows.emplace_back(MutationSource::Kind::Remove, inv_item->getUUID());
            }
// [SL:KB] - Patch: Appearance-WearableDuplicateAssets | Checked: 2011-07-24 (Catznip-2.6.0e) | Added: Catznip-2.6.0e
            else if ( (vitem->getWearableType() == wearable_type) && (vitem->getAssetUUID() == inv_item->getAssetUUID()) )
            {
                // Only allow one wearable per unique asset
                linked_already = true;
            }
// [/SL:KB]
        }
    }

    if (!linked_already)
    {
        MutationSource::Row link(MutationSource::Kind::Link, vitem->getUUID());
        link.destination = getCOF(); link.snapshot = new LLViewerInventoryItem(vitem);
        link.snapshot->setDescription(description);
        source->rows.insert(source->rows.begin(), std::move(link)); // positive new link before old removals

    }
    source->labelPending = vitem->getLinkedUUID();
    const auto status = admitMutationSource(source, cb, callbackBytes);
    return status;
}
catch (const std::bad_alloc&)
{ return mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }

void LLAppearanceMgr::addCOFItemLink(const LLUUID& id, LLPointer<LLInventoryCallback> callback, const std::string description)
{
    const auto status = tryAddCOFItemLink(id, callback, description);
    if (!status.accepted()) inventory_operation_admitted(status);
}
void LLAppearanceMgr::addCOFItemLink(const LLInventoryItem* item, LLPointer<LLInventoryCallback> callback, const std::string description)
{
    const auto status = tryAddCOFItemLink(item, callback, description);
    if (!status.accepted()) inventory_operation_admitted(status);
}

LLInventoryModel::item_array_t LLAppearanceMgr::findCOFItemLinks(const LLUUID& item_id)
{
    LLInventoryModel::item_array_t result;

    LLUUID linked_id = gInventory.getLinkedItemID(item_id);
    LLInventoryModel::cat_array_t cat_array;
    LLInventoryModel::item_array_t item_array;
    gInventory.collectDescendents(LLAppearanceMgr::getCOF(),
                                  cat_array,
                                  item_array,
                                  LLInventoryModel::EXCLUDE_TRASH);
    for (S32 i=0; i<item_array.size(); i++)
    {
        const LLViewerInventoryItem* inv_item = item_array.at(i).get();
        if (inv_item->getLinkedUUID() == linked_id)
        {
            result.push_back(item_array.at(i));
        }
    }
    return result;
}

bool LLAppearanceMgr::isLinkedInCOFUncached(const LLUUID& item_id)
{
    LLInventoryModel::item_array_t links = LLAppearanceMgr::instance().findCOFItemLinks(item_id);
    return links.size() > 0;
}

// Same answer as findCOFItemLinks(item_id).size() > 0 without walking the COF:
// that walk matches every COF descendant whose getLinkedUUID() equals the target, i.e.
// (a) links to the target (found through the backlink index, which also holds broken
// links) and (b) the target item itself if it sits in the COF.
bool LLAppearanceMgr::isLinkedInCOF(const LLUUID& item_id)
{
    const LLUUID cof_id = getCOF();
    if (cof_id.isNull())
    {
        // Not initialised yet: keep the original behaviour exactly.
        return isLinkedInCOFUncached(item_id);
    }

    const LLUUID linked_id = gInventory.getLinkedItemID(item_id);
    bool result = false;
    if (linked_id.notNull())
    {
        uuid_vec_t link_ids;
        gInventory.collectLinkIDsTo(linked_id, link_ids);
        for (const LLUUID& link_id : link_ids)
        {
            if (gInventory.isObjectDescendentOf(link_id, cof_id))
            {
                result = true;
                break;
            }
        }
        if (!result && gInventory.getItem(linked_id) && gInventory.isObjectDescendentOf(linked_id, cof_id))
        {
            result = true;
        }
    }

    if (LLInventoryModel::verifyCaches())
    {
        const bool slow = isLinkedInCOFUncached(item_id);
        if (slow != result)
        {
            LL_WARNS("InventoryCacheVerify") << "isLinkedInCOF mismatch for " << item_id << " (linked " << linked_id
                << "): backlinks say " << result << ", COF walk says " << slow << LL_ENDL;
            return slow;
        }
    }
    return result;
}

void LLAppearanceMgr::removeAllClothesFromAvatar()
{
    // Fetch worn clothes (i.e. the ones in COF).
    LLInventoryModel::item_array_t clothing_items;
    LLInventoryModel::cat_array_t dummy;
    LLIsType is_clothing(LLAssetType::AT_CLOTHING);
    gInventory.collectDescendentsIf(getCOF(),
                                    dummy,
                                    clothing_items,
                                    LLInventoryModel::EXCLUDE_TRASH,
                                    is_clothing);
    uuid_vec_t item_ids;
    for (LLInventoryModel::item_array_t::iterator it = clothing_items.begin();
        it != clothing_items.end(); ++it)
    {
        item_ids.push_back((*it).get()->getLinkedUUID());
    }

    // Take them off by removing from COF.
    removeItemsFromAvatar(item_ids);
}

void LLAppearanceMgr::removeAllAttachmentsFromAvatar()
{
    if (!isAgentAvatarValid()) return;

    LLAgentWearables::llvo_vec_t objects_to_remove;

    for (LLVOAvatar::attachment_map_t::iterator iter = gAgentAvatarp->mAttachmentPoints.begin();
         iter != gAgentAvatarp->mAttachmentPoints.end();)
    {
        LLVOAvatar::attachment_map_t::iterator curiter = iter++;
        LLViewerJointAttachment* attachment = curiter->second;
        for (LLViewerJointAttachment::attachedobjs_vec_t::iterator attachment_iter = attachment->mAttachedObjects.begin();
             attachment_iter != attachment->mAttachedObjects.end();
             ++attachment_iter)
        {
            LLViewerObject *attached_object = attachment_iter->get();
            if (attached_object)
            {
                objects_to_remove.push_back(attached_object);
            }
        }
    }
    uuid_vec_t ids_to_remove;
    for (LLAgentWearables::llvo_vec_t::iterator it = objects_to_remove.begin();
         it != objects_to_remove.end();
         ++it)
    {
        ids_to_remove.push_back((*it)->getAttachmentItemID());
    }
    removeItemsFromAvatar(ids_to_remove);
}

class LLUpdateOnCOFLinkRemove : public LLInventoryCallback
{
public:
    LLUpdateOnCOFLinkRemove(const LLUUID& remove_item_id, LLPointer<LLInventoryCallback> cb = NULL):
        mItemID(remove_item_id),
        mCB(cb)
    {
    }

    /* virtual */ void fire(const LLUUID& item_id)
    {
        // just removed cof link, "(wear)" suffix depends on presence of link, so update label
        gInventory.addChangedMask(LLInventoryObserver::LABEL, mItemID);
        if (mCB.notNull())
        {
            mCB->fire(item_id);
        }
    }

private:
    LLUUID mItemID;
    LLPointer<LLInventoryCallback> mCB;
};

//void LLAppearanceMgr::removeCOFItemLinks(const LLUUID& item_id, LLPointer<LLInventoryCallback> cb)
// [SL:KB] - Patch: Appearance-AISFilter | Checked: 2015-05-02 (Catznip-3.7)
void LLAppearanceMgr::removeCOFItemLinks(const LLUUID& item_id, LLPointer<LLInventoryCallback> cb, bool immediate_delete)
// [/SL:KB]
try
{
    auto source = std::make_shared<MutationSource>();
    const auto items = findCOFItemLinks(item_id);
    if (items.size() > 1024) { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    for (const auto& item : items)
    {
        if (rlv_handler_t::isEnabled()) RLV_ASSERT(rlvPredCanRemoveItem(item));
        source->rows.emplace_back(MutationSource::Kind::Remove, item->getUUID());
        source->rows.back().immediate = immediate_delete; source->rows.back().label = item_id;
    }
    const auto status = admitMutationSource(source, cb);
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

void LLAppearanceMgr::removeCOFLinksOfType(LLWearableType::EType type, LLPointer<LLInventoryCallback> cb)
try
{
    LLFindWearablesOfType filter_wearables_of_type(type);
    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    LLInventoryModel::item_array_t::const_iterator it;

    gInventory.collectDescendentsIf(getCOF(), cats, items, true, filter_wearables_of_type);
    auto source = std::make_shared<MutationSource>();
    if (items.size() > 1024) { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    for (it = items.begin(); it != items.end(); ++it)
    {
        const LLViewerInventoryItem* item = *it;
        if (item->getIsLinkType()) // we must operate on links only
        {
// [RLVa:KB] - Checked: 2013-02-12 (RLVa-1.4.8)
            if (rlv_handler_t::isEnabled())
            {
                RLV_ASSERT(rlvPredCanRemoveItem(item));
            }
// [/RLVa:KB]
            source->rows.emplace_back(MutationSource::Kind::Remove, item->getUUID());
        }
    }
    const auto status = admitMutationSource(source, cb);
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

void LLAppearanceMgr::updateIsDirty()
{
    LLUUID cof = getCOF();
    LLUUID base_outfit;

    // find base outfit link
    const LLViewerInventoryItem* base_outfit_item = getBaseOutfitLink();
    LLViewerInventoryCategory* catp = NULL;
    if (base_outfit_item && base_outfit_item->getIsLinkType())
    {
        catp = base_outfit_item->getLinkedCategory();
    }
    if(catp && catp->getPreferredType() == LLFolderType::FT_OUTFIT)
    {
        base_outfit = catp->getUUID();
    }

    // Set dirty to "false" if no base outfit found to disable "Save"
    // and leave only "Save As" enabled in My Outfits.
    mOutfitIsDirty = false;

    if (base_outfit.notNull())
    {
        LLIsValidItemLink collector;

        LLInventoryModel::cat_array_t cof_cats;
        LLInventoryModel::item_array_t cof_items;
        gInventory.collectDescendentsIf(cof, cof_cats, cof_items,
                                      LLInventoryModel::EXCLUDE_TRASH, collector);

        LLInventoryModel::cat_array_t outfit_cats;
        LLInventoryModel::item_array_t outfit_items;
        gInventory.collectDescendentsIf(base_outfit, outfit_cats, outfit_items,
                                      LLInventoryModel::EXCLUDE_TRASH, collector);

        for (U32 i = 0; i < outfit_items.size(); ++i)
        {
            LLViewerInventoryItem* linked_item = outfit_items.at(i)->getLinkedItem();
            if (linked_item != NULL && linked_item->getActualType() == LLAssetType::AT_TEXTURE)
            {
                outfit_items.erase(outfit_items.begin() + i);
                break;
            }
        }

        if(outfit_items.size() != cof_items.size())
        {
            LL_DEBUGS("Avatar") << "item count different - base " << outfit_items.size() << " cof " << cof_items.size() << LL_ENDL;
            // Current outfit folder should have one more item than the outfit folder.
            // this one item is the link back to the outfit folder itself.
            mOutfitIsDirty = true;
            return;
        }

        //"dirty" - also means a difference in linked UUIDs and/or a difference in wearables order (links' descriptions)
        std::sort(cof_items.begin(), cof_items.end(), sort_by_linked_uuid);
        std::sort(outfit_items.begin(), outfit_items.end(), sort_by_linked_uuid);

        for (U32 i = 0; i < cof_items.size(); ++i)
        {
            LLViewerInventoryItem *item1 = cof_items.at(i);
            LLViewerInventoryItem *item2 = outfit_items.at(i);

            if (item1->getLinkedUUID() != item2->getLinkedUUID() ||
                item1->getName() != item2->getName() ||
                item1->getActualDescription() != item2->getActualDescription())
            {
                if (item1->getLinkedUUID() != item2->getLinkedUUID())
                {
                    LL_DEBUGS("Avatar") << "link id different " << LL_ENDL;
                }
                else
                {
                    if (item1->getName() != item2->getName())
                    {
                        LL_DEBUGS("Avatar") << "name different " << item1->getName() << " " << item2->getName() << LL_ENDL;
                    }
                    if (item1->getActualDescription() != item2->getActualDescription())
                    {
                        LL_DEBUGS("Avatar") << "desc different " << item1->getActualDescription()
                                            << " " << item2->getActualDescription()
                                            << " names " << item1->getName() << " " << item2->getName() << LL_ENDL;
                    }
                }
                mOutfitIsDirty = true;
                return;
            }
        }
    }
    llassert(!mOutfitIsDirty);
    LL_DEBUGS("Avatar") << "clean" << LL_ENDL;
}

// *HACK: Must match name in Library or agent inventory
//const std::string ROOT_GESTURES_FOLDER = "Gestures";
const std::string COMMON_GESTURES_FOLDER = "Common Gestures";
const std::string MALE_GESTURES_FOLDER = "Male Gestures";
const std::string FEMALE_GESTURES_FOLDER = "Female Gestures";
const std::string SPEECH_GESTURES_FOLDER = "Speech Gestures";
const std::string OTHER_GESTURES_FOLDER = "Other Gestures";

void LLAppearanceMgr::copyLibraryGestures()
{
    LL_INFOS("Avatar") << self_av_string() << "Copying library gestures" << LL_ENDL;

    // Copy gestures
    LLUUID lib_gesture_cat_id =
        gInventory.findLibraryCategoryUUIDForType(LLFolderType::FT_GESTURE);
    if (lib_gesture_cat_id.isNull())
    {
        LL_WARNS() << "Unable to copy gestures, source category not found" << LL_ENDL;
    }
    LLUUID dst_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_GESTURE);

    std::vector<std::string> gesture_folders_to_copy;
    gesture_folders_to_copy.push_back(MALE_GESTURES_FOLDER);
    gesture_folders_to_copy.push_back(FEMALE_GESTURES_FOLDER);
    gesture_folders_to_copy.push_back(COMMON_GESTURES_FOLDER);
    gesture_folders_to_copy.push_back(SPEECH_GESTURES_FOLDER);
    gesture_folders_to_copy.push_back(OTHER_GESTURES_FOLDER);

    for(std::vector<std::string>::iterator it = gesture_folders_to_copy.begin();
        it != gesture_folders_to_copy.end();
        ++it)
    {
        std::string& folder_name = *it;

        LLPointer<LLInventoryCallback> cb(NULL);

        // After copying gestures, activate Common, Other, plus
        // Male and/or Female, depending upon the initial outfit gender.
        ESex gender = gAgentAvatarp->getSex();

        std::string activate_male_gestures;
        std::string activate_female_gestures;
        switch (gender) {
            case SEX_MALE:
                activate_male_gestures = MALE_GESTURES_FOLDER;
                break;
            case SEX_FEMALE:
                activate_female_gestures = FEMALE_GESTURES_FOLDER;
                break;
            case SEX_BOTH:
                activate_male_gestures = MALE_GESTURES_FOLDER;
                activate_female_gestures = FEMALE_GESTURES_FOLDER;
                break;
        }

        if (folder_name == activate_male_gestures ||
            folder_name == activate_female_gestures ||
            folder_name == COMMON_GESTURES_FOLDER ||
            folder_name == OTHER_GESTURES_FOLDER)
        {
            cb = new LLBoostFuncInventoryCallback(activate_gesture_cb);
        }

        LLUUID cat_id = findDescendentCategoryIDByName(lib_gesture_cat_id,folder_name);
        if (cat_id.isNull())
        {
            LL_WARNS() << self_av_string() << "failed to find gesture folder for " << folder_name << LL_ENDL;
        }
        else
        {
            LL_DEBUGS("Avatar") << self_av_string() << "initiating fetch and copy for " << folder_name << " cat_id " << cat_id << LL_ENDL;
            callAfterCategoryFetch(cat_id,
                                   boost::bind(&LLAppearanceMgr::shallowCopyCategory,
                                               &LLAppearanceMgr::instance(),
                                               cat_id, dst_id, cb));
        }
    }
}

// Handler for anything that's deferred until avatar de-clouds.
void LLAppearanceMgr::onFirstFullyVisible()
{
    gAgentAvatarp->outputRezTiming("Avatar fully loaded");
    gAgentAvatarp->reportAvatarRezTime();
    gAgentAvatarp->debugAvatarVisible();

    // If this is the first time we've ever logged in,
    // then copy default gestures from the library.
    if (gAgent.isFirstLogin()) {
        copyLibraryGestures();
    }
}

// update "dirty" state - defined outside class to allow for calling
// after appearance mgr instance has been destroyed.
void LLAppearanceMgr::completeBaseOutfitSave() try
{
    auto source = std::make_shared<MutationSource>();
    const LLUUID image_id = getOutfitImage();
    if (image_id.notNull())
    {
        source->rows.emplace_back(MutationSource::Kind::Link, image_id);
        source->rows.back().destination = getBaseOutfitUUID();
    }
    LLPointer<LLInventoryCallback> callback = new LLAppearanceAfterMutation([]
    {
        if (!LLAppearanceMgr::instanceExists()) return;
        auto& mgr = LLAppearanceMgr::instance();
        mgr.updateIsDirty(); mgr.setOutfitLocked(false);
        gAgentWearables.notifyLoadingFinished();
    }, false);
    const auto status = admitMutationSource(source, callback);
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

void appearance_mgr_update_dirty_state()
{
    if (LLAppearanceMgr::instanceExists()) LLAppearanceMgr::instance().completeBaseOutfitSave();
}

void update_base_outfit_after_ordering()
{
    LLAppearanceMgr& app_mgr = LLAppearanceMgr::instance();
    app_mgr.setOutfitImage(LLUUID());
    LLInventoryModel::cat_array_t sub_cat_array;
    LLInventoryModel::item_array_t outfit_item_array;
    gInventory.collectDescendents(app_mgr.getBaseOutfitUUID(),
                                sub_cat_array,
                                outfit_item_array,
                                LLInventoryModel::EXCLUDE_TRASH);
    for (LLViewerInventoryItem* outfit_item : outfit_item_array)
    {
        LLViewerInventoryItem* linked_item = outfit_item->getLinkedItem();
        if (linked_item != NULL)
        {
            if (linked_item->getActualType() == LLAssetType::AT_TEXTURE)
            {
                app_mgr.setOutfitImage(linked_item->getLinkedUUID());
                if (linked_item->getName() == LLAppearanceMgr::sExpectedTextureName)
                {
                    // Images with "appropriate" name take priority
                    break;
                }
            }
        }
        else if (outfit_item->getActualType() == LLAssetType::AT_TEXTURE)
        {
            app_mgr.setOutfitImage(outfit_item->getUUID());
            if (outfit_item->getName() == LLAppearanceMgr::sExpectedTextureName)
            {
                // Images with "appropriate" name take priority
                break;
            }
        }
    }

    LLPointer<LLInventoryCallback> dirty_state_updater =
        new LLAppearanceAfterMutation(appearance_mgr_update_dirty_state);

    //COF contains only links so we copy to the Base Outfit only links
    const LLUUID base_outfit_id = app_mgr.getBaseOutfitUUID();
    bool copy_folder_links = false;
    app_mgr.slamCategoryLinks(app_mgr.getCOF(), base_outfit_id, copy_folder_links, dirty_state_updater);

    if (base_outfit_id.notNull())
    {
        LLIsValidItemLink collector;

        LLInventoryModel::cat_array_t cof_cats;
        LLInventoryModel::item_array_t cof_item_array;
        gInventory.collectDescendentsIf(app_mgr.getCOF(), cof_cats, cof_item_array,
            LLInventoryModel::EXCLUDE_TRASH, collector);

        for (U32 i = 0; i < outfit_item_array.size(); ++i)
        {
            LLViewerInventoryItem* linked_item = outfit_item_array.at(i)->getLinkedItem();
            if (linked_item != NULL && linked_item->getActualType() == LLAssetType::AT_TEXTURE)
            {
                outfit_item_array.erase(outfit_item_array.begin() + i);
                break;
            }
        }

        if (outfit_item_array.size() != cof_item_array.size())
        {
            return;
        }

        std::sort(cof_item_array.begin(), cof_item_array.end(), sort_by_linked_uuid);
        std::sort(outfit_item_array.begin(), outfit_item_array.end(), sort_by_linked_uuid);

        for (U32 i = 0; i < cof_item_array.size(); ++i)
        {
            LLViewerInventoryItem *cof_it = cof_item_array.at(i);
            LLViewerInventoryItem *base_it = outfit_item_array.at(i);

            if (cof_it->getActualDescription() != base_it->getActualDescription())
            {
                if (cof_it->getLinkedUUID() == base_it->getLinkedUUID())
                {
                    base_it->setDescription(cof_it->getActualDescription());
                    gInventory.updateItem(base_it);
                }
            }
        }
        LLAppearanceMgr::getInstance()->updateIsDirty();
    }

}

// Save COF changes - update the contents of the current base outfit
// to match the current COF. Fails if no current base outfit is set.
bool LLAppearanceMgr::updateBaseOutfit()
{
    if (isOutfitLocked())
    {
        // don't allow modify locked outfit
        llassert(!isOutfitLocked());
        return false;
    }

    setOutfitLocked(true);

    gAgentWearables.notifyLoadingStarted();

    const LLUUID base_outfit_id = getBaseOutfitUUID();
    if (base_outfit_id.isNull()) return false;
    LL_DEBUGS("Avatar") << "saving cof to base outfit " << base_outfit_id << LL_ENDL;

    LLPointer<LLInventoryCallback> cb =
        new LLAppearanceAfterMutation(update_base_outfit_after_ordering);
    // Really shouldn't be needed unless there's a race condition -
    // updateAppearanceFromCOF() already calls updateClothingOrderingInfo.
    updateClothingOrderingInfo(LLUUID::null, cb);

    return true;
}

void LLAppearanceMgr::divvyWearablesByType(const LLInventoryModel::item_array_t& items, wearables_by_type_t& items_by_type)
{
    items_by_type.resize(LLWearableType::WT_COUNT);
    if (items.empty()) return;

    for (S32 i=0; i<items.size(); i++)
    {
        LLViewerInventoryItem *item = items.at(i);
        if (!item)
        {
            LL_WARNS("Appearance") << "NULL item found" << LL_ENDL;
            continue;
        }
        // Ignore non-wearables.
        if (!item->isWearableType())
            continue;
        LLWearableType::EType type = item->getWearableType();
        if(type < 0 || type >= LLWearableType::WT_COUNT)
        {
            LL_WARNS("Appearance") << "Invalid wearable type. Inventory type does not match wearable flag bitfield." << LL_ENDL;
            continue;
        }
        items_by_type[type].push_back(item);
    }
}

std::string build_order_string(LLWearableType::EType type, U32 i)
{
        std::ostringstream order_num;
        order_num << ORDER_NUMBER_SEPARATOR << type * 100 + i;
        return order_num.str();
}

struct WearablesOrderComparator
{
    LOG_CLASS(WearablesOrderComparator);
    WearablesOrderComparator(const LLWearableType::EType type)
    {
        mControlSize = static_cast<U32>(build_order_string(type, 0).size());
    };

    bool operator()(const LLInventoryItem* item1, const LLInventoryItem* item2)
    {
        const std::string& desc1 = item1->getActualDescription();
        const std::string& desc2 = item2->getActualDescription();

        bool item1_valid = (desc1.size() == mControlSize) && (ORDER_NUMBER_SEPARATOR == desc1[0]);
        bool item2_valid = (desc2.size() == mControlSize) && (ORDER_NUMBER_SEPARATOR == desc2[0]);

        if (item1_valid && item2_valid)
            return desc1 < desc2;

        //we need to sink down invalid items: items with empty descriptions, items with "Broken link" descriptions,
        //items with ordering information but not for the associated wearables type
        if (!item1_valid && item2_valid)
            return false;
        else if (item1_valid && !item2_valid)
            return true;

        return item1->getName() < item2->getName();
    }

    U32 mControlSize;
};

void LLAppearanceMgr::getWearableOrderingDescUpdates(LLInventoryModel::item_array_t& wear_items,
                                                     desc_map_t& desc_map)
{
    wearables_by_type_t items_by_type(LLWearableType::WT_COUNT);
    divvyWearablesByType(wear_items, items_by_type);

    for (U32 type = LLWearableType::WT_SHIRT; type < LLWearableType::WT_COUNT; type++)
    {
        U32 size = static_cast<U32>(items_by_type[type].size());
        if (!size) continue;

        //sinking down invalid items which need reordering
        std::sort(items_by_type[type].begin(), items_by_type[type].end(), WearablesOrderComparator((LLWearableType::EType) type));

        //requesting updates only for those links which don't have "valid" descriptions
        for (U32 i = 0; i < size; i++)
        {
            LLViewerInventoryItem* item = items_by_type[type][i];
            if (!item) continue;

            std::string new_order_str = build_order_string((LLWearableType::EType)type, i);
            if (new_order_str == item->getActualDescription()) continue;

            desc_map[item->getUUID()] = new_order_str;
        }
    }
}

bool LLAppearanceMgr::validateClothingOrderingInfo(LLUUID cat_id)
{
    // COF is processed if cat_id is not specified
    if (cat_id.isNull())
    {
        cat_id = getCOF();
    }

    LLInventoryModel::item_array_t wear_items;
    getDescendentsOfAssetType(cat_id, wear_items, LLAssetType::AT_CLOTHING);

    // Identify items for which desc needs to change.
    desc_map_t desc_map;
    getWearableOrderingDescUpdates(wear_items, desc_map);

    for (desc_map_t::const_iterator it = desc_map.begin();
         it != desc_map.end(); ++it)
    {
        const LLUUID& item_id = it->first;
        const std::string& new_order_str = it->second;
        LLViewerInventoryItem *item = gInventory.getItem(item_id);
        LL_WARNS() << "Order validation fails: " << item->getName()
                << " needs to update desc to: " << new_order_str
                << " (from: " << item->getActualDescription() << ")" << LL_ENDL;
    }

    return desc_map.size() == 0;
}

void LLAppearanceMgr::updateClothingOrderingInfo(LLUUID cat_id,
                                                 LLPointer<LLInventoryCallback> cb)
try
{
    // COF is processed if cat_id is not specified
    if (cat_id.isNull())
    {
        cat_id = getCOF();
    }

    LLInventoryModel::item_array_t wear_items;
    getDescendentsOfAssetType(cat_id, wear_items, LLAssetType::AT_CLOTHING);

    // Identify items for which desc needs to change.
    desc_map_t desc_map;
    getWearableOrderingDescUpdates(wear_items, desc_map);

    auto source = std::make_shared<MutationSource>();
    if (desc_map.size() > 1024) { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    for (desc_map_t::const_iterator it = desc_map.begin();
         it != desc_map.end(); ++it)
    {
        LLSD updates;
        const LLUUID& item_id = it->first;
        const std::string& new_order_str = it->second;
        LLViewerInventoryItem *item = gInventory.getItem(item_id);
        LL_DEBUGS("Avatar") << item->getName() << " updating desc to: " << new_order_str
            << " (was: " << item->getActualDescription() << ")" << LL_ENDL;
        updates["desc"] = new_order_str;
        source->rows.emplace_back(MutationSource::Kind::Update, item_id);
        source->rows.back().data = updates;
    }

    const auto status = admitMutationSource(source, cb);
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }


LLSD LLAppearanceMgr::dumpCOF() const
{
    LLSD links = LLSD::emptyArray();
    LLMD5 md5;

    LLInventoryModel::cat_array_t cat_array;
    LLInventoryModel::item_array_t item_array;
    gInventory.collectDescendents(getCOF(),cat_array,item_array,LLInventoryModel::EXCLUDE_TRASH);
    for (S32 i=0; i<item_array.size(); i++)
    {
        const LLViewerInventoryItem* inv_item = item_array.at(i).get();
        LLSD item;
        LLUUID item_id(inv_item->getUUID());
        md5.update((unsigned char*)item_id.mData, 16);
        item["description"] = inv_item->getActualDescription();
        md5.update(inv_item->getActualDescription());
        item["asset_type"] = inv_item->getActualType();
        LLUUID linked_id(inv_item->getLinkedUUID());
        item["linked_id"] = linked_id;
        md5.update((unsigned char*)linked_id.mData, 16);

        if (LLAssetType::AT_LINK == inv_item->getActualType())
        {
            const LLViewerInventoryItem* linked_item = inv_item->getLinkedItem();
            if (NULL == linked_item)
            {
                LL_WARNS() << "Broken link for item '" << inv_item->getName()
                        << "' (" << inv_item->getUUID()
                        << ") during requestServerAppearanceUpdate" << LL_ENDL;
                continue;
            }
            // Some assets may be 'hidden' and show up as null in the viewer.
            //if (linked_item->getAssetUUID().isNull())
            //{
            //  LL_WARNS() << "Broken link (null asset) for item '" << inv_item->getName()
            //          << "' (" << inv_item->getUUID()
            //          << ") during requestServerAppearanceUpdate" << LL_ENDL;
            //  continue;
            //}
            LLUUID linked_asset_id(linked_item->getAssetUUID());
            md5.update((unsigned char*)linked_asset_id.mData, 16);
            U32 flags = linked_item->getFlags();
            md5.update(std::to_string(flags));
        }
        else if (LLAssetType::AT_LINK_FOLDER != inv_item->getActualType())
        {
            LL_WARNS() << "Non-link item '" << inv_item->getName()
                    << "' (" << inv_item->getUUID()
                    << ") type " << (S32) inv_item->getActualType()
                    << " during requestServerAppearanceUpdate" << LL_ENDL;
            continue;
        }
        links.append(item);
    }
    LLSD result = LLSD::emptyMap();
    result["cof_contents"] = links;
    char cof_md5sum[MD5HEX_STR_SIZE];
    md5.finalize();
    md5.hex_digest(cof_md5sum);
    result["cof_md5sum"] = std::string(cof_md5sum);
    return result;
}

void LLAppearanceMgr::cleanupMutationSources()
{
    mMutationsClosed = true;
    for (auto& slot : mMutationSources)
    {
        const auto source = slot;
        if (!source) continue;
        source->cancelled = true;
        if (!source->finished && !source->failedNotified && source->callback)
        { source->failedNotified = true; source->callback->fire(LLUUID::null); }
        if (!source->finished && source->finalCallback && !source->finalNotified)
        { source->finalNotified = true; source->finalCallback->fire(LLUUID::null); }
        source->callback = nullptr; source->receipt = nullptr; source->finalCallback = nullptr;
        slot.reset();
    }
    // Waiting sources never sent anything; they end with the same terminal
    // failure notice as an unstarted active source.
    while (mMutationWaitingCount)
    {
        const auto source = std::move(mMutationWaiting[mMutationWaitingHead]);
        mMutationWaiting[mMutationWaitingHead].reset();
        mMutationWaitingHead = (mMutationWaitingHead + 1) % MAX_MUTATION_WAITING;
        --mMutationWaitingCount;
        if (!source) continue;
        source->cancelled = true;
        if (!source->failedNotified && source->callback)
        { source->failedNotified = true; source->callback->fire(LLUUID::null); }
        if (source->finalCallback && !source->finalNotified)
        { source->finalNotified = true; source->finalCallback->fire(LLUUID::null); }
        source->callback = nullptr; source->receipt = nullptr; source->finalCallback = nullptr;
    }
}

void LLAppearanceMgr::cleanup()
{
    cleanupMutationSources();
    mStoppingItemWear = true;
    for (auto& source : mItemWearJobs)
    {
        if (source)
        {
            source->cancelled = true;
            if (auto* cb = dynamic_cast<LLUpdateAppearanceOnDestroy*>(source->callback.get())) cb->cancel();
            if (auto* cb = dynamic_cast<LLUpdateAppearanceAndEditWearableOnDestroy*>(source->callback.get())) cb->cancel();
            if (auto* cb = dynamic_cast<LLRequestServerAppearanceUpdateOnDestroy*>(source->callback.get())) cb->cancel();
        }
        source.reset();
    }
    mItemWearHead = mItemWearCount = 0;
    mStoppingItemWear = false;
    mIsInUpdateAppearanceFromCOF = false;
    mOutstandingAppearanceBakeRequest = false;
    mRerequestAppearanceBake = false;
    mAppearanceUpdateQueued = false;
    mAppearanceAdmissionPaused = false;
    mAppearanceAdmissionAllocationAttempts = 0;
    mCOFID.setNull();
    mWearAdmission.pending = false;
    mWearAdmission.copyCallback = nullptr;
    mWearAdmission.fetchCallback.clear();
}

// static
void LLAppearanceMgr::onIdle(void *)
{
    LLAppearanceMgr* mgr = LLAppearanceMgr::getInstance();
    LLWearableHoldingPattern::serviceRecoveries();
    mgr->serviceMutationSources();
    mgr->serviceItemWearAdmissions();
    gAgentWearables.serviceInventoryAdmissions();
    if (mgr->mWearAdmission.pending && !mgr->mWearAdmission.paused && mgr->mWearAdmission.timer.hasExpired())
        mgr->admitWearCategory();
    if (mgr->mRerequestAppearanceBake && !mgr->mAppearanceAdmissionPaused
        && mgr->mAppearanceAdmissionTimer.hasExpired())
    {
        mgr->admitAppearanceUpdate();
    }
}

void LLAppearanceMgr::requestServerAppearanceUpdate()
{
    // One current-model intent at this source, not one queued closure per call.
    mRerequestAppearanceBake = true;
    mAppearanceAdmissionPaused = false;
    mAppearanceAdmissionAllocationAttempts = 0;
    admitAppearanceUpdate();
}

void LLAppearanceMgr::admitAppearanceUpdate()
{
    if (mAppearanceUpdateQueued || mOutstandingAppearanceBakeRequest || !gAssetStorage
        || gAssetStorage->getNumPendingUploads() != 0) return;
    auto admission = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    mAppearanceUpdateQueued = true;
    try
    {
        LLCoprocedureManager::CoProcedure_t proc = boost::bind(&LLAppearanceMgr::serverAppearanceUpdateCoro, this, _1);
        admission = LLCoprocedureManager::instance().enqueueCoprocedure("AIS",
            "LLAppearanceMgr::serverAppearanceUpdateCoro", LLCoprocedureManager::WorkClass::Write, proc, 1024);
    }
    catch (const std::bad_alloc&) {}
    if (admission.accepted())
    {
        mRerequestAppearanceBake = false;
        mAppearanceAdmissionAllocationAttempts = 0;
        return;
    }
    mAppearanceUpdateQueued = false;
    mAppearanceAdmissionTimer.setTimerExpirySec(0.25f);
    if (admission.code() == LLAdmission::Code::Busy) return;
    if (admission.code() == LLAdmission::Code::AllocationDeferred
        && ++mAppearanceAdmissionAllocationAttempts < 3) return;
    // The desired state is still retained. A fresh source action can resume a
    // paused local admission; no uncertain HTTP outcome is resubmitted here.
    mAppearanceAdmissionPaused = true;
    inventory_operation_admitted(admission);
}

void LLAppearanceMgr::serverAppearanceUpdateCoro(LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t &httpAdapter)
{
    mAppearanceUpdateQueued = false;
    BoolSetter outstanding(mOutstandingAppearanceBakeRequest);
    if (!gAgent.getRegion())
    {
        LL_WARNS("Avatar") << "Region not set, cannot request server appearance update" << LL_ENDL;
        return;
    }
    if (gAgent.getRegion()->getCentralBakeVersion() == 0)
    {
        LL_WARNS("Avatar") << "Region does not support baking" << LL_ENDL;
        return;
    }

    std::string url = gAgent.getRegion()->getCapability("UpdateAvatarAppearance");
    if (url.empty())
    {
        LL_WARNS("Agent") << "Could not retrieve region capability \"UpdateAvatarAppearance\"" << LL_ENDL;
        return;
    }

    //----------------
    if (gAgentAvatarp->isEditingAppearance())
    {
        LL_WARNS("Avatar") << "Avatar editing appearance, not sending request." << LL_ENDL;
        // don't send out appearance updates if in appearance editing mode
        return;
    }

    llcoro::suspend();
    if (LLApp::isExiting())
    {
        return;
    }
    S32 retryCount(0);
    bool bRetry;
    do
    {
        // If we have already received an update for this or higher cof version,
        // put a warning in the log and cancel the request.
        S32 cofVersion = getCOFVersion();
        S32 lastRcv = gAgentAvatarp->mLastUpdateReceivedCOFVersion;
        S32 lastReq = gAgentAvatarp->mLastUpdateRequestCOFVersion;

        LL_INFOS("Avatar") << "Requesting COF version " << cofVersion <<
            " (Last Received:" << lastRcv << ")" <<
            " (Last Requested:" << lastReq << ")" << LL_ENDL;

        if (cofVersion == LLViewerInventoryCategory::VERSION_UNKNOWN)
        {
            LL_INFOS("AVatar") << "COF version is unknown... not requesting until COF version is known." << LL_ENDL;
            return;
        }
        else
        {
            if (cofVersion <= lastRcv)
            {
                LL_WARNS("Avatar") << "Have already received update for cof version " << lastRcv
                    << " but requesting for " << cofVersion << LL_ENDL;
                return;
            }
            if (lastReq >= cofVersion)
            {
                LL_WARNS("Avatar") << "Request already in flight for cof version " << lastReq
                    << " but requesting for " << cofVersion << LL_ENDL;
                return;
            }
        }

        // Actually send the request.
        LL_DEBUGS("Avatar") << "Will send request for cof_version " << cofVersion << LL_ENDL;

        bRetry = false;
        LLCore::HttpRequest::ptr_t httpRequest(new LLCore::HttpRequest());

        if (gSavedSettings.getBOOL("DebugForceAppearanceRequestFailure"))
        {
            cofVersion += 999;
            LL_WARNS("Avatar") << "Forcing version failure on COF Baking" << LL_ENDL;
        }

        LL_INFOS("Avatar") << "Requesting bake for COF version " << cofVersion << LL_ENDL;

        LLSD postData;
        if (gSavedSettings.getBOOL("DebugAvatarExperimentalServerAppearanceUpdate"))
        {
            postData = dumpCOF();
        }
        else
        {
            postData["cof_version"] = cofVersion;
        }

        gAgentAvatarp->mLastUpdateRequestCOFVersion = cofVersion;

        LLSD result = httpAdapter->postAndSuspend(httpRequest, url, postData);

        if (LLApp::isExiting())
        {
            return;
        }

        LLSD httpResults = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
        LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(httpResults);

        if (!status || !result["success"].asBoolean())
        {
            std::string message = (result.has("error")) ? result["error"].asString() : status.toString();
            LL_WARNS("Avatar") << "Appearance Failure. server responded with \"" << message << "\"" << LL_ENDL;

            // We may have requested a bake for a stale COF (especially if the inventory
            // is still updating.  If that is the case re send the request with the
            // corrected COF version.  (This may also be the case if the viewer is running
            // on multiple machines.
            if (result.has("expected"))
            {
                S32 expectedCofVersion = result["expected"].asInteger();
                LL_WARNS("Avatar") << "Server expected " << expectedCofVersion << " as COF version" << LL_ENDL;

                // Force an update texture request for ourself.  The message will return
                // through the UDP and be handled in LLVOAvatar::processAvatarAppearance
                // this should ensure that we receive a new canonical COF from the sim
                // host. Hopefully it will return before the timeout.
                LLAvatarPropertiesProcessor::getInstance()->sendAvatarTexturesRequest(gAgent.getID());

                bRetry = true;
                // Wait for a 1/2 second before trying again.  Just to keep from asking too quickly.
                if (++retryCount > BAKE_RETRY_MAX_COUNT)
                {
                    LL_WARNS("Avatar") << "Bake retry count exceeded!" << LL_ENDL;
                    break;
                }
                F32 timeout = pow(BAKE_RETRY_TIMEOUT, static_cast<float>(retryCount)) - 1.0f;

                LL_WARNS("Avatar") << "Bake retry #" << retryCount << " in " << timeout << " seconds." << LL_ENDL;

                llcoro::suspendUntilTimeout(timeout);
                if (LLApp::isExiting())
                {
                    return;
                }
                bRetry = true;
                continue;
            }
            else
            {
                LL_WARNS("Avatar") << "No retry attempted." << LL_ENDL;
                break;
            }
        }

        LL_DEBUGS("Avatar") << "succeeded" << LL_ENDL;
        if (gSavedSettings.getBOOL("DebugAvatarAppearanceMessage"))
        {
            dump_sequential_xml(gAgentAvatarp->getDebugName() + "_appearance_request_ok", result);
        }

    } while (bRetry);
}

/*static*/
void LLAppearanceMgr::debugAppearanceUpdateCOF(const LLSD& content)
{
    dump_sequential_xml(gAgentAvatarp->getDebugName() + "_appearance_request_error", content);

    LL_INFOS("Avatar") << "AIS COF, version received: " << content["expected"].asInteger()
        << " ================================= " << LL_ENDL;
    std::set<LLUUID> ais_items, local_items;
    const LLSD& cof_raw = content["cof_raw"];
    for (LLSD::array_const_iterator it = cof_raw.beginArray();
        it != cof_raw.endArray(); ++it)
    {
        const LLSD& item = *it;
        if (item["parent_id"].asUUID() == LLAppearanceMgr::instance().getCOF())
        {
            ais_items.insert(item["item_id"].asUUID());
            if (item["type"].asInteger() == 24) // link
            {
                LL_INFOS("Avatar") << "AIS Link: item_id: " << item["item_id"].asUUID()
                    << " linked_item_id: " << item["asset_id"].asUUID()
                    << " name: " << item["name"].asString()
                    << LL_ENDL;
            }
            else if (item["type"].asInteger() == 25) // folder link
            {
                LL_INFOS("Avatar") << "AIS Folder link: item_id: " << item["item_id"].asUUID()
                    << " linked_item_id: " << item["asset_id"].asUUID()
                    << " name: " << item["name"].asString()
                    << LL_ENDL;
            }
            else
            {
                LL_INFOS("Avatar") << "AIS Other: item_id: " << item["item_id"].asUUID()
                    << " linked_item_id: " << item["asset_id"].asUUID()
                    << " name: " << item["name"].asString()
                    << " type: " << item["type"].asInteger()
                    << LL_ENDL;
            }
        }
    }
    LL_INFOS("Avatar") << LL_ENDL;
    LL_INFOS("Avatar") << "Local COF, version requested: " << content["observed"].asInteger()
        << " ================================= " << LL_ENDL;
    LLInventoryModel::cat_array_t cat_array;
    LLInventoryModel::item_array_t item_array;
    gInventory.collectDescendents(LLAppearanceMgr::instance().getCOF(),
        cat_array, item_array, LLInventoryModel::EXCLUDE_TRASH);
    for (S32 i = 0; i < item_array.size(); i++)
    {
        const LLViewerInventoryItem* inv_item = item_array.at(i).get();
        local_items.insert(inv_item->getUUID());
        LL_INFOS("Avatar") << "LOCAL: item_id: " << inv_item->getUUID()
            << " linked_item_id: " << inv_item->getLinkedUUID()
            << " name: " << inv_item->getName()
            << " parent: " << inv_item->getParentUUID()
            << LL_ENDL;
    }
    LL_INFOS("Avatar") << " ================================= " << LL_ENDL;
    S32 local_only = 0, ais_only = 0;
    for (std::set<LLUUID>::iterator it = local_items.begin(); it != local_items.end(); ++it)
    {
        if (ais_items.find(*it) == ais_items.end())
        {
            LL_INFOS("Avatar") << "LOCAL ONLY: " << *it << LL_ENDL;
            local_only++;
        }
    }
    for (std::set<LLUUID>::iterator it = ais_items.begin(); it != ais_items.end(); ++it)
    {
        if (local_items.find(*it) == local_items.end())
        {
            LL_INFOS("Avatar") << "AIS ONLY: " << *it << LL_ENDL;
            ais_only++;
        }
    }
    if (local_only == 0 && ais_only == 0)
    {
        LL_INFOS("Avatar") << "COF contents identical, only version numbers differ (req "
            << content["observed"].asInteger()
            << " rcv " << content["expected"].asInteger()
            << ")" << LL_ENDL;
    }
}


std::string LLAppearanceMgr::getAppearanceServiceURL() const
{
    if (gSavedSettings.getString("DebugAvatarAppearanceServiceURLOverride").empty())
    {
        return mAppearanceServiceURL;
    }
    return gSavedSettings.getString("DebugAvatarAppearanceServiceURLOverride");
}

void show_created_outfit_ui(const LLUUID& folder_id, bool show_panel)
{
    if (!LLApp::isRunning())
    {
        LL_WARNS() << "called during shutdown, skipping" << LL_ENDL;
        return;
    }

    LL_DEBUGS("Avatar") << "called" << LL_ENDL;
    LLSD key;

    //EXT-7727. For new accounts inventory callback is created during login process
    // and may be processed after login process is finished
    if (show_panel)
    {
        LL_DEBUGS("Avatar") << "showing panel" << LL_ENDL;
        LLFloaterSidePanelContainer::showPanel("appearance", "panel_outfits_inventory", key);

    }
    LLOutfitsList *outfits_list =
        dynamic_cast<LLOutfitsList*>(LLFloaterSidePanelContainer::getPanel("appearance", "outfitslist_tab"));
    if (outfits_list)
    {
        outfits_list->setSelectedOutfitByUUID(folder_id);
    }

    LLAppearanceMgr::getInstance()->updateIsDirty();
    gAgentWearables.notifyLoadingFinished(); // New outfit is saved.
    LLAppearanceMgr::getInstance()->updatePanelOutfitName("");

}

void show_created_outfit(LLUUID& folder_id, bool show_panel = true)
{
    if (!LLAppearanceMgr::instanceExists()) return;
    LLPointer<LLInventoryCallback> callback = new LLAppearanceAfterMutation([folder_id, show_panel]
        { show_created_outfit_ui(folder_id, show_panel); }, false);
    LLAppearanceMgr::instance().createBaseOutfitLink(folder_id, callback);
}

void LLAppearanceMgr::onOutfitFolderCreated(const LLUUID& folder_id, bool show_panel)
{
    LLPointer<LLInventoryCallback> cb =
        new LLAppearanceAfterMutation([folder_id, show_panel]
        { if (LLAppearanceMgr::instanceExists()) LLAppearanceMgr::instance().onOutfitFolderCreatedAndClothingOrdered(folder_id, show_panel); });
    updateClothingOrderingInfo(LLUUID::null, cb);
}

void LLAppearanceMgr::onOutfitFolderCreatedAndClothingOrdered(const LLUUID& folder_id, bool show_panel)
{
    LLPointer<LLInventoryCallback> cb =
        new LLAppearanceAfterMutation(boost::bind(show_created_outfit,folder_id,show_panel));
    bool copy_folder_links = false;
    slamCategoryLinks(getCOF(), folder_id, copy_folder_links, cb);
}

void LLAppearanceMgr::makeNewOutfitLinks(const std::string& name, bool show_panel, const LLUUID& folder_id) try
{
    if (!isAgentAvatarValid()) return;
    if (name.size() > DB_INV_ITEM_NAME_STR_LEN)
    { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    auto source = std::make_shared<MutationSource>();
    source->outfitCreated = true; source->showPanel = show_panel;
    source->rows.emplace_back(MutationSource::Kind::Category, LLUUID::null);
    auto& row = source->rows.back(); row.notify = false; row.name = name; row.folderType = LLFolderType::FT_OUTFIT;
    row.destination = LLOutfitListBase::isTreeFolder(folder_id) ? folder_id : gInventory.findCategoryUUIDForType(LLFolderType::FT_MY_OUTFITS);
    const auto status = admitMutationSource(source, LLPointer<LLInventoryCallback>());
    if (!status.accepted()) inventory_operation_admitted(status);
    else gAgentWearables.notifyLoadingStarted();
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); }

void LLAppearanceMgr::wearBaseOutfit()
{
    const LLUUID& base_outfit_id = getBaseOutfitUUID();
    if (base_outfit_id.isNull()) return;

    updateCOF(base_outfit_id);
}

//void LLAppearanceMgr::removeItemsFromAvatar(const uuid_vec_t& ids_to_remove, nullary_func_t post_update_func)
// [SL:KB] - Patch: Appearance-Misc | Checked: 2015-05-05 (Catznip-3.7)
void LLAppearanceMgr::removeItemsFromAvatar(const uuid_vec_t& ids_to_remove, nullary_func_t post_update_func, LLPointer<LLInventoryCallback> cb /*= NULL*/, bool immediate_delete /*= false*/)
// [/SL:KB]
{
    LL_DEBUGS("UIUsage") << "removeItemsFromAvatar" << LL_ENDL;
    LLUIUsage::instance().logCommand("Avatar.RemoveItem");

    if (ids_to_remove.empty())
    {
        LL_WARNS() << "called with empty list, nothing to do" << LL_ENDL;
        return;
    }
// [RLVa:KB] - Checked: 2013-02-12 (RLVa-1.4.8)
//  LLPointer<LLInventoryCallback> cb = NULL;
    for (uuid_vec_t::const_iterator it = ids_to_remove.begin(); it != ids_to_remove.end(); ++it)
    {
        const LLUUID& id_to_remove = *it;
        const LLUUID& linked_item_id = gInventory.getLinkedItemID(id_to_remove);

        if ( (rlv_handler_t::isEnabled()) && (!rlvPredCanRemoveItem(linked_item_id)) )
        {
            continue;
        }

        LLViewerInventoryItem *item = gInventory.getItem(linked_item_id);
        if (item && item->getType() == LLAssetType::AT_OBJECT)
        {
            LL_DEBUGS("Avatar") << "ATT removing attachment " << item->getName() << " id " << item->getUUID() << LL_ENDL;
            // Slipstream: an explicit Take Off of the #Slipstream Helper (it stays on while
            // Pose Studio needs it; the outfit update tells the user why).
            if (SLBridge::instanceExists())
                SLBridge::instance().noteExplicitRemoval(linked_item_id);
        }
        if (item && item->getType() == LLAssetType::AT_BODYPART)
        {
            continue;
        }

        if (!cb)
            cb = new LLUpdateAppearanceOnDestroy(true, true, post_update_func);
        removeCOFItemLinks(linked_item_id, cb, immediate_delete);
// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-3.7
        LLAttachmentsMgr::instance().clearPendingAttachmentLink(linked_item_id);
// [/SL:KB]
        addDoomedTempAttachment(linked_item_id);
    }
// [/RLVa:KB]
////    LLPointer<LLInventoryCallback> cb = new LLUpdateAppearanceOnDestroy;
//// [SL:KB] - Patch: Appearance-Misc | Checked: 2015-05-05 (Catznip-3.7)
//  if (!cb)
//  {
//      cb = new LLUpdateAppearanceOnDestroy;
//  }
//// [/SL:KB]
//  for (uuid_vec_t::const_iterator it = ids_to_remove.begin(); it != ids_to_remove.end(); ++it)
//  {
//      const LLUUID& id_to_remove = *it;
//      const LLUUID& linked_item_id = gInventory.getLinkedItemID(id_to_remove);
//// [SL:KB] - Patch: Appearance-Misc | Checked: 2015-05-05 (Catznip-3.7)
//      removeCOFItemLinks(linked_item_id, cb, immediate_delete);
//// [/SL:KB]
////        removeCOFItemLinks(linked_item_id, cb);
//      addDoomedTempAttachment(linked_item_id);
//  }
}

//void LLAppearanceMgr::removeItemFromAvatar(const LLUUID& id_to_remove, nullary_func_t post_update_func)
// [SL:KB] - Patch: Appearance-Misc | Checked: 2015-05-05 (Catznip-3.7)
void LLAppearanceMgr::removeItemFromAvatar(const LLUUID& id_to_remove, nullary_func_t post_update_func, LLPointer<LLInventoryCallback> cb /*= NULL*/, bool immediate_delete /*= false*/)
// [/SL:KB]
{
    uuid_vec_t ids_to_remove;
    ids_to_remove.push_back(id_to_remove);
// [SL:KB] - Patch: Appearance-Misc | Checked: 2015-05-05 (Catznip-3.7)
    removeItemsFromAvatar(ids_to_remove, post_update_func, cb, immediate_delete);
// [/SL:KB]
//  removeItemsFromAvatar(ids_to_remove, post_update_func);
}


// Adds the given item ID to mDoomedTempAttachmentIDs iff it's a temp attachment
void LLAppearanceMgr::addDoomedTempAttachment(const LLUUID& id_to_remove)
{
    LLViewerObject * attachmentp = gAgentAvatarp->findAttachmentByID(id_to_remove);
    if (attachmentp &&
        attachmentp->isTempAttachment())
    {   // If this is a temp attachment and we want to remove it, record the ID
        // so it will be deleted when attachments are synced up with COF
        mDoomedTempAttachmentIDs.insert(id_to_remove);
        //LL_INFOS() << "Will remove temp attachment id " << id_to_remove << LL_ENDL;
    }
}

// Find AND REMOVES the given UUID from mDoomedTempAttachmentIDs
bool LLAppearanceMgr::shouldRemoveTempAttachment(const LLUUID& item_id)
{
    doomed_temp_attachments_t::iterator iter = mDoomedTempAttachmentIDs.find(item_id);
    if (iter != mDoomedTempAttachmentIDs.end())
    {
        mDoomedTempAttachmentIDs.erase(iter);
        return true;
    }
    return false;
}


// #656: see LLAppearanceMgr::moveWearable().
static void repair_cof_link_owner(LLViewerInventoryItem* link)
{
    if (!link || !link->getIsLinkType() || link->getPermissions().getOwner().notNull())
    {
        return;
    }
    LL_INFOS("Avatar") << "Restoring owner of a COF link before admitted update" << LL_ENDL;
    LLPermissions default_perms;
    default_perms.init(gAgent.getID(), gAgent.getID(), LLUUID::null, LLUUID::null);
    default_perms.initMasks(PERM_NONE, PERM_NONE, PERM_NONE, PERM_NONE, PERM_NONE);
    link->setPermissions(default_perms);
}

bool LLAppearanceMgr::moveWearable(LLViewerInventoryItem* item, bool closer_to_body)
try
{
    if (!item || !item->isWearableType()) return false;
    if (item->getType() != LLAssetType::AT_CLOTHING) return false;
    if (!gInventory.isObjectDescendentOf(item->getUUID(), getCOF())) return false;

    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    LLFindWearablesOfType filter_wearables_of_type(item->getWearableType());
    gInventory.collectDescendentsIf(getCOF(), cats, items, true, filter_wearables_of_type);
    if (items.empty()) return false;

    // We assume that the items have valid descriptions.
    std::sort(items.begin(), items.end(), WearablesOrderComparator(item->getWearableType()));

    if (closer_to_body && items.front() == item) return false;
    if (!closer_to_body && items.back() == item) return false;

    LLInventoryModel::item_array_t::iterator it = std::find(items.begin(), items.end(), item);
    if (items.end() == it) return false;


    closer_to_body ? --it : ++it;
    const LLViewerInventoryItem* swap_item = *it;
    if (!swap_item) return false;
    auto source = std::make_shared<MutationSource>();
    source->move = true; source->closer = closer_to_body;
    source->rows.emplace_back(MutationSource::Kind::UpdateServer, item->getUUID());
    source->rows.emplace_back(MutationSource::Kind::UpdateServer, swap_item->getUUID());
    source->rows[0].snapshot = new LLViewerInventoryItem(item);
    source->rows[1].snapshot = new LLViewerInventoryItem(swap_item);
    source->rows[0].snapshot->setDescription(swap_item->getActualDescription());
    source->rows[1].snapshot->setDescription(item->getActualDescription());
    for (auto& row : source->rows) { repair_cof_link_owner(row.snapshot); row.snapshot->setComplete(true); }
    const auto status = admitMutationSource(source, LLPointer<LLInventoryCallback>());
    if (!status.accepted()) inventory_operation_admitted(status);
    return status.accepted();
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(mutationAdmissionResult(LLAdmission::refused(LLAdmission::Code::AllocationDeferred))); return false; }

//static
void LLAppearanceMgr::sortItemsByActualDescription(LLInventoryModel::item_array_t& items)
{
    if (items.size() < 2) return;

    std::sort(items.begin(), items.end(), sort_by_actual_description);
}

//#define DUMP_CAT_VERBOSE

void LLAppearanceMgr::dumpCat(const LLUUID& cat_id, const std::string& msg)
{
    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    gInventory.collectDescendents(cat_id, cats, items, LLInventoryModel::EXCLUDE_TRASH);

#ifdef DUMP_CAT_VERBOSE
    LL_INFOS() << LL_ENDL;
    LL_INFOS() << str << LL_ENDL;
    S32 hitcount = 0;
    for(S32 i=0; i<items.size(); i++)
    {
        LLViewerInventoryItem *item = items.get(i);
        if (item)
            hitcount++;
        LL_INFOS() << i <<" "<< item->getName() <<LL_ENDL;
    }
#endif
    LL_INFOS() << msg << " count " << items.size() << LL_ENDL;
}

void LLAppearanceMgr::dumpItemArray(const LLInventoryModel::item_array_t& items,
                                    const std::string& msg)
{
    for (S32 i=0; i<items.size(); i++)
    {
        LLViewerInventoryItem *item = items.at(i);
        LLViewerInventoryItem *linked_item = item ? item->getLinkedItem() : NULL;
        LLUUID asset_id;
        if (linked_item)
        {
            asset_id = linked_item->getAssetUUID();
        }
        LL_DEBUGS("Avatar") << self_av_string() << msg << " " << i <<" " << (item ? item->getName() : "(nullitem)") << " " << asset_id.asString() << LL_ENDL;
    }
}

bool LLAppearanceMgr::mActive = true;

LLAppearanceMgr::LLAppearanceMgr():
    mAttachmentInvLinkEnabled(false),
    mOutfitIsDirty(false),
    mOutfitLocked(false),
    mInFlightTimer(),
    mIsInUpdateAppearanceFromCOF(false),
    mOutstandingAppearanceBakeRequest(false),
    mRerequestAppearanceBake(false)
{
    LLOutfitObserver& outfit_observer = LLOutfitObserver::instance();
    // unlock outfit on save operation completed
    outfit_observer.addCOFSavedCallback(boost::bind(
            &LLAppearanceMgr::setOutfitLocked, this, false));

    mUnlockOutfitTimer.reset(new LLOutfitUnLockTimer((F32)gSavedSettings.getS32(
            "OutfitOperationsTimeout")));

    gIdleCallbacks.addFunction(&LLAttachmentsMgr::onIdle, NULL);
    gIdleCallbacks.addFunction(&LLAppearanceMgr::onIdle, NULL); //sheduling appearance update requests
}

LLAppearanceMgr::~LLAppearanceMgr()
{
    mActive = false;
    cleanup();
}

void LLAppearanceMgr::setAttachmentInvLinkEnable(bool val)
{
    LL_DEBUGS("Avatar") << "setAttachmentInvLinkEnable => " << (int) val << LL_ENDL;
    mAttachmentInvLinkEnabled = val;
}
boost::signals2::connection LLAppearanceMgr::setAttachmentsChangedCallback(attachments_changed_callback_t cb)
{
    return mAttachmentsChangeSignal.connect(cb);
}

void dumpAttachmentSet(const std::set<LLUUID>& atts, const std::string& msg)
{
       LL_INFOS() << msg << LL_ENDL;
       for (std::set<LLUUID>::const_iterator it = atts.begin();
               it != atts.end();
               ++it)
       {
               LLUUID item_id = *it;
               LLViewerInventoryItem *item = gInventory.getItem(item_id);
               if (item)
                       LL_INFOS() << "atts " << item->getName() << LL_ENDL;
               else
                       LL_INFOS() << "atts " << "UNKNOWN[" << item_id.asString() << "]" << LL_ENDL;
       }
       LL_INFOS() << LL_ENDL;
}

void LLAppearanceMgr::registerAttachment(const LLUUID& item_id)
{
    LLViewerInventoryItem *item = gInventory.getItem(item_id);
    LL_DEBUGS("Avatar") << "ATT registering attachment "
                        << (item ? item->getName() : "UNKNOWN") << " " << item_id << LL_ENDL;
    gInventory.addChangedMask(LLInventoryObserver::LABEL, item_id);

    LLAttachmentsMgr::instance().onAttachmentArrived(item_id);

    mAttachmentsChangeSignal();
}

void LLAppearanceMgr::unregisterAttachment(const LLUUID& item_id)
{
    LLViewerInventoryItem *item = gInventory.getItem(item_id);
    LL_DEBUGS("Avatar") << "ATT unregistering attachment "
                        << (item ? item->getName() : "UNKNOWN") << " " << item_id << LL_ENDL;
    gInventory.addChangedMask(LLInventoryObserver::LABEL, item_id);

    LLAttachmentsMgr::instance().onDetachCompleted(item_id);
    if (mAttachmentInvLinkEnabled && isLinkedInCOF(item_id))
    {
        LL_DEBUGS("Avatar") << "ATT removing COF link for attachment "
                            << (item ? item->getName() : "UNKNOWN") << " " << item_id << LL_ENDL;
        LLAppearanceMgr::removeCOFItemLinks(item_id);
    }
    else
    {
        //LL_INFOS() << "no link changes, inv link not enabled" << LL_ENDL;
    }

    mAttachmentsChangeSignal();
}

bool LLAppearanceMgr::getIsInCOF(const LLUUID& obj_id) const
{
    const LLUUID& cof = getCOF();
    if (obj_id == cof)
        return true;
    const LLInventoryObject* obj = gInventory.getObject(obj_id);
    if (obj && obj->getParentUUID() == cof)
        return true;
    return false;
}

bool LLAppearanceMgr::getIsInCOF(const LLInventoryObject* obj) const
{
    const LLUUID& cof = getCOF();
    if (obj->getUUID() == cof)
        return true;
    if (obj && obj->getParentUUID() == cof)
        return true;
    return false;
}

bool LLAppearanceMgr::getIsProtectedCOFItem(const LLUUID& obj_id) const
{
    if (!getIsInCOF(obj_id)) return false;

    // If a non-link somehow ended up in COF, allow deletion.
    const LLInventoryObject *obj = gInventory.getObject(obj_id);
    if (obj && !obj->getIsLinkType())
    {
        return false;
    }

    // For now, don't allow direct deletion from the COF.  Instead, force users
    // to choose "Detach" or "Take Off".
    return true;
}

bool LLAppearanceMgr::getIsProtectedCOFItem(const LLInventoryObject* obj) const
{
    if (!getIsInCOF(obj)) return false;

    // If a non-link somehow ended up in COF, allow deletion.
    if (obj && !obj->getIsLinkType())
    {
        return false;
    }

    // For now, don't allow direct deletion from the COF.  Instead, force users
    // to choose "Detach" or "Take Off".
    return true;
}

class CallAfterCategoryFetchStage2: public LLInventoryFetchItemsObserver
{
public:
    CallAfterCategoryFetchStage2(const uuid_vec_t& ids,
                                 nullary_func_t callable) :
        LLInventoryFetchItemsObserver(ids),
        mCallable(callable)
    {
    }
    ~CallAfterCategoryFetchStage2()
    {
    }
    virtual void done()
    {
        LL_INFOS() << this << " done with incomplete " << mIncomplete.size()
                << " complete " << mComplete.size() <<  " calling callable" << LL_ENDL;

        gInventory.removeObserver(this);
        doOnIdleOneTime(mCallable);
        delete this;
    }
protected:
    nullary_func_t mCallable;
};

class CallAfterCategoryFetchStage1: public LLInventoryFetchDescendentsObserver
{
public:
    CallAfterCategoryFetchStage1(const LLUUID& cat_id, nullary_func_t callable) :
        LLInventoryFetchDescendentsObserver(cat_id),
        mCallable(callable)
    {
    }
    ~CallAfterCategoryFetchStage1()
    {
    }
    /*virtual*/ void startFetch()
    {
        bool ais3 = AISAPI::isAvailable();
        for (uuid_vec_t::const_iterator it = mIDs.begin(); it != mIDs.end(); ++it)
        {
            LLViewerInventoryCategory* cat = gInventory.getCategory(*it);
            if (!cat) continue;
            if (cat->getVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN)
            {
                // CHECK IT: isCategoryComplete() checks both version and descendant count but
                // fetch() only works for Unknown version and doesn't care about descentants,
                // as result fetch won't start and folder will potentially get stuck as
                // incomplete in observer.
                // Likely either both should use only version or both should check descendants.
                cat->fetch();       //blindly fetch it without seeing if anything else is fetching it.
                mIncomplete.push_back(*it); //Add to list of things being downloaded for this observer.
            }
            else if (!isCategoryComplete(cat))
            {
                LL_DEBUGS("Inventory") << "Categoty " << *it << " incomplete despite having version" << LL_ENDL;
                LLInventoryModelBackgroundFetch::instance().scheduleFolderFetch(*it, true);
                mIncomplete.push_back(*it);
            }
            else if (ais3)
            {
                LLInventoryModel::cat_array_t* cats;
                LLInventoryModel::item_array_t* items;
                gInventory.getDirectDescendentsOf(cat->getUUID(), cats, items);

                if (items)
                {
                    S32 complete_count = 0;
                    S32 incomplete_count = 0;
                    for (LLInventoryModel::item_array_t::const_iterator it = items->begin(); it < items->end(); ++it)
                    {
                        if (!(*it)->isFinished())
                        {
                            incomplete_count++;
                        }
                        else
                        {
                            complete_count++;
                        }
                    }
                    // AIS can fetch couple items, but if there
                    // is more than a dozen it will be very slow
                    // it's faster to get whole folder in such case
                    if (incomplete_count > LLInventoryFetchItemsObserver::MAX_INDIVIDUAL_ITEM_REQUESTS
                        || (incomplete_count > 1 && complete_count == 0))
                    {
                        LLInventoryModelBackgroundFetch::instance().scheduleFolderFetch(*it, true);
                        mIncomplete.push_back(*it);
                    }
                    else
                    {
                        // let stage2 handle incomplete ones
                        mComplete.push_back(*it);
                    }
                }
                // else should have been handled by isCategoryComplete
            }
            else
            {
                mComplete.push_back(*it);
            }
        }
    }
    virtual void done()
    {
        if (mComplete.size() <= 0)
        {
            // Ex: timeout
            LL_WARNS() << "Failed to load data. Removing observer " << LL_ENDL;
            gInventory.removeObserver(this);
            doOnIdleOneTime(mCallable);

            delete this;
            return;
        }

        // What we do here is get the complete information on the
        // items in the requested category, and set up an observer
        // that will wait for that to happen.
        LLInventoryModel::cat_array_t* cats;
        LLInventoryModel::item_array_t* items;
        gInventory.getDirectDescendentsOf(mComplete.front(), cats, items);

        auto count = items->size();
        if(!count)
        {
            LL_WARNS() << "Nothing fetched in category " << mComplete.front()
                    << LL_ENDL;
            gInventory.removeObserver(this);
            doOnIdleOneTime(mCallable);

            delete this;
            return;
        }

        LLViewerInventoryCategory* cat = gInventory.getCategory(mComplete.front());
        S32 version = cat ? cat->getVersion() : -2;
        LL_INFOS() << "stage1, category " << mComplete.front() << " got " << count << " items, version " << version << " passing to stage2 " << LL_ENDL;
        uuid_vec_t ids;
        for(size_t i = 0; i < count; ++i)
        {
            ids.push_back(items->at(i)->getUUID());
        }

        gInventory.removeObserver(this);

        // do the fetch
        CallAfterCategoryFetchStage2 *stage2 = new CallAfterCategoryFetchStage2(ids, mCallable);
        stage2->startFetch();
        if(stage2->isFinished())
        {
            // everything is already here - call done.
            stage2->done();
        }
        else
        {
            // it's all on it's way - add an observer, and the inventory
            // will call done for us when everything is here.
            gInventory.addObserver(stage2);
        }
        delete this;
    }
protected:
    nullary_func_t mCallable;
};

// Reads, not writes: the 1.5 path (the COF and the items its links point to, then the
// callback). Routing the login COF read through a mutation source left the outfit
// unloaded ("Your clothing is still downloading"). A refused background read falls back
// to waiting on the folder, so the callback still runs once the COF is complete.
void callAfterCOFFetch(nullary_func_t callback, size_t /*callbackBytes*/)
{
    const LLUUID cof = LLAppearanceMgr::instance().getCOF();
    if (AISAPI::isAvailable())
    {
        const auto status = LLInventoryModelBackgroundFetch::instance().fetchCOF(callback);
        if (status.accepted())
        {
            LL_INFOS("Avatar") << "COF read started (AIS)" << LL_ENDL;
            return;
        }
        LL_WARNS("Avatar") << "COF read not admitted by the background fetch (code " << int(status.code())
                           << "); waiting on the folder instead" << LL_ENDL;
    }
    else
    {
        LL_INFOS("Avatar") << "AIS API v3 not available, using callAfterCategoryFetch" << LL_ENDL;
        if (auto* cat = gInventory.getCategory(cof))
            cat->setFetching(LLViewerInventoryCategory::FETCH_NONE);   // startup marked it FETCH_RECURSIVE
    }
    callAfterCategoryFetch(cof, callback);
}

void callAfterCategoryFetch(const LLUUID& cat_id, nullary_func_t cb)
{
    CallAfterCategoryFetchStage1* stage1 = new CallAfterCategoryFetchStage1(cat_id, cb);
    stage1->startFetch();
    if (stage1->isFinished())
    {
        stage1->done();
    }
    else
    {
        gInventory.addObserver(stage1);
    }
}

void callAfterCategoryLinksFetch(const LLUUID& category, nullary_func_t callback, size_t /*callbackBytes*/)
{
    if (AISAPI::isAvailable())
    {
        const auto status = LLInventoryModelBackgroundFetch::instance().fetchFolderAndLinks(category, callback);
        if (status.accepted()) return;
        LL_WARNS("Avatar") << "Folder-and-links read not admitted (code " << int(status.code())
                           << "); waiting on the folder instead" << LL_ENDL;
    }
    callAfterCategoryFetch(category, callback);
}

void add_wearable_type_counts(const uuid_vec_t& ids,
                              S32& clothing_count,
                              S32& bodypart_count,
                              S32& object_count,
                              S32& other_count)
{
    for (uuid_vec_t::const_iterator it = ids.begin(); it != ids.end(); ++it)
    {
        const LLUUID& item_id_to_wear = *it;
        LLViewerInventoryItem* item_to_wear = gInventory.getItem(item_id_to_wear);
        if (item_to_wear)
        {
            if (item_to_wear->getType() == LLAssetType::AT_CLOTHING)
            {
                clothing_count++;
            }
            else if (item_to_wear->getType() == LLAssetType::AT_BODYPART)
            {
                bodypart_count++;
            }
            else if (item_to_wear->getType() == LLAssetType::AT_OBJECT)
            {
                object_count++;
            }
            else
            {
                other_count++;
            }
        }
        else
        {
            other_count++;
        }
    }
}

void wear_multiple(const uuid_vec_t& ids, bool replace)
{
    S32 clothing_count = 0;
    S32 bodypart_count = 0;
    S32 object_count = 0;
    S32 other_count = 0;
    add_wearable_type_counts(ids, clothing_count, bodypart_count, object_count, other_count);

    LLPointer<LLInventoryCallback> cb = NULL;
    if (clothing_count > 0 || bodypart_count > 0)
    {
        cb = new LLUpdateAppearanceOnDestroy;
    }
    LLAppearanceMgr::instance().wearItemsOnAvatar(ids, true, replace, cb);
}

bool wear_category(const LLSD& query_map, bool append)
{
    LLUUID folder_uuid;

    if (query_map.has("folder_name"))
    {
        std::string outfit_folder_name = query_map["folder_name"];
        folder_uuid = findDescendentCategoryIDByName(gInventory.getLibraryRootFolderID(), outfit_folder_name);
        if (folder_uuid.isNull())
            LL_WARNS() << "Couldn't find " << std::quoted(outfit_folder_name) << " in the Library" << LL_ENDL;
    }
    if (folder_uuid.isNull() && query_map.has("folder_id"))
    {
        folder_uuid = query_map["folder_id"].asUUID();
    }

    if (folder_uuid.notNull())
    {
        if (LLViewerInventoryCategory* cat = gInventory.getCategory(folder_uuid))
        {
            if (gInventory.isObjectDescendentOf(folder_uuid, gInventory.getRootFolderID()))
            {
                LLPointer<LLInventoryCategory> new_category = new LLInventoryCategory(folder_uuid, LLUUID::null, LLFolderType::FT_CLOTHING, "Quick Appearance");
                LLAppearanceMgr::getInstance()->wearInventoryCategory(new_category, true, append);
            }
            else
            {
                LLAppearanceMgr::getInstance()->wearInventoryCategory(cat, true, append);
            }
            return true;
        }
        else
        {
            LL_WARNS() << "Couldn't find folder id" << folder_uuid << " in Inventory" << LL_ENDL;
        }
    }

    return false;
}

bool LLAppearanceMgr::wearOutfit(const LLSD& query_map, bool append)
{
    return wear_category(query_map, append);
}

class LLWearFolderHandler : public LLCommandHandler
{
public:
    // not allowed from outside the app
    LLWearFolderHandler() : LLCommandHandler("wear_folder", UNTRUSTED_BLOCK) {}

    bool handle(const LLSD& tokens,
                const LLSD& query_map,
                const std::string& grid,
                LLMediaCtrl* web)
    {
        if (wear_category(query_map, false))
        {
            // Assume this is coming from the predefined avatars web floater
            LLUIUsage::instance().logCommand("Avatar.WearPredefinedAppearance");

            // *TODOw: This may not be necessary if initial outfit is chosen already -- josh
            gAgent.setOutfitChosen(true);
        }

        // release avatar picker keyboard focus
        gFocusMgr.setKeyboardFocus( NULL );

        return true;
    }
};

class LLAddFolderHandler : public LLCommandHandler
{
public:
    // not allowed from outside the app
    LLAddFolderHandler() : LLCommandHandler("add_folder", UNTRUSTED_BLOCK) {}

    bool handle(const LLSD& tokens, const LLSD& query_map, const std::string& grid, LLMediaCtrl* web)
    {
        wear_category(query_map, true);

        return true;
    }
};

class LLRemoveFolderHandler : public LLCommandHandler
{
public:
    LLRemoveFolderHandler() : LLCommandHandler("remove_folder", UNTRUSTED_BLOCK) {}

    bool handle(const LLSD& tokens, const LLSD& query_map, const std::string& grid, LLMediaCtrl* web)
    {
        if (query_map.has("folder_id"))
        {
            LLUUID folder_id = query_map["folder_id"].asUUID();
            if (folder_id.notNull())
            {
                if (LLViewerInventoryCategory* cat = gInventory.getCategory(folder_id))
                {
                    LLAppearanceMgr::instance().takeOffOutfit(cat->getLinkedUUID());
                }
                else
                {
                    LL_WARNS() << "Couldn't find folder id" << folder_id << " in Inventory" << LL_ENDL;
                }
            }
        }
        return true;
    }
};

LLWearFolderHandler gWearFolderHandler;
LLAddFolderHandler gAddFolderHandler;
LLRemoveFolderHandler gRemoveFolderHandler;
