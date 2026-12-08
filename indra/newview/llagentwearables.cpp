/**
 * @file llagentwearables.cpp
 * @brief LLAgentWearables class implementation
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
#include "llappviewer.h" // gDisconnected
#include "llagentwearables.h"

#include "llattachmentsmgr.h"
#include "llaccordionctrltab.h"
#include "llagent.h"
#include "llagentcamera.h"
#include "llappearancemgr.h"
#include "llcallbacklist.h"
#include "llfloatersidepanelcontainer.h"
#include "llgesturemgr.h"
#include "llinventorybridge.h"
#include "llinventoryfunctions.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llinventoryobserver.h"
#include "llinventorypanel.h"
#include "lllocaltextureobject.h"
#include "llnotificationsutil.h"
#include "lloutfitobserver.h"
#include "llsidepanelappearance.h"
#include "lltexlayer.h"
#include "lltooldraganddrop.h"
#include "llviewerregion.h"
#include "llvoavatarself.h"
#include "llviewerwearable.h"
#include "llwearablelist.h"
#include "llfloaterperms.h"
// [RLVa:KB] - Checked: 2011-05-22 (RLVa-1.3.1)
#include "rlvhandler.h"
#include "rlvlocks.h"
#include "slbridge.h"
// [/RLVa:KB]

LLAgentWearables gAgentWearables;

bool LLAgentWearables::mInitialWearablesUpdateReceived = false;
// [SL:KB] - Patch: Appearance-InitialWearablesLoadedCallback | Checked: 2010-08-14 (Catznip-2.1)
bool LLAgentWearables::mInitialWearablesLoaded = false;
// [/SL:KB]
// [RLVa:KB] - Checked: 2011-05-22 (RLVa-1.3.1)
bool LLAgentWearables::mInitialAttachmentsRequested = false;
// [/RLVa:KB]

using namespace LLAvatarAppearanceDefines;

///////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////

// HACK: For EXT-3923: Pants item shows in inventory with skin icon and messes with "current look"
// Some db items are corrupted, have inventory flags = 0, implying wearable type = shape, even though
// wearable type stored in asset is some other value.
// Calling this function whenever a wearable is added to increase visibility if this problem
// turns up in other inventories.
void checkWearableAgainstInventory(LLViewerWearable *wearable)
{
    if (wearable->getItemID().isNull())
        return;

    // Check for wearable type consistent with inventory item wearable type.
    LLViewerInventoryItem *item = gInventory.getItem(wearable->getItemID());
    if (item)
    {
        if (!item->isWearableType())
        {
            LL_WARNS() << "wearable associated with non-wearable item" << LL_ENDL;
        }
        if (item->getWearableType() != wearable->getType())
        {
            LL_WARNS() << "type mismatch: wearable " << wearable->getName()
                    << " has type " << wearable->getType()
                    << " but inventory item " << item->getName()
                    << " has type "  << item->getWearableType() << LL_ENDL;
        }
    }
    else
    {
        LL_WARNS() << "wearable inventory item not found" << wearable->getName()
                << " itemID " << wearable->getItemID().asString() << LL_ENDL;
    }
}

void LLAgentWearables::dump()
{
    LL_INFOS() << "LLAgentWearablesDump" << LL_ENDL;
    for (S32 i = 0; i < LLWearableType::WT_COUNT; i++)
    {
        U32 count = getWearableCount((LLWearableType::EType)i);
        LL_INFOS() << "Type: " << i << " count " << count << LL_ENDL;
        for (U32 j=0; j<count; j++)
        {
            LLViewerWearable* wearable = getViewerWearable((LLWearableType::EType)i,j);
            if (wearable == NULL)
            {
                LL_INFOS() << "    " << j << " NULL wearable" << LL_ENDL;
            }
            LL_INFOS() << "    " << j << " Name " << wearable->getName()
                    << " description " << wearable->getDescription() << LL_ENDL;

        }
    }
}

struct LLAgentDumper
{
    LLAgentDumper(std::string name):
        mName(name)
    {
        LL_INFOS() << LL_ENDL;
        LL_INFOS() << "LLAgentDumper " << mName << LL_ENDL;
        gAgentWearables.dump();
    }

    ~LLAgentDumper()
    {
        LL_INFOS() << LL_ENDL;
        LL_INFOS() << "~LLAgentDumper " << mName << LL_ENDL;
        gAgentWearables.dump();
    }

    std::string mName;
};

// The source owns callback graphs and immutable intent. Native queues only see
// fixed-size weak receipts, so their capacity cannot hide an owning graph.
struct LLAgentWearables::InventoryBudget
{
    size_t count = 0, bytes = 0;
};
struct LLAgentWearables::InventorySource
{
    struct Lease
    {
        std::shared_ptr<InventoryBudget> budget;
        size_t bytes = 0;
        ~Lease() { if (budget) { budget->bytes -= bytes; --budget->count; } }
    } lease; // released LAST, including callback destructor/reentry
    enum class Stage { Prepare, Submit, Wait, Update, UpdateWait, Publish, Link, LinkWait, Remove, RemoveWait, Finish, Done };
    struct Receipt : LLInventoryCallback
    {
        std::weak_ptr<InventorySource> owner;
        Stage expected;
        size_t cursor;
        bool fired = false;
        Receipt(const std::shared_ptr<InventorySource>& source, Stage stage)
            : owner(source), expected(stage), cursor(source->cursor) {}
        void fire(const LLUUID& id) override
        {
            if (fired) return;
            fired = true;
            const auto source = owner.lock();
            if (!source || source->cancelled || source->stage != expected || source->cursor != cursor) return;
            if (id.isNull()) { source->uncertain = source->notice = true; source->paused = true; return; }
            if (expected == Stage::Wait) { source->confirmed = id; source->stage = Stage::Update; }
            else if (expected == Stage::UpdateWait) source->stage = Stage::Publish;
            else if (expected == Stage::LinkWait) source->stage = Stage::Remove;
            else if (expected == Stage::RemoveWait) { ++source->cursor; source->stage = Stage::Remove; }
            source->timer.setTimerExpirySec(0.f);
        }
    };
    LLUUID id, oldItem, oldAsset, owner, parent, confirmed, prompt;
    LLWearableType::EType type = LLWearableType::WT_INVALID;
    U32 index = 0;
    bool saveAs = false, save = false, standard = false, recovery = false, wear = false, cancelled = false, paused = false;
    bool uncertain = false, notice = false, updated = false, installed = false, reverted = false, savedNotified = false;
    unsigned allocationAttempts = 0;
    Stage stage = Stage::Prepare;
    size_t cursor = 0;
    std::string name, description;
    uuid_vec_t oldLinks;
    std::function<void(const LLUUID&)> created;
    std::function<void(const LLUUID&, LLViewerWearable*)> recovered;
    std::weak_ptr<void> recoveryOwner;
    LLPointer<LLInventoryCallback> saved;
    std::array<bool, LLWearableType::WT_COUNT> standardTypes{};
    uuid_vec_t standardItems;
    size_t standardCursor = 0;
    // Nonowning cache handle: cleanup invalidates all receipts before the global
    // LLWearableList deletes its cache. No callback captures this raw pointer.
    LLViewerWearable* wearable = nullptr;
    LLPointer<LLViewerInventoryItem> snapshot, linkSnapshot;
    LLPointer<LLInventoryCallback> receipt;
    LLFrameTimer timer;
};

LLAdmission LLAgentWearables::admitInventorySource(const std::shared_ptr<InventorySource>& source, size_t callbackBytes) try
{
    if (mInventoryClosed || gDisconnected) return LLAdmission::refused(LLAdmission::Code::Closed);
    constexpr size_t metadata = 8192;
    if (callbackBytes > MAX_INVENTORY_BYTES - metadata) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    size_t bytes = metadata + callbackBytes;
    for (const size_t part : {source->name.capacity(), source->description.capacity(), source->oldLinks.capacity() * sizeof(LLUUID), source->standardItems.capacity() * sizeof(LLUUID)})
    {
        if (part > MAX_INVENTORY_BYTES - bytes) return LLAdmission::refused(LLAdmission::Code::TooLarge);
        bytes += part;
    }
    if (!mInventoryBudget) mInventoryBudget = std::make_shared<InventoryBudget>();
    if (mInventoryBudget->count >= MAX_INVENTORY_SOURCES || bytes > MAX_INVENTORY_BYTES - mInventoryBudget->bytes)
        return LLAdmission::refused(LLAdmission::Code::Busy);
    for (auto& slot : mInventorySources) if (!slot)
    {
        source->id.generate(); source->timer.setTimerExpirySec(0.f);
        source->lease.budget = mInventoryBudget; source->lease.bytes = bytes;
        mInventoryBudget->bytes += bytes; ++mInventoryBudget->count;
        slot = source; // Accepted BEFORE creating assets or changing avatar/model
        return LLAdmission::admitted(source->id);
    }
    return LLAdmission::refused(LLAdmission::Code::Busy);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

bool LLAgentWearables::inventorySourcePrompt(const LLSD& notification, const LLSD& response)
{
    const LLUUID id = notification["payload"]["wearable_source"].asUUID();
    for (const auto& source : gAgentWearables.mInventorySources)
    {
        if (!source || source->id != id || source->prompt != notification["id"].asUUID()) continue;
        source->prompt.setNull();
        const bool yes = LLNotificationsUtil::getSelectedOption(notification, response) == 0;
        if (source->uncertain)
        {
            if (yes) source->cancelled = true; // release tracking after explicit read/verification, never resend
        }
        else if (yes) { source->paused = false; source->allocationAttempts = 0; source->timer.setTimerExpirySec(0.f); }
        else source->cancelled = true; // only unsent suffix; admitted writes stay admitted
        return false;
    }
    return false;
}

void LLAgentWearables::pauseInventorySource(const std::shared_ptr<InventorySource>& source,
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
            ? "A wearable write has an uncertain server outcome and has not been repeated. Verify your inventory and outfit. Yes releases tracking after verification; Cancel keeps the hold."
            : "A wearable write is paused. Its original payload and unsent cursor are retained. Retry unsent work? Cancel discards only unsent work.";
        payload["wearable_source"] = source->id;
        const auto prompt = LLNotificationsUtil::add("GenericAlertYesCancel", args, payload, &LLAgentWearables::inventorySourcePrompt);
        if (prompt) source->prompt = prompt->getID();
    }
    catch (const std::bad_alloc&) { source->notice = true; }
}

void LLAgentWearables::serviceInventoryAdmissions()
{
    if (mServicingInventory || mInventoryClosed || gDisconnected || LLApp::isExiting()) return;
    struct Guard { bool& value; Guard(bool& v):value(v){value=true;} ~Guard(){value=false;} } guard(mServicingInventory);
    unsigned budget = 8;
    for (auto& slot : mInventorySources)
    {
        const auto source = slot;
        if (!source) continue;
        if (source->cancelled || source->stage == InventorySource::Stage::Done)
        {
            source->cancelled = true;
            source->receipt = nullptr;
            // Retain quota through callback destruction/reentry. Identity check
            // protects cleanup/reentrant callbacks from retiring a new source.
            source->created = {}; source->recovered = {};
            if (source->saved && !source->savedNotified) { source->savedNotified = true; source->saved->fire(LLUUID::null); }
            source->saved = nullptr;
            if (slot == source) slot.reset();
            continue;
        }
        if (!source->timer.hasExpired()) continue;
        if (source->notice)
        {
            source->notice = false;
            pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::Unavailable), source->uncertain);
        }
        if (source->paused || !budget) continue;
        --budget;
        try { serviceInventorySource(source); }
        catch (const std::bad_alloc&)
        { pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
    }
}

void LLAgentWearables::serviceInventorySource(const std::shared_ptr<InventorySource>& source)
{
    using Stage = InventorySource::Stage;
    if (!isAgentAvatarValid()) return;
    if (source->recovery && source->recoveryOwner.expired())
    { source->cancelled = true; return; } // obsolete derived recovery; native admitted writes remain core-owned
    if (source->stage == Stage::Wait || source->stage == Stage::UpdateWait || source->stage == Stage::LinkWait || source->stage == Stage::RemoveWait)
    {
        pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::Unavailable), true);
        return; // accepted but no receipt: explicit verification, NEVER resend
    }
    if (source->stage == Stage::Prepare)
    {
        if (source->standard)
        {
            while (source->standardCursor < source->standardTypes.size() && !source->standardTypes[source->standardCursor])
                ++source->standardCursor;
            if (source->standardCursor == source->standardTypes.size())
            {
                const auto status = LLAppearanceMgr::instance().tryWearItemsOnAvatar(source->standardItems, true, false);
                if (!status.accepted()) { pauseInventorySource(source, status); return; }
                source->stage = Stage::Done;
                return;
            }
            source->type = static_cast<LLWearableType::EType>(source->standardCursor);
        }
        if (!source->wearable)
        {
            if (source->saveAs || source->save)
            {
                const auto* old = getViewerWearable(source->type, source->index);
                if (!old || old->getItemID() != source->oldItem || old->getAssetID() != source->oldAsset)
                { pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::Unavailable)); return; }
                source->wearable = LLWearableList::instance().createCopy(old, source->name);
            }
            else source->wearable = LLWearableList::instance().createNewWearable(source->type, gAgentAvatarp);
        }
        // Asset cache owns the wearable, this source owns the copied strings.
        std::string name = (source->saveAs || source->save) ? source->name : source->wearable->getName();
        std::string description = (source->saveAs || source->save) ? source->description : source->wearable->getDescription();
        const size_t bytes = name.capacity() + description.capacity();
        if (bytes > MAX_INVENTORY_BYTES - source->lease.budget->bytes)
        { pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::Busy)); return; }
        source->lease.budget->bytes += bytes; source->lease.bytes += bytes;
        source->name.swap(name); source->description.swap(description);
        source->lease.budget->bytes -= name.capacity() + description.capacity();
        source->lease.bytes -= name.capacity() + description.capacity();
        if (source->parent.isNull()) source->parent = gInventory.findCategoryUUIDForType(
            LLFolderType::assetTypeToFolderType(source->wearable->getAssetType()));
        if (source->save && gInventory.getItem(source->oldItem))
        { source->confirmed = source->oldItem; source->stage = Stage::Update; }
        else source->stage = Stage::Submit;
    }
    if (source->stage == Stage::Submit)
    {
        if (!source->receipt) source->receipt = new InventorySource::Receipt(source, Stage::Wait);
        source->stage = Stage::Wait; // synchronous callback safe
        const auto status = source->saveAs
            ? copy_inventory_item(gAgent.getID(), source->owner, source->oldItem, source->parent, source->name, source->receipt)
            : create_inventory_wearable(gAgent.getID(), gAgent.getSessionID(), source->parent,
                source->wearable->getTransactionID(), source->name, source->description,
                source->wearable->getAssetType(), source->type, ((source->standard || source->recovery) ? source->wearable->getPermissions().getMaskNextOwner() : LLFloaterPerms::getNextOwnerPerms("Wearables")), source->receipt);
        if (!status.accepted()) { source->stage = Stage::Submit; pauseInventorySource(source, status); }
        else if (source->stage == Stage::Wait) source->timer.setTimerExpirySec(30.f);
        return;
    }
    if (source->stage == Stage::Update)
    {
        if (!source->snapshot)
        {
            const auto* item = gInventory.getItem(source->confirmed);
            if (!item) { pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::Unavailable)); return; }
            // Bound the clone's actual copied string capacities before ownership.
            auto copy = LLPointer<LLViewerInventoryItem>(new LLViewerInventoryItem(item));
            if (source->saveAs || source->save)
            { copy->setAssetUUID(source->wearable->getAssetID()); copy->setTransactionID(source->wearable->getTransactionID()); }
            if (source->save) copy->rename(source->name);
            LLPermissions perms = copy->getPermissions();
            if (!source->save && !source->saveAs && !source->standard && !source->recovery)
            {
            perms.setMaskNext(LLFloaterPerms::getNextOwnerPerms("Wearables"));
            perms.setMaskEveryone(LLFloaterPerms::getEveryonePerms("Wearables"));
            perms.setMaskGroup(LLFloaterPerms::getGroupPerms("Wearables"));
            copy->setPermissions(perms);
            }
            const size_t bytes = copy->getName().capacity() + copy->getActualDescription().capacity();
            if (bytes > MAX_INVENTORY_BYTES - source->lease.budget->bytes)
            { pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::Busy)); return; }
            source->lease.budget->bytes += bytes; source->lease.bytes += bytes;
            source->snapshot = copy;
        }
        if (source->standard || source->recovery)
            source->stage = Stage::Publish; // create receipt already confirms the original default payload
        else
        {
        const auto* previous = static_cast<InventorySource::Receipt*>(source->receipt.get());
        if (!previous || previous->expected != Stage::UpdateWait)
            source->receipt = new InventorySource::Receipt(source, Stage::UpdateWait);
        source->stage = Stage::UpdateWait;
        const auto status = update_inventory_item(source->snapshot, source->receipt);
        if (!status.accepted()) { source->stage = Stage::Update; pauseInventorySource(source, status); }
        else
        {
            source->updated = true; // preserve prefix BEFORE local model allocation
            if (source->stage == Stage::UpdateWait) source->timer.setTimerExpirySec(30.f);
        }
        return;
        }
    }
    if (source->stage == Stage::Publish)
    {
        gInventory.updateItem(source->snapshot);
        gInventory.notifyObservers();
        source->receipt = nullptr;
        source->stage = (source->saveAs || (source->save && !source->oldLinks.empty())) ? Stage::Link : Stage::Finish;
    }
    if (source->stage == Stage::Link)
    {
        if (!source->linkSnapshot)
        {
            LLPointer<LLViewerInventoryItem> link = new LLViewerInventoryItem(source->snapshot);
            link->setDescription(source->description);
            const size_t bytes = link->getName().capacity() + link->getActualDescription().capacity();
            if (bytes > MAX_INVENTORY_BYTES - source->lease.budget->bytes)
            { pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::Busy)); return; }
            source->lease.budget->bytes += bytes; source->lease.bytes += bytes;
            source->linkSnapshot = link;
        }
        if (!source->receipt) source->receipt = new InventorySource::Receipt(source, Stage::LinkWait);
        source->stage = Stage::LinkWait;
        const auto status = link_inventory_object(LLAppearanceMgr::instance().getCOF(), source->linkSnapshot, source->receipt);
        if (!status.accepted()) { source->stage = Stage::Link; pauseInventorySource(source, status); }
        else if (source->stage == Stage::LinkWait) source->timer.setTimerExpirySec(30.f);
        return;
    }
    if (source->stage == Stage::Remove)
    {
        if (source->cursor == source->oldLinks.size()) { source->stage = Stage::Finish; source->receipt = nullptr; }
        else
        {
            const auto* receipt = static_cast<InventorySource::Receipt*>(source->receipt.get());
            if (!receipt || receipt->expected != Stage::RemoveWait || receipt->cursor != source->cursor)
                source->receipt = new InventorySource::Receipt(source, Stage::RemoveWait);
            source->stage = Stage::RemoveWait;
            const auto status = remove_inventory_item(source->oldLinks[source->cursor], source->receipt);
            if (!status.accepted()) { source->stage = Stage::Remove; pauseInventorySource(source, status); }
            else if (source->stage == Stage::RemoveWait) source->timer.setTimerExpirySec(30.f);
            return;
        }
    }
    if (source->stage == Stage::Finish)
    {
        if (source->saveAs || source->save)
        {
            // The old source is unchanged until the replacement link receipt.
            auto* old = getViewerWearable(source->type, source->index);
            if (!source->installed)
            {
                if (!old || old->getItemID() != source->oldItem || old->getAssetID() != source->oldAsset)
                { pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::Unavailable)); return; }
                source->wearable->setItemID(source->confirmed);
                setWearable(source->type, source->index, source->wearable);
                source->installed = true;
                old->revertValuesWithoutUpdate(); source->reverted = true;
            }
            LLAppearanceMgr::instance().updateAppearanceFromCOF();
            if (source->saveAs) editWearable(source->confirmed);
            else gAgentAvatarp->wearableUpdated(source->type);
        }
        else if (source->wear)
        {
            if (!source->installed)
            {
                const auto status = LLAppearanceMgr::instance().tryWearItemOnAvatar(source->confirmed, true);
                if (!status.accepted()) { pauseInventorySource(source, status); return; }
                source->installed = true;
            }
            requestEditingWearable(source->confirmed);
        }
        if (source->standard)
        {
            source->standardItems.push_back(source->confirmed); // capacity reserved before whole source admission
            ++source->standardCursor;
            source->wearable->setItemID(source->confirmed);
            source->wearable = nullptr;
            source->snapshot = nullptr; source->linkSnapshot = nullptr; source->receipt = nullptr;
            source->confirmed.setNull(); source->updated = false;
            source->stage = Stage::Prepare; source->timer.setTimerExpirySec(0.f);
            return;
        }
        source->stage = Stage::Done; // callbacks may throw/reenter; never replay
        source->savedNotified = true;
        if (source->saved) source->saved->fire(source->confirmed);
        if (source->created) source->created(source->confirmed);
        if (source->recovered) source->recovered(source->confirmed, source->wearable);
    }
}

LLAgentWearables::LLAgentWearables() :
    LLWearableData(),
    mWearablesLoaded(false)
,   mCOFChangeInProgress(false)
{
}

LLAgentWearables::~LLAgentWearables()
{
    cleanup();
}

void LLAgentWearables::cleanup()
{
    mInventoryClosed = true;
    for (auto& slot : mInventorySources)
    {
        const auto source = slot;
        if (!source) continue;
        source->cancelled = true; // disarm weak callbacks before cache deletion
        source->receipt = nullptr;
        source->created = {}; source->recovered = {};
        if (source->saved && !source->savedNotified) { source->savedNotified = true; source->saved->fire(LLUUID::null); }
        source->saved = nullptr;
        slot.reset();
    }
}

// static
void LLAgentWearables::initClass()
{
    // this can not be called from constructor because its instance is global and is created too early.
    // Subscribe to "COF is Saved" signal to notify observers about this (Loading indicator for ex.).
    LLOutfitObserver::instance().addCOFSavedCallback(boost::bind(&LLAgentWearables::notifyLoadingFinished, &gAgentWearables));
}

void LLAgentWearables::setAvatarObject(LLVOAvatarSelf *avatar)
{
    llassert(avatar);
    setAvatarAppearance(avatar);
}

LLAdmission LLAgentWearables::trySaveWearable(LLWearableType::EType type, U32 index,
    const std::string& name, bool refresh_cof, const std::string& link_description) try
{
    if (mInventoryClosed || gDisconnected || !isAgentAvatarValid()) return LLAdmission::refused(LLAdmission::Code::Closed);
    const auto* old = getViewerWearable(type, index);
    if (!old) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (name.empty() && !old->isDirty() && !old->isOldVersion() && !refresh_cof) return LLAdmission::admitted(old->getItemID());
    if (name.size() > DB_INV_ITEM_NAME_STR_LEN || link_description.size() > 4096) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    for (const auto& pending : mInventorySources)
        if (pending && pending->oldItem == old->getItemID()) return LLAdmission::refused(LLAdmission::Code::Busy);
    auto source = std::make_shared<InventorySource>();
    source->save = true; source->type = type; source->index = index;
    source->oldItem = old->getItemID(); source->oldAsset = old->getAssetID();
    source->name = name.empty() ? old->getName() : name;
    LLInventoryModel::cat_array_t* cats = nullptr;
    LLInventoryModel::item_array_t* links = nullptr;
    gInventory.getDirectDescendentsOf(LLAppearanceMgr::instance().getCOF(), cats, links);
    if (!links) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    for (const auto& link : *links)
        if (refresh_cof && link && link->getLinkedUUID() == source->oldItem)
        {
            if (source->oldLinks.size() == 1024) return LLAdmission::refused(LLAdmission::Code::TooLarge);
            if (source->oldLinks.empty()) source->description = link_description;
            source->oldLinks.push_back(link->getUUID());
        }
    // This avatar field is the fixed-ID LLUpdateAppearanceOnDestroy, allocated
    // by onCustomizeStart. It owns no variable graph (not an opaque caller cb).
    source->saved = gAgentAvatarp->mEndCustomizeCallback;
    const auto status = admitInventorySource(source);
    if (status.accepted())
    {
        try { serviceInventorySource(source); } // freeze dirty values before editor can change them
        catch (const std::bad_alloc&) { pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
    }
    return status;
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

void LLAgentWearables::saveWearable(const LLWearableType::EType type, const U32 index, const std::string name)
{
    const auto status = trySaveWearable(type, index, name);
    if (!status.accepted()) inventory_operation_admitted(status);
}

void LLAgentWearables::saveWearableAs(const LLWearableType::EType type,
    const U32 index, const std::string& name, const std::string& description, bool lost)
{
    const auto admission = trySaveWearableAs(type, index, name, description, lost);
    if (!admission.accepted()) inventory_operation_admitted(admission);
}

LLAdmission LLAgentWearables::trySaveWearableAs(LLWearableType::EType type, U32 index,
    const std::string& name, const std::string& description, bool lost) try
{
    if (mInventoryClosed || gDisconnected || !isAgentAvatarValid())
        return LLAdmission::refused(LLAdmission::Code::Closed);
    const auto* wearable = getViewerWearable(type, index);
    const auto* item = gInventory.getItem(getWearableItemID(type, index));
    if (!wearable || !item || !isWearableCopyable(type, index))
        return LLAdmission::refused(LLAdmission::Code::Unavailable);
    for (const auto& pending : mInventorySources)
        if (pending && pending->oldItem == item->getUUID())
            return LLAdmission::refused(LLAdmission::Code::Busy);
    if (name.size() > DB_INV_ITEM_NAME_STR_LEN || description.size() > 4096)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    auto source = std::make_shared<InventorySource>();
    source->saveAs = true;
    source->type = type; source->index = index;
    source->oldItem = item->getUUID(); source->oldAsset = wearable->getAssetID();
    source->owner = item->getPermissions().getOwner();
    source->parent = lost ? gInventory.findCategoryUUIDForType(LLFolderType::FT_LOST_AND_FOUND) : item->getParentUUID();
    source->name = name; source->description = description;
    // Snapshot only weak model identities, never owning inventory item graphs.
    LLInventoryModel::cat_array_t* cats = nullptr;
    LLInventoryModel::item_array_t* items = nullptr;
    gInventory.getDirectDescendentsOf(LLAppearanceMgr::instance().getCOF(), cats, items);
    if (!items) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    for (const auto& link : *items)
        if (link && link->getLinkedUUID() == source->oldItem)
        {
            if (source->oldLinks.size() == 1024) return LLAdmission::refused(LLAdmission::Code::TooLarge);
            source->oldLinks.push_back(link->getUUID());
        }
    const auto status = admitInventorySource(source);
    if (status.accepted())
    {
        try { serviceInventorySource(source); }
        catch (const std::bad_alloc&) { pauseInventorySource(source, LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
    }
    return status;
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

void LLAgentWearables::revertWearable(const LLWearableType::EType type, const U32 index)
{
    LLViewerWearable* wearable = getViewerWearable(type, index);
    llassert(wearable);
    if (wearable)
    {
        wearable->revertValues();
    }
}

void LLAgentWearables::saveAllWearables()
{
    //if (!gInventory.isLoaded())
    //{
    //  return;
    //}

    for (S32 i=0; i < LLWearableType::WT_COUNT; i++)
    {
        for (U32 j=0; j < getWearableCount((LLWearableType::EType)i); j++)
            saveWearable((LLWearableType::EType)i, j);
    }
}

// Called when the user changes the name of a wearable inventory item that is currently being worn.
void LLAgentWearables::setWearableName(const LLUUID& item_id, const std::string& new_name)
{
    for (S32 i=0; i < LLWearableType::WT_COUNT; i++)
    {
        for (U32 j=0; j < getWearableCount((LLWearableType::EType)i); j++)
        {
            LLUUID curr_item_id = getWearableItemID((LLWearableType::EType)i,j);
            if (curr_item_id == item_id)
            {
                LLViewerWearable* old_wearable = getViewerWearable((LLWearableType::EType)i,j);
                llassert(old_wearable);
                if (!old_wearable) continue;

                std::string old_name = old_wearable->getName();
                old_wearable->setName(new_name);
                LLViewerWearable* new_wearable = LLWearableList::instance().createCopy(old_wearable);
                new_wearable->setItemID(item_id);
                LLInventoryItem* item = gInventory.getItem(item_id);
                if (item)
                {
                    new_wearable->setPermissions(item->getPermissions());
                }
                old_wearable->setName(old_name);

                setWearable((LLWearableType::EType)i,j,new_wearable);
                break;
            }
        }
    }
}


bool LLAgentWearables::isWearableModifiable(LLWearableType::EType type, U32 index) const
{
    LLUUID item_id = getWearableItemID(type, index);
    return item_id.notNull() ? isWearableModifiable(item_id) : false;
}

bool LLAgentWearables::isWearableModifiable(const LLUUID& item_id) const
{
    const LLUUID& linked_id = gInventory.getLinkedItemID(item_id);
    if (linked_id.notNull())
    {
        LLInventoryItem* item = gInventory.getItem(linked_id);
        if (item && item->getPermissions().allowModifyBy(gAgent.getID(),
                                                         gAgent.getGroupID()))
        {
            return true;
        }
    }
    return false;
}

bool LLAgentWearables::isWearableCopyable(LLWearableType::EType type, U32 index) const
{
    LLUUID item_id = getWearableItemID(type, index);
    if (!item_id.isNull())
    {
        LLInventoryItem* item = gInventory.getItem(item_id);
        if (item && item->getPermissions().allowCopyBy(gAgent.getID(),
                                                       gAgent.getGroupID()))
        {
            return true;
        }
    }
    return false;
}

LLInventoryItem* LLAgentWearables::getWearableInventoryItem(LLWearableType::EType type, U32 index)
{
    LLUUID item_id = getWearableItemID(type,index);
    LLInventoryItem* item = NULL;
    if (item_id.notNull())
    {
        item = gInventory.getItem(item_id);
    }
    return item;
}

const LLViewerWearable* LLAgentWearables::getWearableFromItemID(const LLUUID& item_id) const
{
    const LLUUID& base_item_id = gInventory.getLinkedItemID(item_id);
    for (S32 i=0; i < LLWearableType::WT_COUNT; i++)
    {
        for (U32 j=0; j < getWearableCount((LLWearableType::EType)i); j++)
        {
            const LLViewerWearable * curr_wearable = getViewerWearable((LLWearableType::EType)i, j);
            if (curr_wearable && (curr_wearable->getItemID() == base_item_id))
            {
                return curr_wearable;
            }
        }
    }
    return NULL;
}

LLViewerWearable* LLAgentWearables::getWearableFromItemID(const LLUUID& item_id)
{
    const LLUUID& base_item_id = gInventory.getLinkedItemID(item_id);
    for (S32 i=0; i < LLWearableType::WT_COUNT; i++)
    {
        for (U32 j=0; j < getWearableCount((LLWearableType::EType)i); j++)
        {
            LLViewerWearable * curr_wearable = getViewerWearable((LLWearableType::EType)i, j);
            if (curr_wearable && (curr_wearable->getItemID() == base_item_id))
            {
                return curr_wearable;
            }
        }
    }
    return NULL;
}

LLViewerWearable*   LLAgentWearables::getWearableFromAssetID(const LLUUID& asset_id)
{
    for (S32 i=0; i < LLWearableType::WT_COUNT; i++)
    {
        for (U32 j=0; j < getWearableCount((LLWearableType::EType)i); j++)
        {
            LLViewerWearable * curr_wearable = getViewerWearable((LLWearableType::EType)i, j);
            if (curr_wearable && (curr_wearable->getAssetID() == asset_id))
            {
                return curr_wearable;
            }
        }
    }
    return NULL;
}

LLViewerWearable* LLAgentWearables::getViewerWearable(const LLWearableType::EType type, U32 index /*= 0*/)
{
    return dynamic_cast<LLViewerWearable*> (getWearable(type, index));
}

const LLViewerWearable* LLAgentWearables::getViewerWearable(const LLWearableType::EType type, U32 index /*= 0*/) const
{
    return dynamic_cast<const LLViewerWearable*> (getWearable(type, index));
}

// static
bool LLAgentWearables::selfHasWearable(LLWearableType::EType type)
{
    return (gAgentWearables.getWearableCount(type) > 0);
}

// virtual
void LLAgentWearables::wearableUpdated(LLWearable *wearable, bool removed)
{
    if (isAgentAvatarValid())
    {
        gAgentAvatarp->wearableUpdated(wearable->getType());
    }

    LLWearableData::wearableUpdated(wearable, removed);

    if (!removed)
    {
        LLViewerWearable* viewer_wearable = dynamic_cast<LLViewerWearable*>(wearable);
        viewer_wearable->refreshName();

        // Hack pt 2. If the wearable we just loaded has definition version 24,
        // then force a re-save of this wearable after slamming the version number to 22.
        // This number was incorrectly incremented for internal builds before release, and
        // this fix will ensure that the affected wearables are re-saved with the right version number.
        // the versions themselves are compatible. This code can be removed before release.
        if( wearable->getDefinitionVersion() == 24 )
        {
            U32 index;
            if (getWearableIndex(wearable,index))
            {
                LL_INFOS() << "forcing wearable type " << wearable->getType() << " to version 22 from 24" << LL_ENDL;
                wearable->setDefinitionVersion(22);
                saveWearable(wearable->getType(),index);
            }
        }

        checkWearableAgainstInventory(viewer_wearable);
    }
}

const LLUUID LLAgentWearables::getWearableItemID(LLWearableType::EType type, U32 index) const
{
    const LLViewerWearable *wearable = getViewerWearable(type,index);
    if (wearable)
        return wearable->getItemID();
    else
        return LLUUID();
}

// [RLVa:KB] - Checked: 2011-03-31 (RLVa-1.3.0)
void LLAgentWearables::getWearableItemIDs(uuid_vec_t& idItems) const
{
    for (wearableentry_map_t::const_iterator itWearableType = mWearableDatas.begin();
            itWearableType != mWearableDatas.end(); ++itWearableType)
    {
        getWearableItemIDs(itWearableType->first, idItems);
    }
}

void LLAgentWearables::getWearableItemIDs(LLWearableType::EType eType, uuid_vec_t& idItems) const
{
    wearableentry_map_t::const_iterator itWearableType = mWearableDatas.find(eType);
    if (mWearableDatas.end() != itWearableType)
    {
        for (wearableentry_vec_t::const_iterator itWearable = itWearableType->second.begin();
                itWearable != itWearableType->second.end(); ++itWearable)
        {
            const LLViewerWearable* pWearable = dynamic_cast<LLViewerWearable*>(*itWearable);
            if (pWearable)
            {
                idItems.push_back(pWearable->getItemID());
            }
        }
    }
}
// [/RLVa:KB]

const LLUUID LLAgentWearables::getWearableAssetID(LLWearableType::EType type, U32 index) const
{
    const LLViewerWearable *wearable = getViewerWearable(type,index);
    if (wearable)
        return wearable->getAssetID();
    else
        return LLUUID();
}

bool LLAgentWearables::isWearingItem(const LLUUID& item_id) const
{
    // #356: O(1) lookup instead of scanning every wearable per query. Same semantics as
    // getWearableFromItemID(): the (link-resolved) item id equals some wearable's item id.
    if (mWornItemIdsGen != LLWearableData::sMutationGen)
    {
        mWornItemIds.clear();
        for (const auto& type_entry : mWearableDatas)
        {
            for (const LLWearable* wearable : type_entry.second)
            {
                if (const LLViewerWearable* viewer_wearable = dynamic_cast<const LLViewerWearable*>(wearable))
                {
                    mWornItemIds.insert(viewer_wearable->getItemID());
                }
            }
        }
        mWornItemIdsGen = LLWearableData::sMutationGen;
    }
    return mWornItemIds.count(gInventory.getLinkedItemID(item_id)) != 0;
}

void LLAgentWearables::addLocalTextureObject(const LLWearableType::EType wearable_type, const LLAvatarAppearanceDefines::ETextureIndex texture_type, U32 wearable_index)
{
    LLViewerWearable* wearable = getViewerWearable((LLWearableType::EType)wearable_type, wearable_index);
    if (!wearable)
    {
        LL_ERRS() << "Tried to add local texture object to invalid wearable with type " << wearable_type << " and index " << wearable_index << LL_ENDL;
        return;
    }
    LLLocalTextureObject lto;
    wearable->setLocalTextureObject(texture_type, lto);
}

void LLAgentWearables::createStandardWearables() try
{
    if (!isAgentAvatarValid()) return;
    for (const auto& source : mInventorySources) if (source && source->standard) return;
    auto source = std::make_shared<InventorySource>();
    source->standard = true;
    constexpr bool create[LLWearableType::WT_COUNT] =
        {true,true,true,true,true,true,true,true,false,false,true,true,false};
    std::copy(std::begin(create), std::end(create), source->standardTypes.begin());
    source->standardItems.reserve(LLWearableType::WT_COUNT);
    const auto status = admitInventorySource(source);
    if (!status.accepted()) inventory_operation_admitted(status);
}
catch (const std::bad_alloc&)
{ inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }

// We no longer need this message in the current viewer, but send
// it for now to maintain compatibility with release viewers. Can
// remove this function once the SH-3455 changesets are universally deployed.
void LLAgentWearables::sendDummyAgentWearablesUpdate()
{
    LL_DEBUGS("Avatar") << "sendAgentWearablesUpdate()" << LL_ENDL;

    // Send the AgentIsNowWearing
    gMessageSystem->newMessageFast(_PREHASH_AgentIsNowWearing);

    gMessageSystem->nextBlockFast(_PREHASH_AgentData);
    gMessageSystem->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
    gMessageSystem->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());

    // Send 4 standardized nonsense item ids (same as returned by the modified sim, not that it especially matters).
    gMessageSystem->nextBlockFast(_PREHASH_WearableData);
    gMessageSystem->addU8Fast(_PREHASH_WearableType, U8(1));
    gMessageSystem->addUUIDFast(_PREHASH_ItemID, LLUUID("db5a4e5f-9da3-44c8-992d-1181c5795498"));

    gMessageSystem->nextBlockFast(_PREHASH_WearableData);
    gMessageSystem->addU8Fast(_PREHASH_WearableType, U8(2));
    gMessageSystem->addUUIDFast(_PREHASH_ItemID, LLUUID("6969c7cc-f72f-4a76-a19b-c293cce8ce4f"));

    gMessageSystem->nextBlockFast(_PREHASH_WearableData);
    gMessageSystem->addU8Fast(_PREHASH_WearableType, U8(3));
    gMessageSystem->addUUIDFast(_PREHASH_ItemID, LLUUID("7999702b-b291-48f9-8903-c91dfb828408"));

    gMessageSystem->nextBlockFast(_PREHASH_WearableData);
    gMessageSystem->addU8Fast(_PREHASH_WearableType, U8(4));
    gMessageSystem->addUUIDFast(_PREHASH_ItemID, LLUUID("566cb59e-ef60-41d7-bfa6-e0f293fbea40"));

    gAgent.sendReliableMessage();
}

void LLAgentWearables::makeNewOutfitDone(S32 type, U32 index)
{
    LLUUID first_item_id = getWearableItemID((LLWearableType::EType)type, index);
    // Open the inventory and select the first item we added.
    if (first_item_id.notNull())
    {
        LLInventoryPanel *active_panel = LLInventoryPanel::getActiveInventoryPanel();
        if (active_panel)
        {
            active_panel->setSelection(first_item_id, TAKE_FOCUS_NO);
        }
    }
}


void LLAgentWearables::removeWearable(const LLWearableType::EType type, bool do_remove_all, U32 index)
{
    if (getWearableCount(type) == 0)
    {
        // no wearables to remove
        return;
    }

    if (do_remove_all)
    {
        removeWearableFinal(type, do_remove_all, index);
    }
    else
    {
        LLViewerWearable* old_wearable = getViewerWearable(type,index);

        if (old_wearable)
        {
            if (old_wearable->isDirty())
            {
                LLSD payload;
                payload["wearable_type"] = (S32)type;
                payload["wearable_index"] = (S32)index;
                // Bring up view-modal dialog: Save changes? Yes, No, Cancel
                LLNotificationsUtil::add("WearableSave", LLSD(), payload, &LLAgentWearables::onRemoveWearableDialog);
                return;
            }
            else
            {
                removeWearableFinal(type, do_remove_all, index);
            }
        }
    }
}


// static
bool LLAgentWearables::onRemoveWearableDialog(const LLSD& notification, const LLSD& response)
{
    S32 option = LLNotificationsUtil::getSelectedOption(notification, response);
    LLWearableType::EType type = (LLWearableType::EType)notification["payload"]["wearable_type"].asInteger();
    S32 index = (S32)notification["payload"]["wearable_index"].asInteger();
    switch(option)
    {
        case 0:  // "Save"
            gAgentWearables.saveWearable(type, index);
            gAgentWearables.removeWearableFinal(type, false, index);
            break;

        case 1:  // "Don't Save"
            gAgentWearables.removeWearableFinal(type, false, index);
            break;

        case 2: // "Cancel"
            break;

        default:
            llassert(0);
            break;
    }
    return false;
}

// Called by removeWearable() and onRemoveWearableDialog() to actually do the removal.
void LLAgentWearables::removeWearableFinal(const LLWearableType::EType type, bool do_remove_all, U32 index)
{
    //LLAgentDumper dumper("removeWearable");
    if (do_remove_all)
    {
        S32 max_entry = getWearableCount(type)-1;
        for (S32 i=max_entry; i>=0; i--)
        {
            LLViewerWearable* old_wearable = getViewerWearable(type,i);
            if (old_wearable)
            {
                eraseWearable(old_wearable);
                old_wearable->removeFromAvatar();
            }
        }
//      clearWearableType(type);
// [RLVa:KB] - Checked: 2010-05-14 (RLVa-1.2.0)
        // The line above shouldn't be needed
        RLV_VERIFY(0 == getWearableCount(type));
// [/RLVa:KB]
    }
    else
    {
        LLViewerWearable* old_wearable = getViewerWearable(type, index);

        if (old_wearable)
        {
            eraseWearable(old_wearable);
            old_wearable->removeFromAvatar();
        }
    }

    gInventory.notifyObservers();
}

// Assumes existing wearables are not dirty.
void LLAgentWearables::setWearableOutfit(const LLInventoryItem::item_array_t& items,
                                         const std::vector< LLViewerWearable* >& wearables)
{
    LL_INFOS() << "setWearableOutfit() start" << LL_ENDL;

    auto count = wearables.size();
    llassert(items.size() == count);

    // Check for whether outfit already matches the one requested
    S32 matched = 0, mismatched = 0;
    const S32 arr_size = LLWearableType::WT_COUNT;
    S32 type_counts[arr_size];
    bool update_inventory{ false };
    std::fill(type_counts,type_counts+arr_size,0);
    for (size_t i = 0; i < count; i++)
    {
        LLViewerWearable* new_wearable = wearables[i];
        LLPointer<LLInventoryItem> new_item = items[i];

        const LLWearableType::EType type = new_wearable->getType();
        if (type < 0 || type>=LLWearableType::WT_COUNT)
        {
            LL_WARNS() << "invalid type " << type << LL_ENDL;
            mismatched++;
            continue;
        }
        S32 index = type_counts[type];
        type_counts[type]++;

        LLViewerWearable *curr_wearable = dynamic_cast<LLViewerWearable*>(getWearable(type,index));
        if (!new_wearable || !curr_wearable ||
            new_wearable->getAssetID() != curr_wearable->getAssetID())
        {
            LL_DEBUGS("Avatar") << "mismatch, type " << type << " index " << index
                                << " names " << (curr_wearable ? curr_wearable->getName() : "NONE")  << ","
                                << " names " << (new_wearable ? new_wearable->getName() : "NONE")  << LL_ENDL;
            mismatched++;
            continue;
        }

        // Update only inventory in this case - ordering of wearables with the same asset id has no effect.
        // Updating wearables in this case causes the two-alphas error in MAINT-4158.
        // We should actually disallow wearing two wearables with the same asset id.
        if (curr_wearable->getName() != new_item->getName() ||
            curr_wearable->getItemID() != new_item->getUUID())
        {
            LL_DEBUGS("Avatar") << "mismatch on name or inventory id, names "
                                << curr_wearable->getName() << " vs " << new_item->getName()
                                << " item ids " << curr_wearable->getItemID() << " vs " << new_item->getUUID()
                                << LL_ENDL;
            update_inventory = true;
            continue;
        }
        // If we got here, everything matches.
        matched++;
    }
    LL_DEBUGS("Avatar") << "matched " << matched << " mismatched " << mismatched << LL_ENDL;
    for (S32 j=0; j<LLWearableType::WT_COUNT; j++)
    {
        LLWearableType::EType type = (LLWearableType::EType) j;
        if (getWearableCount(type) != type_counts[j])
        {
            LL_DEBUGS("Avatar") << "count mismatch for type " << j << " current " << getWearableCount(j) << " requested " << type_counts[j] << LL_ENDL;
            mismatched++;
        }
    }
    if (mismatched == 0 && !update_inventory)
    {
        LL_DEBUGS("Avatar") << "no changes, bailing out" << LL_ENDL;
        notifyLoadingFinished();
        return;
    }

    // updating inventory
    LLWearableType* wearable_type_inst = LLWearableType::getInstance();

    // TODO: Removed check for ensuring that teens don't remove undershirt and underwear. Handle later
    // note: shirt is the first non-body part wearable item. Update if wearable order changes.
    // This loop should remove all clothing, but not any body parts
    for (S32 j = 0; j < (S32)LLWearableType::WT_COUNT; j++)
    {
        if (wearable_type_inst->getAssetType((LLWearableType::EType)j) == LLAssetType::AT_CLOTHING)
        {
            removeWearable((LLWearableType::EType)j, true, 0);
        }
    }

    for (S32 i = 0; i < count; i++)
    {
        LLViewerWearable* new_wearable = wearables[i];
        LLPointer<LLInventoryItem> new_item = items[i];

        llassert(new_wearable);
        if (new_wearable)
        {
            const LLWearableType::EType type = new_wearable->getType();

            LLUUID old_wearable_id = new_wearable->getItemID();
            new_wearable->setName(new_item->getName());
            new_wearable->setItemID(new_item->getUUID());

            if (wearable_type_inst->getAssetType(type) == LLAssetType::AT_BODYPART)
            {
                // exactly one wearable per body part
                setWearable(type,0,new_wearable);
                if (old_wearable_id.notNull())
                {
                    // we changed id before setting wearable, update old item manually
                    // to complete the swap.
                    gInventory.addChangedMask(LLInventoryObserver::LABEL, old_wearable_id);
                }
            }
            else
            {
                pushWearable(type,new_wearable);
            }

            constexpr bool removed = false;
            wearableUpdated(new_wearable, removed);
        }
    }

    gInventory.notifyObservers();

    if (mismatched == 0)
    {
        LL_DEBUGS("Avatar") << "inventory updated, wearable assets not changed, bailing out" << LL_ENDL;
        notifyLoadingFinished();
        return;
    }

    // updating agent avatar

    if (isAgentAvatarValid())
    {
        gAgentAvatarp->setCompositeUpdatesEnabled(true);

        // If we have not yet loaded core parts, we may want to use
        // baked texture UUIDs sent from the first objectUpdate message
        // don't overwrite these. If we have parts already, we've saved
        // these texture ids as the last known good textures and can
        // invalidate without having to recloud avatar.
        if (!gAgentAvatarp->getHasMissingParts())
        {
            gAgentAvatarp->invalidateAll();
        }
    }

    // Start rendering & update the server
    mWearablesLoaded = true;

// [SL:KB] - Patch: Appearance-InitialWearablesLoadedCallback | Checked: 2010-09-22 (Catznip-2.2)
    if (!mInitialWearablesLoaded)
    {
        mInitialWearablesLoaded = true;
        mInitialWearablesLoadedSignal();
    }
// [/SL:KB]
    notifyLoadingFinished();

    // Copy wearable params to avatar.
    gAgentAvatarp->writeWearablesToAvatar();

    // Then update the avatar based on the copied params.
    gAgentAvatarp->updateVisualParams();

    gAgentAvatarp->dumpAvatarTEs("setWearableOutfit");

    LL_DEBUGS("Avatar") << "setWearableOutfit() end" << LL_ENDL;
}


// User has picked "wear on avatar" from a menu.
//void LLAgentWearables::setWearableItem(LLInventoryItem* new_item, LLViewerWearable* new_wearable, bool do_append)
//{
//  //LLAgentDumper dumper("setWearableItem");
//  if (isWearingItem(new_item->getUUID()))
//  {
//      LL_WARNS() << "wearable " << new_item->getUUID() << " is already worn" << LL_ENDL;
//      return;
//  }
//
//  const LLWearableType::EType type = new_wearable->getType();
//
//  if (!do_append)
//  {
//      // Remove old wearable, if any
//      // MULTI_WEARABLE: hardwired to 0
//      LLViewerWearable* old_wearable = getViewerWearable(type,0);
//      if (old_wearable)
//      {
//          const LLUUID& old_item_id = old_wearable->getItemID();
//          if ((old_wearable->getAssetID() == new_wearable->getAssetID()) &&
//              (old_item_id == new_item->getUUID()))
//          {
//              LL_DEBUGS() << "No change to wearable asset and item: " << LLWearableType::getInstance()->getTypeName(type) << LL_ENDL;
//              return;
//          }
//
//          if (old_wearable->isDirty())
//          {
//              // Bring up modal dialog: Save changes? Yes, No, Cancel
//              LLSD payload;
//              payload["item_id"] = new_item->getUUID();
//              LLNotificationsUtil::add("WearableSave", LLSD(), payload, boost::bind(onSetWearableDialog, _1, _2, new_wearable));
//              return;
//          }
//      }
//  }
//
//  setWearableFinal(new_item, new_wearable, do_append);
//}

// static
//bool LLAgentWearables::onSetWearableDialog(const LLSD& notification, const LLSD& response, LLViewerWearable* wearable)
//{
//  S32 option = LLNotificationsUtil::getSelectedOption(notification, response);
//  LLInventoryItem* new_item = gInventory.getItem(notification["payload"]["item_id"].asUUID());
//  U32 index;
//  if (!gAgentWearables.getWearableIndex(wearable,index))
//  {
//      LL_WARNS() << "Wearable not found" << LL_ENDL;
//      delete wearable;
//      return false;
//  }
//  switch(option)
//  {
//      case 0:  // "Save"
//          gAgentWearables.saveWearable(wearable->getType(),index);
//          gAgentWearables.setWearableFinal(new_item, wearable);
//          break;
//
//      case 1:  // "Don't Save"
//          gAgentWearables.setWearableFinal(new_item, wearable);
//          break;
//
//      case 2: // "Cancel"
//          break;
//
//      default:
//          llassert(0);
//          break;
//  }
//
//  delete wearable;
//  return false;
//}

// Called from setWearableItem() and onSetWearableDialog() to actually set the wearable.
// MULTI_WEARABLE: unify code after null objects are gone.
//void LLAgentWearables::setWearableFinal(LLInventoryItem* new_item, LLViewerWearable* new_wearable, bool do_append)
//{
//  const LLWearableType::EType type = new_wearable->getType();
//
//  if (do_append && getWearableItemID(type,0).notNull())
//  {
//      new_wearable->setItemID(new_item->getUUID());
//      const bool trigger_updated = false;
//      pushWearable(type, new_wearable, trigger_updated);
//      LL_INFOS() << "Added additional wearable for type " << type
//              << " size is now " << getWearableCount(type) << LL_ENDL;
//      checkWearableAgainstInventory(new_wearable);
//  }
//  else
//  {
//      // Replace the old wearable with a new one.
//      llassert(new_item->getAssetUUID() == new_wearable->getAssetID());
//
//      LLViewerWearable *old_wearable = getViewerWearable(type,0);
//      LLUUID old_item_id;
//      if (old_wearable)
//      {
//          old_item_id = old_wearable->getItemID();
//      }
//      new_wearable->setItemID(new_item->getUUID());
//      setWearable(type,0,new_wearable);
//
//      if (old_item_id.notNull())
//      {
//          gInventory.addChangedMask(LLInventoryObserver::LABEL, old_item_id);
//          gInventory.notifyObservers();
//      }
//      LL_INFOS() << "Replaced current element 0 for type " << type
//              << " size is now " << getWearableCount(type) << LL_ENDL;
//  }
//}

// User has picked "remove from avatar" from a menu.
// static
//void LLAgentWearables::userRemoveWearable(const LLWearableType::EType &type, const U32 &index)
//{
//  if (!(type==LLWearableType::WT_SHAPE || type==LLWearableType::WT_SKIN || type==LLWearableType::WT_HAIR || type==LLWearableType::WT_EYES)) //&&
//      //!((!gAgent.isTeen()) && (type==LLWearableType::WT_UNDERPANTS || type==LLWearableType::WT_UNDERSHIRT)))
//  {
//      gAgentWearables.removeWearable(type,false,index);
//  }
//}

//static
//void LLAgentWearables::userRemoveWearablesOfType(const LLWearableType::EType &type)
//{
//  if (!(type==LLWearableType::WT_SHAPE || type==LLWearableType::WT_SKIN || type==LLWearableType::WT_HAIR || type==LLWearableType::WT_EYES)) //&&
//      //!((!gAgent.isTeen()) && (type==LLWearableType::WT_UNDERPANTS || type==LLWearableType::WT_UNDERSHIRT)))
//  {
//      gAgentWearables.removeWearable(type,true,0);
//  }
//}

// Given a desired set of attachments, find what objects need to be
// removed, and what additional inventory items need to be added.
void LLAgentWearables::findAttachmentsAddRemoveInfo(LLInventoryModel::item_array_t& obj_item_array,
                                                    llvo_vec_t& objects_to_remove,
                                                    llvo_vec_t& objects_to_retain,
                                                    LLInventoryModel::item_array_t& items_to_add)
{
    // Possible cases:
    // already wearing but not in request set -> take off.
    // already wearing and in request set -> leave alone.
    // not wearing and in request set -> put on.

    if (!isAgentAvatarValid()) return;

    std::set<LLUUID> requested_item_ids;
    std::set<LLUUID> current_item_ids;
    for (S32 i=0; i<obj_item_array.size(); i++)
    {
        const LLUUID & requested_id = obj_item_array[i].get()->getLinkedUUID();
        //LL_INFOS() << "Requested attachment id " << requested_id << LL_ENDL;
        requested_item_ids.insert(requested_id);
    }

    // Build up list of objects to be removed and items currently attached.
    LLVOAvatar::attachment_map_t::iterator iter = gAgentAvatarp->mAttachmentPoints.begin();
    LLVOAvatar::attachment_map_t::iterator end = gAgentAvatarp->mAttachmentPoints.end();
    while (iter != end)
    {
        LLVOAvatar::attachment_map_t::iterator curiter = iter++;
        LLViewerJointAttachment* attachment = curiter->second;
        for (LLViewerJointAttachment::attachedobjs_vec_t::iterator attachment_iter = attachment->mAttachedObjects.begin();
             attachment_iter != attachment->mAttachedObjects.end();
             ++attachment_iter)
        {
            LLViewerObject *objectp = attachment_iter->get();
            if (objectp)
            {
                LLUUID object_item_id = objectp->getAttachmentItemID();

                bool remove_attachment = true;
                if (requested_item_ids.find(object_item_id) != requested_item_ids.end())
                {   // Object currently worn, was requested to keep it
                    // Flag as currently worn so we won't have to add it again.
                    remove_attachment = false;
                }
                else if (objectp->isTempAttachment())
                {   // Check if we should keep this temp attachment
                    remove_attachment = LLAppearanceMgr::instance().shouldRemoveTempAttachment(objectp->getID());
                }

                if (remove_attachment)
                {
                    // LL_INFOS() << "found object to remove, id " << objectp->getID() << ", item " << objectp->getAttachmentItemID() << LL_ENDL;
                    objects_to_remove.push_back(objectp);
                }
                else
                {
                    // LL_INFOS() << "found object to keep, id " << objectp->getID() << ", item " << objectp->getAttachmentItemID() << LL_ENDL;
                    current_item_ids.insert(object_item_id);
                    objects_to_retain.push_back(objectp);
                }
            }
        }
    }

    for (LLInventoryModel::item_array_t::iterator it = obj_item_array.begin();
         it != obj_item_array.end();
         ++it)
    {
        LLUUID linked_id = (*it).get()->getLinkedUUID();
        if (current_item_ids.find(linked_id) != current_item_ids.end())
        {
            // Requested attachment is already worn.
        }
        else
        {
            // Requested attachment is not worn yet.
            items_to_add.push_back(*it);
        }
    }
    // S32 remove_count = objects_to_remove.size();
    // S32 add_count = items_to_add.size();
    // LL_INFOS() << "remove " << remove_count << " add " << add_count << LL_ENDL;
}

std::vector<LLViewerObject*> LLAgentWearables::getTempAttachments()
{
    llvo_vec_t temp_attachs;
    if (isAgentAvatarValid())
    {
        for (LLVOAvatar::attachment_map_t::iterator iter = gAgentAvatarp->mAttachmentPoints.begin(); iter != gAgentAvatarp->mAttachmentPoints.end();)
        {
            LLVOAvatar::attachment_map_t::iterator curiter = iter++;
            LLViewerJointAttachment* attachment = curiter->second;
            for (LLViewerJointAttachment::attachedobjs_vec_t::iterator attachment_iter = attachment->mAttachedObjects.begin();
                attachment_iter != attachment->mAttachedObjects.end();
                ++attachment_iter)
            {
                LLViewerObject *objectp = attachment_iter->get();
                if (objectp && objectp->isTempAttachment())
                {
                    temp_attachs.push_back(objectp);
                }
            }
        }
    }
    return temp_attachs;
}

void LLAgentWearables::userRemoveMultipleAttachments(llvo_vec_t& objects_to_remove)
{
    if (!isAgentAvatarValid()) return;

    // Slipstream: the #Slipstream Helper stays on while a pose feature needs it (#500) --
    // Take Off, Detach, outfit replacement. Keep its COF link so the outfit stays in step
    // (as the RLVa lock fall-back below does).
    if (SLBridge::instanceExists())
    {
        SLBridge& bridge = SLBridge::instance();
        bool kept = false;
        for (llvo_vec_t::iterator itObj = objects_to_remove.begin(); itObj != objects_to_remove.end(); )
        {
            if (bridge.isProtectedObject(*itObj))
            {
                const LLUUID item_id = (*itObj)->getAttachmentItemID();
                if (item_id.notNull() && !LLAppearanceMgr::instance().isLinkedInCOF(item_id))
                    LLAppearanceMgr::instance().registerAttachment(item_id);
                itObj = objects_to_remove.erase(itObj);
                kept = true;
            }
            else
            {
                ++itObj;
            }
        }
        // Only when the user asked for the helper itself (inventory Take Off); an outfit
        // change that just doesn't include it keeps it on silently.
        if (kept && bridge.takeExplicitRemoval())
            bridge.notifyProtected();
    }

// [RLVa:KB] - Checked: 2010-03-04 (RLVa-1.2.0)
    // RELEASE-RLVa: [SL-3.4] Check our callers and verify that erasing elements from the passed vector won't break random things
    if ( (rlv_handler_t::isEnabled()) && (gRlvAttachmentLocks.hasLockedAttachmentPoint(RLV_LOCK_REMOVE)) )
    {
        llvo_vec_t::iterator itObj = objects_to_remove.begin();
        while (objects_to_remove.end() != itObj)
        {
            const LLViewerObject* pAttachObj = *itObj;
            if (gRlvAttachmentLocks.isLockedAttachment(pAttachObj))
            {
                itObj = objects_to_remove.erase(itObj);

                // Fall-back code: re-add the attachment if it got removed from COF somehow (compensates for possible bugs elsewhere)
                bool fInCOF = LLAppearanceMgr::instance().isLinkedInCOF(pAttachObj->getAttachmentItemID());
                RLV_ASSERT(fInCOF);
                if (!fInCOF)
                {
                    LLAppearanceMgr::instance().registerAttachment(pAttachObj->getAttachmentItemID());
                }
            }
            else
            {
                ++itObj;
            }
        }
    }
// [/RLVa:KB]

    if (objects_to_remove.empty())
        return;

    LL_DEBUGS("Avatar") << "ATT [ObjectDetach] removing " << objects_to_remove.size() << " objects" << LL_ENDL;
    gMessageSystem->newMessage("ObjectDetach");
    gMessageSystem->nextBlockFast(_PREHASH_AgentData);
    gMessageSystem->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
    gMessageSystem->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());

    for (llvo_vec_t::iterator it = objects_to_remove.begin();
         it != objects_to_remove.end();
         ++it)
    {
        LLViewerObject *objectp = *it;
        //gAgentAvatarp->resetJointPositionsOnDetach(objectp);
        gMessageSystem->nextBlockFast(_PREHASH_ObjectData);
        gMessageSystem->addU32Fast(_PREHASH_ObjectLocalID, objectp->getLocalID());
        const LLUUID& item_id = objectp->getAttachmentItemID();
        LLViewerInventoryItem *item = gInventory.getItem(item_id);
        LL_DEBUGS("Avatar") << "ATT removing object, item is " << (item ? item->getName() : "UNKNOWN") << " " << item_id << LL_ENDL;
        LLAttachmentsMgr::instance().onDetachRequested(item_id);
    }
    gMessageSystem->sendReliable(gAgent.getRegionHost());
}

void LLAgentWearables::userAttachMultipleAttachments(LLInventoryModel::item_array_t& obj_item_array)
{
    // Build a compound message to send all the objects that need to be rezzed.
    auto obj_count = obj_item_array.size();
    if (obj_count > 0)
    {
        LL_DEBUGS("Avatar") << "ATT attaching multiple, total obj_count " << obj_count << LL_ENDL;
    }

    for(LLInventoryModel::item_array_t::const_iterator it = obj_item_array.begin();
        it != obj_item_array.end();
        ++it)
    {
        const LLInventoryItem* item = *it;
        LLAttachmentsMgr::instance().addAttachmentRequest(item->getLinkedUUID(), 0, true);
    }

// [RLVa:KB] - Checked: 2011-05-22 (RLVa-1.3.1)
    mInitialAttachmentsRequested = true;
// [/RLVa:KB]
}

// Returns false if the given wearable is already topmost/bottommost
// (depending on closer_to_body parameter).
bool LLAgentWearables::canMoveWearable(const LLUUID& item_id, bool closer_to_body) const
{
    const LLWearable* wearable = getWearableFromItemID(item_id);
    if (!wearable) return false;

    LLWearableType::EType wtype = wearable->getType();
    const LLWearable* marginal_wearable = closer_to_body ? getBottomWearable(wtype) : getTopWearable(wtype);
    if (!marginal_wearable) return false;

    return wearable != marginal_wearable;
}

bool LLAgentWearables::areWearablesLoaded() const
{
    return mWearablesLoaded;
}

bool LLAgentWearables::canWearableBeRemoved(const LLViewerWearable* wearable) const
{
    if (!wearable) return false;

    LLWearableType::EType type = wearable->getType();
    // Make sure the user always has at least one shape, skin, eyes, and hair type currently worn.
    return !(((type == LLWearableType::WT_SHAPE) || (type == LLWearableType::WT_SKIN) || (type == LLWearableType::WT_HAIR) || (type == LLWearableType::WT_EYES))
             && (getWearableCount(type) <= 1) );
}
void LLAgentWearables::animateAllWearableParams(F32 delta)
{
    for( S32 type = 0; type < LLWearableType::WT_COUNT; ++type )
    {
        for (S32 count = 0; count < (S32)getWearableCount((LLWearableType::EType)type); ++count)
        {
            LLViewerWearable *wearable = getViewerWearable((LLWearableType::EType)type,count);
            llassert(wearable);
            if (wearable)
            {
                wearable->animateParams(delta);
            }
        }
    }
}

bool LLAgentWearables::moveWearable(const LLViewerInventoryItem* item, bool closer_to_body)
{
    if (!item) return false;
    if (!item->isWearableType()) return false;

    LLWearableType::EType type = item->getWearableType();
    U32 wearable_count = getWearableCount(type);
    if (0 == wearable_count) return false;

    const LLUUID& asset_id = item->getAssetUUID();

    //nowhere to move if the wearable is already on any boundary (closest to the body/furthest from the body)
    if (closer_to_body)
    {
        LLViewerWearable* bottom_wearable = dynamic_cast<LLViewerWearable*>( getBottomWearable(type) );
        if (bottom_wearable->getAssetID() == asset_id)
        {
            return false;
        }
    }
    else // !closer_to_body
    {
        LLViewerWearable* top_wearable = dynamic_cast<LLViewerWearable*>( getTopWearable(type) );
        if (top_wearable->getAssetID() == asset_id)
        {
            return false;
        }
    }

    for (U32 i = 0; i < wearable_count; ++i)
    {
        LLViewerWearable* wearable = getViewerWearable(type, i);
        if (!wearable) continue;
        if (wearable->getAssetID() != asset_id) continue;

        //swapping wearables
        U32 swap_i = closer_to_body ? i-1 : i+1;
        swapWearables(type, i, swap_i);
        return true;
    }

    return false;
}

// static
LLAdmission LLAgentWearables::tryCreateWearable(LLWearableType::EType type, bool wear,
    const LLUUID& parent, const std::function<void(const LLUUID&)>& callback, size_t callbackBytes) try
{
    if (gAgentWearables.mInventoryClosed || gDisconnected || !isAgentAvatarValid())
        return LLAdmission::refused(LLAdmission::Code::Closed);
    if (type < 0 || type >= LLWearableType::WT_COUNT ||
        (type == LLWearableType::WT_UNIVERSAL && !gAgent.getRegion()->bakesOnMeshEnabled()))
        return LLAdmission::refused(LLAdmission::Code::Unsupported);
    if (callbackBytes > MAX_INVENTORY_BYTES - 8192)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    // Capacity is checked before copying the borrowed opaque callback.
    if (gAgentWearables.mInventoryBudget &&
        (gAgentWearables.mInventoryBudget->count == MAX_INVENTORY_SOURCES ||
         callbackBytes + 8192 > MAX_INVENTORY_BYTES - gAgentWearables.mInventoryBudget->bytes))
        return LLAdmission::refused(LLAdmission::Code::Busy);
    auto source = std::make_shared<InventorySource>();
    source->type = type; source->wear = wear; source->parent = parent;
    source->created = callback;
    return gAgentWearables.admitInventorySource(source, callbackBytes);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLAgentWearables::tryCreateWearableForRecovery(LLWearableType::EType type, const LLUUID& parent,
    const std::weak_ptr<void>& owner, const std::function<void(const LLUUID&, LLViewerWearable*)>& callback,
    size_t callbackBytes) try
{
    if (owner.expired() || gAgentWearables.mInventoryClosed || gDisconnected || !isAgentAvatarValid())
        return LLAdmission::refused(LLAdmission::Code::Closed);
    if (type < 0 || type >= LLWearableType::WT_COUNT || callbackBytes > MAX_INVENTORY_BYTES - 8192)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    auto source = std::make_shared<InventorySource>();
    source->type = type; source->parent = parent; source->recovery = true;
    source->recoveryOwner = owner; source->recovered = callback;
    return gAgentWearables.admitInventorySource(source, callbackBytes);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

void LLAgentWearables::createWearable(LLWearableType::EType type, bool wear,
    const LLUUID& parent, std::function<void(const LLUUID&)> callback, size_t callbackBytes)
{
    const auto admission = tryCreateWearable(type, wear, parent, callback, callbackBytes);
    if (!admission.accepted()) inventory_operation_admitted(admission);
}

// static
void LLAgentWearables::editWearable(const LLUUID& item_id)
{
    LLViewerInventoryItem* item = gInventory.getLinkedItem(item_id);
    if (!item)
    {
        LL_WARNS() << "Failed to get linked item" << LL_ENDL;
        return;
    }

    if (!item->isFinished())
    {
        LL_WARNS() << "Tried to edit wearable that isn't loaded" << LL_ENDL;
        // Restart fetch or put item to the front
        LLInventoryModelBackgroundFetch::instance().start(item->getUUID(), false);
        return;
    }

    LLViewerWearable* wearable = gAgentWearables.getWearableFromItemID(item_id);
    if (!wearable)
    {
        LL_WARNS() << "Cannot get wearable" << LL_ENDL;
        return;
    }

    if (!gAgentWearables.isWearableModifiable(item->getUUID()))
    {
        LL_WARNS() << "Cannot modify wearable" << LL_ENDL;
        return;
    }

    S32 shape_count = gAgentWearables.getWearableCount(LLWearableType::WT_SHAPE);
    S32 hair_count = gAgentWearables.getWearableCount(LLWearableType::WT_HAIR);
    S32 eye_count = gAgentWearables.getWearableCount(LLWearableType::WT_EYES);
    S32 skin_count = gAgentWearables.getWearableCount(LLWearableType::WT_SKIN);
    if (!shape_count || !hair_count || !eye_count || !skin_count)
    {
        // Don't let user edit wearables if avatar is cloud due to missing parts.
        // Let user edit wearables if avatar is cloud due to missing textures.
        LL_WARNS() << "Cannot modify wearable. Avatar is cloud and missing parts." << LL_ENDL;
        return;
    }

    const bool disable_camera_switch = LLWearableType::getInstance()->getDisableCameraSwitch(wearable->getType());
    LLPanel* panel = LLFloaterSidePanelContainer::getPanel("appearance");
    LLSidepanelAppearance::editWearable(wearable, panel, disable_camera_switch);
}

// Request editing the item after it gets worn.
void LLAgentWearables::requestEditingWearable(const LLUUID& item_id)
{
    mItemToEdit = gInventory.getLinkedItemID(item_id);
}

// Start editing the item if previously requested.
void LLAgentWearables::editWearableIfRequested(const LLUUID& item_id)
{
    if (mItemToEdit.notNull() &&
        mItemToEdit == gInventory.getLinkedItemID(item_id))
    {
        LLAgentWearables::editWearable(item_id);
        mItemToEdit.setNull();
    }
}

boost::signals2::connection LLAgentWearables::addLoadingStartedCallback(loading_started_callback_t cb)
{
    return mLoadingStartedSignal.connect(cb);
}

boost::signals2::connection LLAgentWearables::addLoadedCallback(loaded_callback_t cb)
{
    return mLoadedSignal.connect(cb);
}

bool LLAgentWearables::changeInProgress() const
{
    return mCOFChangeInProgress;
}

// [SL:KB] - Patch: Appearance-InitialWearablesLoadedCallback | Checked: 2010-08-14 (Catznip-2.1)
boost::signals2::connection LLAgentWearables::addInitialWearablesLoadedCallback(const loaded_callback_t& cb)
{
    return mInitialWearablesLoadedSignal.connect(cb);
}
// [/SL:KB]

void LLAgentWearables::notifyLoadingStarted()
{
    mCOFChangeInProgress = true;
    mCOFChangeTimer.reset();
    mLoadingStartedSignal();
}

void LLAgentWearables::notifyLoadingFinished()
{
    mCOFChangeInProgress = false;
    mLoadedSignal();
}
// EOF
