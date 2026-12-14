/**
 * @file llinventoryfunctions.cpp
 * @brief Implementation of the inventory view and associated stuff.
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

#include "ssnewuiwindowkinds.h" // #703 the native Inventory
#include <utility> // for std::pair<>

#include "llinventoryfunctions.h"
#include "lluploadqueue.h"
#include "llframetimer.h"
#include <memory>

// library includes
#include "llagent.h"
#include "llagentwearables.h"
#include "llcallbacklist.h"
#include "lltimer.h"
#include "lladmissionutil.h"
#include <array>
#include <limits>
#include "llcallingcard.h"
#include "llfloaterreg.h"
#include "llinventorydefines.h"
#include "llsdserialize.h"
#include "llfiltereditor.h"
#include "llspinctrl.h"
#include "llui.h"
#include "message.h"

// newview includes
#include "llappearancemgr.h"
#include "llappviewer.h"
#include "llavataractions.h"
#include "llavatarnamecache.h"
#include "llclipboard.h"
#include "lldirpicker.h"
#include "lldonotdisturbnotificationstorage.h"
#include "llfloatermarketplacelistings.h"
#include "llfloatermeshbulkupload.h"
#include "llfloatermodelpreview.h"
#include "llfloatersidepanelcontainer.h"
#include "llfocusmgr.h"
#include "llfolderview.h"
#include "llgesturemgr.h"
#include "llgiveinventory.h"
#include "lliconctrl.h"
#include "llimview.h"
#include "llinventorybridge.h"
#include "llinventorymodel.h"
#include "llinventorypanel.h"
#include "lllineeditor.h"
#include "llmaterialeditor.h"
#include "llmarketplacenotifications.h"
#include "llmarketplacefunctions.h"
#include "llmenugl.h"
#include "llnotificationsutil.h"
#include "llpanelmaininventory.h"
#include "llpreviewanim.h"
#include "llpreviewgesture.h"
#include "llpreviewnotecard.h"
#include "llpreviewscript.h"
#include "llpreviewsound.h"
#include "llpreviewtexture.h"
#include "llresmgr.h"
#include "slwearablefavorites.h"
#include "llscrollbar.h"
#include "llscrollcontainer.h"
#include "llselectmgr.h"
#include "llsidepanelinventory.h"
#include "lltabcontainer.h"
#include "lltooldraganddrop.h"
#include "lltrans.h"
#include "lluictrlfactory.h"
#include "llviewermenu.h"
#include "llviewermessage.h"
#include "llviewerfoldertype.h"
#include "llviewerobjectlist.h"
#include "llviewermenufile.h"
#include "llviewerregion.h"
#include "llviewerwindow.h"
#include "llvoavatarself.h"
#include "llwearablelist.h"
// [RLVa:KB] - Checked: 2011-05-22 (RLVa-1.3.1a)
#include "rlvactions.h"
#include "rlvlocks.h"
// [/RLVa:KB]
#include "gmdxtoolbarpins.h" // <GMDX> Pin to Toolbar
#include "slacceptdestination.h"

bool LLInventoryState::sWearNewClothing = false;
LLUUID LLInventoryState::sWearNewClothingTransactionID;
std::list<LLUUID> LLInventoryAction::sMarketplaceFolders;
bool LLInventoryAction::sDeleteConfirmationDisplayed = false;

// Helper function : callback to update a folder after inventory action happened in the background
void update_folder_cb(const LLUUID& dest_folder)
{
    LLViewerInventoryCategory* dest_cat = gInventory.getCategory(dest_folder);
    gInventory.updateCategory(dest_cat);
    gInventory.notifyObservers();
}

// Helper function : Count only the copyable items, i.e. skip the stock items (which are no copy)
S32 count_copyable_items(LLInventoryModel::item_array_t& items)
{
    S32 count = 0;
    for (LLInventoryModel::item_array_t::const_iterator it = items.begin(); it != items.end(); ++it)
    {
        LLViewerInventoryItem* item = *it;
        if (item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID(), gAgent.getGroupID()))
        {
            count++;
        }
    }
    return count;
}

// Helper function : Count only the non-copyable items, i.e. the stock items, skip the others
S32 count_stock_items(LLInventoryModel::item_array_t& items)
{
    S32 count = 0;
    for (LLInventoryModel::item_array_t::const_iterator it = items.begin(); it != items.end(); ++it)
    {
        LLViewerInventoryItem* item = *it;
        if (!item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID(), gAgent.getGroupID()))
        {
            count++;
        }
    }
    return count;
}

// Helper function : Count the number of stock folders
S32 count_stock_folders(LLInventoryModel::cat_array_t& categories)
{
    S32 count = 0;
    for (LLInventoryModel::cat_array_t::const_iterator it = categories.begin(); it != categories.end(); ++it)
    {
        LLInventoryCategory* cat = *it;
        if (cat->getPreferredType() == LLFolderType::FT_MARKETPLACE_STOCK)
        {
            count++;
        }
    }
    return count;
}

// Helper funtion : Count the number of items (not folders) in the descending hierarchy
S32 count_descendants_items(const LLUUID& cat_id)
{
    LLInventoryModel::cat_array_t* cat_array;
    LLInventoryModel::item_array_t* item_array;
    gInventory.getDirectDescendentsOf(cat_id,cat_array,item_array);

    S32 count = static_cast<S32>(item_array->size());

    LLInventoryModel::cat_array_t cat_array_copy = *cat_array;
    for (LLInventoryModel::cat_array_t::iterator iter = cat_array_copy.begin(); iter != cat_array_copy.end(); iter++)
    {
        LLViewerInventoryCategory* category = *iter;
        count += count_descendants_items(category->getUUID());
    }

    return count;
}

// Helper function : Returns true if the hierarchy contains nocopy items
bool contains_nocopy_items(const LLUUID& id)
{
    LLInventoryCategory* cat = gInventory.getCategory(id);

    if (cat)
    {
        // Get the content
        LLInventoryModel::cat_array_t* cat_array;
        LLInventoryModel::item_array_t* item_array;
        gInventory.getDirectDescendentsOf(id,cat_array,item_array);

        // Check all the items: returns true upon encountering a nocopy item
        for (LLInventoryModel::item_array_t::iterator iter = item_array->begin(); iter != item_array->end(); iter++)
        {
            LLInventoryItem* item = *iter;
            LLViewerInventoryItem * inv_item = (LLViewerInventoryItem *) item;
            if (!inv_item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID(), gAgent.getGroupID()))
            {
                return true;
            }
        }

        // Check all the sub folders recursively
        for (LLInventoryModel::cat_array_t::iterator iter = cat_array->begin(); iter != cat_array->end(); iter++)
        {
            LLViewerInventoryCategory* cat = *iter;
            if (contains_nocopy_items(cat->getUUID()))
            {
                return true;
            }
        }
    }
    else
    {
        LLInventoryItem* item = gInventory.getItem(id);
        LLViewerInventoryItem * inv_item = (LLViewerInventoryItem *) item;
        if (!inv_item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID(), gAgent.getGroupID()))
        {
            return true;
        }
    }

    // Exit without meeting a nocopy item
    return false;
}

// Generates a string containing the path to the item specified by id.
void append_path(const LLUUID& id, std::string& path)
{
    std::string temp;
    const LLInventoryObject* obj = gInventory.getObject(id);
    LLUUID parent_id;
    if(obj) parent_id = obj->getParentUUID();
    std::string forward_slash("/");
    while(obj)
    {
        obj = gInventory.getCategory(parent_id);
        if(obj)
        {
            temp.assign(forward_slash + obj->getName() + temp);
            parent_id = obj->getParentUUID();
        }
    }
    path.append(temp);
}

// Generates a string containing the path name of the object.
std::string make_path(const LLInventoryObject* object)
{
    std::string path;
    append_path(object->getUUID(), path);
    return path + "/" + object->getName();
}

// Generates a string containing the path name of the object specified by id.
std::string make_inventory_path(const LLUUID& id)
{
    if (LLInventoryObject* object = gInventory.getObject(id))
        return make_path(object);
    return "";
}

// Generates a string containing the path name and id of the object.
std::string make_info(const LLInventoryObject* object)
{
    return "'" + make_path(object) + "' (" + object->getUUID().asString() + ")";
}

// Generates a string containing the path name and id of the object specified by id.
std::string make_inventory_info(const LLUUID& id)
{
    if (LLInventoryObject* object = gInventory.getObject(id))
        return make_info(object);
    return "<Inventory object not found!> (" + id.asString() + ")";
}

void update_marketplace_folder_hierarchy(const LLUUID cat_id)
{
    // When changing the marketplace status of a folder, the only thing that needs to happen is
    // for all observers of the folder to, possibly, change the display label of the folder
    // so that's the only thing we change on the update mask.
    gInventory.addChangedMask(LLInventoryObserver::LABEL, cat_id);

    // Update all descendent folders down
    LLInventoryModel::cat_array_t* cat_array;
    LLInventoryModel::item_array_t* item_array;
    gInventory.getDirectDescendentsOf(cat_id,cat_array,item_array);

    LLInventoryModel::cat_array_t cat_array_copy = *cat_array;
    for (LLInventoryModel::cat_array_t::iterator iter = cat_array_copy.begin(); iter != cat_array_copy.end(); iter++)
    {
        LLInventoryCategory* category = *iter;
        update_marketplace_folder_hierarchy(category->getUUID());
    }
    return;
}

void update_marketplace_category(const LLUUID& cur_uuid, bool perform_consistency_enforcement, bool skip_clear_listing)
{
    // When changing the marketplace status of an item, we usually have to change the status of all
    // folders in the same listing. This is because the display of each folder is affected by the
    // overall status of the whole listing.
    // Consequently, the only way to correctly update an item anywhere in the marketplace is to
    // update the whole listing from its listing root.
    // This is not as bad as it seems as we only update folders, not items, and the folder nesting depth
    // is limited to 4.
    // We also take care of degenerated cases so we don't update all folders in the inventory by mistake.

    if (cur_uuid.isNull()
        || gInventory.getCategory(cur_uuid) == NULL
        || gInventory.getCategory(cur_uuid)->getVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN)
    {
        return;
    }

    // Grab marketplace listing data for this item
    S32 depth = depth_nesting_in_marketplace(cur_uuid);
    if (depth > 0)
    {
        // Retrieve the listing uuid this object is in
        LLUUID listing_uuid = nested_parent_id(cur_uuid, depth);
        LLViewerInventoryCategory* listing_cat = gInventory.getCategory(listing_uuid);
        bool listing_cat_loaded = listing_cat != NULL && listing_cat->getVersion() != LLViewerInventoryCategory::VERSION_UNKNOWN;

        // Verify marketplace data consistency for this listing
        if (perform_consistency_enforcement
            && listing_cat_loaded
            && LLMarketplaceData::instance().isListed(listing_uuid))
        {
            LLUUID version_folder_uuid = LLMarketplaceData::instance().getVersionFolder(listing_uuid);
            S32 version_depth = depth_nesting_in_marketplace(version_folder_uuid);
            if (version_folder_uuid.notNull() && (!gInventory.isObjectDescendentOf(version_folder_uuid, listing_uuid) || (version_depth != 2)))
            {
                LL_INFOS("SLM") << "Unlist and clear version folder as the version folder is not at the right place anymore!!" << LL_ENDL;
                LLMarketplaceData::instance().setVersionFolder(listing_uuid, LLUUID::null,1);
            }
            else if (version_folder_uuid.notNull()
                     && gInventory.isCategoryComplete(version_folder_uuid)
                     && LLMarketplaceData::instance().getActivationState(version_folder_uuid)
                     && (count_descendants_items(version_folder_uuid) == 0)
                     && !LLMarketplaceData::instance().isUpdating(version_folder_uuid,version_depth))
            {
                LL_INFOS("SLM") << "Unlist as the version folder is empty of any item!!" << LL_ENDL;
                LLNotificationsUtil::add("AlertMerchantVersionFolderEmpty");
                LLMarketplaceData::instance().activateListing(listing_uuid, false,1);
            }
        }

        // Check if the count on hand needs to be updated on SLM
        if (perform_consistency_enforcement
            && listing_cat_loaded
            && (compute_stock_count(listing_uuid) != LLMarketplaceData::instance().getCountOnHand(listing_uuid)))
        {
            LLMarketplaceData::instance().updateCountOnHand(listing_uuid,1);
        }
        // Update all descendents starting from the listing root
        update_marketplace_folder_hierarchy(listing_uuid);
    }
    else if (depth == 0)
    {
        // If this is the marketplace listings root itself, update all descendents
        if (gInventory.getCategory(cur_uuid))
        {
            update_marketplace_folder_hierarchy(cur_uuid);
        }
    }
    else
    {
        // If the folder is outside the marketplace listings root, clear its SLM data if needs be
        if (perform_consistency_enforcement && !skip_clear_listing && LLMarketplaceData::instance().isListed(cur_uuid))
        {
            LL_INFOS("SLM") << "Disassociate as the listing folder is not under the marketplace folder anymore!!" << LL_ENDL;
            LLMarketplaceData::instance().clearListing(cur_uuid);
        }
        // Update all descendents if this is a category
        if (gInventory.getCategory(cur_uuid))
        {
            update_marketplace_folder_hierarchy(cur_uuid);
        }
    }

    return;
}

// Iterate through the marketplace and flag for label change all categories that countain a stock folder (i.e. stock folders and embedding folders up the hierarchy)
void update_all_marketplace_count(const LLUUID& cat_id)
{
    // Get all descendent folders down
    LLInventoryModel::cat_array_t* cat_array;
    LLInventoryModel::item_array_t* item_array;
    gInventory.getDirectDescendentsOf(cat_id,cat_array,item_array);

    LLInventoryModel::cat_array_t cat_array_copy = *cat_array;
    for (LLInventoryModel::cat_array_t::iterator iter = cat_array_copy.begin(); iter != cat_array_copy.end(); iter++)
    {
        LLInventoryCategory* category = *iter;
        if (category->getPreferredType() == LLFolderType::FT_MARKETPLACE_STOCK)
        {
            // Listing containing stock folders needs to be updated but not others
            // Note: we take advantage of the fact that stock folder *do not* contain sub folders to avoid a recursive call here
            update_marketplace_category(category->getUUID());
        }
        else
        {
            // Explore the contained folders recursively
            update_all_marketplace_count(category->getUUID());
        }
    }
}

void update_all_marketplace_count()
{
    // Get the marketplace root and launch the recursive exploration
    const LLUUID marketplace_listings_uuid = gInventory.findCategoryUUIDForType(LLFolderType::FT_MARKETPLACE_LISTINGS);
    if (!marketplace_listings_uuid.isNull())
    {
        update_all_marketplace_count(marketplace_listings_uuid);
    }
    return;
}

// These caller states use the existing bounded source table. No secondary
// pending-operation queue or history escapes that table.
namespace InventoryFunctionSource
{
constexpr size_t MAX_IDS = 4096;
constexpr size_t MAX_BYTES = LL_ADMISSION_BYTE_LIMIT / 2;
constexpr size_t NO_REF = (std::numeric_limits<size_t>::max)();
enum class Phase { Ready, Receipt, Received, Complete, Unknown };

void notice(const char* message) noexcept
{
    try { LLSD args; args["MESSAGE"] = message; LLNotificationsUtil::add("GenericAlert", args); }
    catch (...) {}
}
LLAdmission paused(Phase& phase)
{
    if (phase != Phase::Unknown)
    {
        phase = Phase::Unknown;
        notice("Inventory operation paused with its original source retained. Check inventory before repeating an operation with an uncertain result.");
    }
    return LLAdmission::refused(LLAdmission::Code::Unavailable);
}

// Fixed opaque-cookie ownership for the reliable legacy move wire protocol.
// A transport ACK is never used as proof that a folder is empty/deletable.
struct Move
{
    LLUUID id, parent, target, agent, session;
    bool folder = false, restamp = false, delivered = false;
    Phase phase = Phase::Ready;
    F64 deadline = 0.;
};
struct Ack { uintptr_t token = 0; std::weak_ptr<Move> move; };
std::array<Ack, 64>& acknowledgements()
{
    static auto* value = new std::array<Ack, 64>;
    return *value;
}
uintptr_t& nextToken() { static uintptr_t value = 1; return value; }
void discard(uintptr_t token)
{
    for (auto& entry : acknowledgements()) if (entry.token == token) { entry = Ack(); return; }
}
void acknowledged(void** opaque, S32 status)
{
    const auto token = reinterpret_cast<uintptr_t>(opaque);
    for (auto& entry : acknowledgements()) if (token && entry.token == token)
    {
        auto move = entry.move.lock();
        entry = Ack();
        if (!move) return;
        if (status == LL_ERR_NOERR) move->delivered = true;
        if (move->phase != Phase::Receipt) return;
        if (status == LL_ERR_NOERR) move->phase = Phase::Received;
        else { const auto result = paused(move->phase); (void)result; }
        return;
    }
}
LLAdmission moveParent(const std::shared_ptr<Move>& move)
{
    if (move->phase == Phase::Complete) return LLAdmission::admitted();
    if (move->phase == Phase::Unknown) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (move->agent != gAgent.getID() || move->session != gAgent.getSessionID()) return paused(move->phase);
    if (move->phase == Phase::Receipt)
    {
        if (LLFrameTimer::getTotalSeconds() >= move->deadline) return paused(move->phase);
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    auto* object = gInventory.getObject(move->id);
    if (!object || !gInventory.getCategory(move->target)) return paused(move->phase);
    if (move->phase == Phase::Received)
    {
        // One optimistic cache publication after transport delivery. Do not
        // replace other live metadata with the earlier source snapshot.
        move->phase = Phase::Complete;
        try
        {
            if (object->getParentUUID() != move->parent && object->getParentUUID() != move->target)
                return paused(move->phase);
            if (object->getParentUUID() != move->target)
            {
                gInventory.accountForUpdate(LLInventoryModel::LLCategoryUpdate(move->parent, -1));
                gInventory.accountForUpdate(LLInventoryModel::LLCategoryUpdate(move->target, 1, false));
                gInventory.moveObject(move->id, move->target);
                gInventory.notifyObservers();
            }
        }
        catch (...) { return paused(move->phase); }
        return LLAdmission::admitted();
    }
    if (object->getParentUUID() != move->parent) return paused(move->phase);
    if (move->parent == move->target) { move->phase = Phase::Complete; return LLAdmission::admitted(); }
    if (move->folder && (move->id == move->target || gInventory.isObjectDescendentOf(move->target, move->id)))
        return paused(move->phase);
    if (gDisconnected || !gAgent.getRegion() || !gMessageSystem) return LLAdmission::refused(LLAdmission::Code::Closed);
    if (!nextToken()) return LLAdmission::refused(LLAdmission::Code::Busy);
    uintptr_t token = 0;
    for (auto& entry : acknowledgements()) if (!entry.token)
    {
        token = nextToken();
        nextToken() = token == (std::numeric_limits<uintptr_t>::max)() ? 0 : token + 1;
        entry.token = token; entry.move = move; break;
    }
    if (!token) return LLAdmission::refused(LLAdmission::Code::Busy);
    try
    {
        auto& message = gMessageSystem;
        message->newMessageFast(move->folder ? _PREHASH_MoveInventoryFolder : _PREHASH_MoveInventoryItem);
        message->nextBlockFast(_PREHASH_AgentData);
        message->addUUIDFast(_PREHASH_AgentID, move->agent);
        message->addUUIDFast(_PREHASH_SessionID, move->session);
        message->addBOOL("Stamp", move->restamp);
        message->nextBlockFast(_PREHASH_InventoryData);
        if (move->folder)
        { message->addUUIDFast(_PREHASH_FolderID, move->id); message->addUUIDFast(_PREHASH_ParentID, move->target); }
        else
        { message->addUUIDFast(_PREHASH_ItemID, move->id); message->addUUIDFast(_PREHASH_FolderID, move->target); message->addString("NewName", nullptr); }
    }
    catch (const std::bad_alloc&) { discard(token); return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }
    catch (...) { discard(token); return paused(move->phase); }
    move->phase = Phase::Receipt;
    move->deadline = LLFrameTimer::getTotalSeconds() + 300.;
    try
    {
        if (gMessageSystem->sendReliable(gAgent.getRegionHost(), LL_DEFAULT_RELIABLE_RETRIES,
            true, LL_PING_BASED_TIMEOUT_DUMMY, &acknowledged, reinterpret_cast<void**>(token)) <= 0)
        { discard(token); return paused(move->phase); }
    }
    catch (...) { return paused(move->phase); }
    return LLAdmission::refused(LLAdmission::Code::Busy);
}

struct Update
{
    LLUUID id, agent, session;
    std::string name;
    bool favorite = false, rename = false, category = false, delivered = false;
    Phase phase = Phase::Ready;
    F64 deadline = 0.;
    LLPointer<LLInventoryCallback> original, receipt;
};
LLAdmission update(const std::shared_ptr<Update>& state, const std::function<void()>& release)
{
    if (state->phase == Phase::Complete) { release(); return LLAdmission::admitted(); }
    if (state->phase == Phase::Unknown) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (state->agent != gAgent.getID() || state->session != gAgent.getSessionID()) return paused(state->phase);
    if (state->phase == Phase::Receipt)
    {
        if (LLFrameTimer::getTotalSeconds() >= state->deadline) return paused(state->phase);
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    auto* object = gInventory.getObject(state->id);
    if (!object || (state->rename && !get_is_category_renameable(&gInventory, state->id))) return paused(state->phase);
    LLSD body;
    if (state->rename) body["name"] = state->name;
    else body["favorite"] = state->favorite ? LLSD().with("toggled", true) : LLSD();
    if (!state->receipt)
        state->receipt = new LLBoostFuncInventoryCallback([weak = std::weak_ptr<Update>(state)](const LLUUID& id)
        {
            auto current = weak.lock();
            if (!current || current->delivered || (id.notNull() && id != current->id)) return;
            current->delivered = true;
            // UPDATEITEM may return null on success as well as failure. Preserve
            // the legacy callback value once, but never manufacture success or
            // authorize replay from that ambiguous value.
            auto* object = gInventory.getObject(current->id);
            const bool known = object && (id.isNull() || id == current->id)
                && (current->rename ? object->getName() == current->name : object->getIsFavorite() == current->favorite);
            current->phase = known ? Phase::Complete : Phase::Unknown;
            try { if (current->original) current->original->fire(id); }
            catch (...) { current->phase = Phase::Unknown; }
        });
    state->phase = Phase::Receipt;
    state->deadline = LLFrameTimer::getTotalSeconds() + 300.;
    LLAdmission result = LLAdmission::refused(LLAdmission::Code::Unavailable);
    try { result = state->category ? update_inventory_category(state->id, body, state->receipt)
                                  : update_inventory_item(state->id, body, state->receipt); }
    catch (...) { return paused(state->phase); }
    if (!result.accepted())
    {
        if (state->phase != Phase::Receipt) return paused(state->phase);
        state->phase = Phase::Ready;
        return result;
    }
    return LLAdmission::refused(LLAdmission::Code::Busy);
}
LLAdmission queueUpdate(LLInventoryModel* model, const LLUUID& id, const std::string& name,
    bool rename, bool favorite, const LLPointer<LLInventoryCallback>& callback, size_t retainedCallbackBytes = 0) try
{
    if (model != &gInventory || !model->getObject(id)) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (name.capacity() + 1 > MAX_BYTES) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    auto state = std::make_shared<Update>();
    state->id = id; state->agent = gAgent.getID(); state->session = gAgent.getSessionID();
    state->name = name; state->rename = rename; state->favorite = favorite;
    state->category = model->getCategory(id) != nullptr; state->original = callback;
    LLUploadQueue::Job job;
    job.mName = "Inventory field update";
    const size_t bytes = sizeof(Update) + state->name.capacity() + 1 + 4096;
    if (bytes > MAX_BYTES || retainedCallbackBytes > MAX_BYTES - bytes)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    job.mRetainedBytes = bytes + retainedCallbackBytes;
    job.mAfter = [state](std::function<void()> release)
    {
        try { return update(state, release); }
        catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }
    };
    return LLUploadQueue::instance().submit(job);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

struct Subfolder
{
    LLUUID parent, created, agent, session;
    std::string name;
    uuid_vec_t ids;
    std::vector<LLUUID> parents;
    size_t cursor = 0;
    Phase phase = Phase::Ready;
    F64 deadline = 0.;
    inventory_func_type receipt;
    std::shared_ptr<Move> move;
};
LLAdmission subfolder(const std::shared_ptr<Subfolder>& state, const std::function<void()>& release)
{
    if (state->phase == Phase::Unknown) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (state->agent != gAgent.getID() || state->session != gAgent.getSessionID()) return paused(state->phase);
    if (state->phase == Phase::Receipt)
    {
        if (LLFrameTimer::getTotalSeconds() >= state->deadline) return paused(state->phase);
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    if (state->created.isNull())
    {
        if (!state->receipt) state->receipt = [weak = std::weak_ptr<Subfolder>(state)](const LLUUID& id)
        {
            auto current = weak.lock();
            if (!current || current->created.notNull()
                || (current->phase != Phase::Receipt && current->phase != Phase::Unknown)) return;
            const bool was_unknown = current->phase == Phase::Unknown;
            auto* category = gInventory.getCategory(id);
            if (id.isNull() || !category || category->getParentUUID() != current->parent)
            { const auto result = paused(current->phase); (void)result; return; }
            current->created = id;
            current->phase = was_unknown ? Phase::Unknown : Phase::Ready;
        };
        state->phase = Phase::Receipt;
        state->deadline = LLFrameTimer::getTotalSeconds() + 300.;
        LLAdmission result = LLAdmission::refused(LLAdmission::Code::Unavailable);
        try { result = gInventory.createNewCategory(state->parent, LLFolderType::FT_NONE, state->name, state->receipt); }
        catch (...) { return paused(state->phase); }
        if (!result.accepted())
        {
            if (state->phase != Phase::Receipt) return paused(state->phase);
            state->phase = Phase::Ready; return result;
        }
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    if (state->cursor == state->ids.size()) { release(); return LLAdmission::admitted(); }
    if (!state->move)
    {
        auto move = std::make_shared<Move>();
        move->id = state->ids[state->cursor]; move->parent = state->parents[state->cursor];
        move->target = state->created; move->agent = state->agent; move->session = state->session;
        move->folder = gInventory.getCategory(move->id) != nullptr;
        if (move->folder && LLFolderType::lookupIsProtectedType(gInventory.getCategory(move->id)->getPreferredType()))
            return paused(state->phase);
        state->move = std::move(move);
    }
    const auto result = moveParent(state->move);
    if (result.accepted()) { ++state->cursor; state->move.reset(); return LLAdmission::refused(LLAdmission::Code::Busy); }
    return result;
}
LLAdmission queueSubfolder(const uuid_vec_t& ids, const std::string& name) try
{
    if (ids.empty() || ids.size() > MAX_IDS || name.capacity() + 1 > MAX_BYTES)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    auto state = std::make_shared<Subfolder>();
    state->agent = gAgent.getID(); state->session = gAgent.getSessionID(); state->name = name;
    state->ids.reserve(ids.size()); state->parents.reserve(ids.size());
    for (const auto& id : ids)
    {
        auto* object = gInventory.getObject(id);
        if (!object) return LLAdmission::refused(LLAdmission::Code::Unavailable);
        if (std::find(state->ids.begin(), state->ids.end(), id) != state->ids.end())
            return LLAdmission::refused(LLAdmission::Code::Unavailable);
        state->ids.push_back(id); state->parents.push_back(object->getParentUUID());
    }
    state->parent = state->parents.front();
    const size_t bytes = sizeof(Subfolder) + state->name.capacity() + 1
        + state->ids.capacity() * sizeof(LLUUID) + state->parents.capacity() * sizeof(LLUUID) + 4096;
    if (bytes > MAX_BYTES) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    LLUploadQueue::Job job; job.mName = "Move selection to new folder"; job.mRetainedBytes = bytes;
    job.mAfter = [state](std::function<void()> release)
    {
        try { return subfolder(state, release); }
        catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }
    };
    return LLUploadQueue::instance().submit(job);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }
}

//void rename_category(LLInventoryModel* model, const LLUUID& cat_id, const std::string& new_name)
// [RLVa:KB] - Checked: RLVa-2.3 (Give-to-#RLV)
void rename_category(LLInventoryModel* model, const LLUUID& cat_id, const std::string& new_name, LLPointer<LLInventoryCallback> cb, size_t retainedCallbackBytes)
// [/RLVa:KB]
{
    LLViewerInventoryCategory* cat;

    if (!model ||
        !get_is_category_renameable(model, cat_id) ||
        (cat = model->getCategory(cat_id)) == NULL ||
        cat->getName() == new_name)
    {
        return;
    }

    const auto admission = InventoryFunctionSource::queueUpdate(model, cat_id, new_name, true, false, cb, retainedCallbackBytes);
    if (!admission.accepted()) inventory_operation_admitted(admission);
}

// #353: per-object callback of a folder copy. Like update_folder_cb() but without the
// notifyObservers() per copied object: the reply handlers that fire it already notify,
// and LLAppViewer::idle() -> idleNotifyObservers() flushes the folder change this frame.
static void copy_folder_cb(const LLUUID& dest_folder)
{
    static LLCachedControl<bool> defer_notify(gSavedSettings, "SLInventoryCopyDeferNotify", true);
    if (!defer_notify)
    {
        update_folder_cb(dest_folder);
        return;
    }
    LLViewerInventoryCategory* dest_cat = gInventory.getCategory(dest_folder);
    gInventory.updateCategory(dest_cat);
}

void copy_cb(const LLUUID& dest_folder, const LLUUID& root_id)
{
    // Decrement the count in root_id since that one item won't be copied over
    LLMarketplaceData::instance().decrementValidationWaiting(root_id);
    copy_folder_cb(dest_folder);
};

// Source ownership for a recursive copy. The model tree is snapshotted before
// admission; callbacks retain only generation/index values, never raw category
// pointers. This replaces the recursive producer, not the transport or UDP path.
class LLInventoryFolderCopySource;
class LLFolderCopyLinkResult : public LLInventoryCallback
{
public:
    LLFolderCopyLinkResult(U64 token, size_t first, size_t count)
        : mToken(token), mFirst(first), mCount(count) {}
    ~LLFolderCopyLinkResult() override;
    void arm() noexcept { mAdmitted = true; }
    void fire(const LLUUID& id) override
    {
        if (id.isNull() || mReceived == mCount) return;
        for (size_t index = 0; index < mReceived; ++index) if (mIDs[index] == id) return;
        mIDs[mReceived++] = id;
    }
private:
    U64 mToken;
    size_t mFirst, mCount, mReceived = 0;
    bool mAdmitted = false;
    std::array<LLUUID, 100> mIDs;
};

class LLInventoryFolderCopySource
{
public:
    static constexpr size_t MAX_SOURCES = 16;
    static constexpr size_t MAX_IDS = 65536;
    static constexpr size_t MAX_BYTES = 8 * 1024 * 1024;
    static constexpr size_t ROOT = std::numeric_limits<size_t>::max();
    static constexpr size_t STEPS_PER_IDLE = 32;
    struct Folder
    {
        LLUUID source, destination, thumbnail;
        std::string name;
        size_t parent = ROOT, begin = 0, end = 0;
        LLFolderType::EType type = LLFolderType::FT_NONE;
        bool admitted = false, completed = false;
    };
    struct Item
    {
        LLUUID source, owner, linked;
        size_t folder = 0, callback_bytes = 0;
        bool link = false, copyable = false, completed = false, legacy_attempted = false;
    };
    struct Job
    {
        LLUUID source, destination, root_copy, agent;
        std::vector<Folder> folders;
        std::vector<Item> items;
        std::vector<LLUUID> seen;
        size_t seen_count = 0;
        inventory_func_type callback;
        LLPointer<LLInventoryCallback> object_callback;
        LLPointer<LLInventoryCallback> current_callback;
        LLInventoryObject::const_object_list_t targets;
        size_t folder = 0, item = 0, charge = sizeof(Job), extra = 0;
        size_t chunk_count = 0, current_callback_bytes = 0, terminals = 0, reclaim = 0;
        U64 token = 0;
        F64 next = 0;
        unsigned deferrals = 0;
        size_t batch_size = 50;
        bool move_no_copy = false, batch_links = true, waiting_initialized = false;
        bool callback_fired = false, paused = false, unknown = false, running = false;
        bool existing = false, preserve_type = false;
    };

    struct Outcome
    {
        bool local = false;
        LLAdmission result = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    };
    static Outcome progress() { return {true, LLAdmission::refused(LLAdmission::Code::Unavailable)}; }

    static LLAdmission start(LLInventoryModel* model, const LLUUID& source, const LLUUID& destination,
        const LLUUID& root_copy, bool move_no_copy, const inventory_func_type& callback,
        const LLPointer<LLInventoryCallback>& object_callback, bool preserve_type, bool existing = false) try
    {
        if (!alive()) return LLAdmission::refused(LLAdmission::Code::Closed);
        if (model != &gInventory || source.isNull()) return refuse(LLAdmission::Code::Unavailable);
        if (gDisconnected || LLApp::isExiting()) return refuse(LLAdmission::Code::Closed);
        for (auto& job : sources())
        {
            if (!job || job->source != source || job->destination != destination
                || job->root_copy != root_copy || job->move_no_copy != move_no_copy
                || job->existing != existing || job->preserve_type != preserve_type) continue;
            if (job->unknown)
            {
                alert("Folder copy has an uncertain server result. Its remaining source is retained; the write is not resubmitted.");
                return LLAdmission::refused(LLAdmission::Code::Busy);
            }
            if (!job->paused) return refuse(LLAdmission::Code::Busy);
            job->paused = false;
            job->deferrals = 0;
            job->next = 0;
            return LLAdmission::admitted();
        }
        auto free = sources().end();
        for (auto it = sources().begin(); it != sources().end(); ++it) if (!*it) { free = it; break; }
        if (free == sources().end()) return refuse(LLAdmission::Code::Busy);
        auto job = std::make_unique<Job>();
        job->source = source;
        job->destination = destination;
        job->root_copy = root_copy;
        job->agent = gAgent.getID();
        job->move_no_copy = move_no_copy;
        job->existing = existing;
        job->preserve_type = preserve_type;
        static LLCachedControl<bool> batch_links(gSavedSettings, "SLInventoryCopyBatchLinks", true);
        static LLCachedControl<U32> batch_size(gSavedSettings, "SLInventoryCopyLinkBatchSize", 50);
        job->batch_links = batch_links;
        job->batch_size = llclamp((U32)batch_size, 1U, 100U);
        const auto result = snapshot(*job, preserve_type, existing);
        if (!result.accepted()) return refuse(result.code());
        const size_t seen_bytes = job->seen.capacity() * sizeof(LLUUID);
        std::vector<LLUUID>().swap(job->seen);
        job->charge -= seen_bytes;
        // Copy callbacks only after all bounded source storage can be retained.
        job->callback = callback;
        job->object_callback = object_callback;
        if (!registered()) { gIdleCallbacks.addFunction(pump, nullptr); registered() = true; }
        job->token = ++generation();
        retainedBytes() += job->charge;
        *free = std::move(job);
        // Accepted here transfers the whole recursive intent to this bounded
        // source owner. Individual writes still need their own real admission.
        return LLAdmission::admitted();
    }
    catch (const std::bad_alloc&) { return refuse(LLAdmission::Code::AllocationDeferred); }

    static void folderDone(U64 token, size_t index, const LLUUID& id) noexcept
    {
        auto job = find(token);
        if (!job || index >= job->folders.size() || job->folders[index].completed) return;
        auto& folder = job->folders[index];
        folder.destination = id;
        folder.completed = true;
        --job->terminals;
        if (id.isNull())
        {
            job->unknown = job->paused = true;
            alert("Folder creation returned no confirmed ID. Copy source is retained; do not repeat an uncertain write.");
        }
    }

    static void itemDone(U64 token, size_t index, const LLUUID&) noexcept
    {
        auto job = find(token);
        if (!job || index >= job->items.size() || job->items[index].completed) return;
        auto& item = job->items[index];
        item.completed = true;
        --job->terminals;
        const bool running = job->running;
        job->running = true;
        try
        {
            if (!gDisconnected && !LLApp::isExiting())
            {
                if (job->root_copy.isNull() && job->waiting_initialized)
                    LLMarketplaceData::instance().decrementValidationWaiting(job->folders[0].destination);
                copy_folder_cb(job->folders[item.folder].destination);
            }
        }
        catch (const std::bad_alloc&) { alert("Folder copy model refresh deferred; admitted writes will not be repeated."); }
        job->running = running;
    }

    static void batchDone(U64 token, size_t first, size_t count, size_t received) noexcept
    {
        auto job = find(token);
        if (!job || first >= job->items.size() || job->items[first].completed) return;
        const bool running = job->running;
        job->running = true;
        for (size_t index = first; index < first + count && index < job->items.size(); ++index)
            itemDone(token, index, LLUUID::null);
        if (received < count)
        {
            try
            {
                LLSD args;
                args["MISSING"] = (S32)(count - received);
                args["TOTAL"] = (S32)count;
                LLNotificationsUtil::add("SLInventoryCopyLinksIncomplete", args);
            }
            catch (const std::bad_alloc&) { alert("Folder link copy completed with missing replies; no writes are retried."); }
        }
        job->running = running;
    }

    static void respond(U64 token, bool resume) noexcept
    {
        auto job = find(token);
        if (!job || job->running || job->unknown) return;
        job->paused = !resume;
        job->deferrals = 0;
        job->next = 0;
    }

    static void pump(void*) noexcept
    {
        if (!alive() || LLApp::isExiting()) return;
        for (size_t iteration = 0; iteration < STEPS_PER_IDLE; ++iteration)
        for (auto& slot : sources())
        {
            if (!slot || slot->running) continue;
            Job& job = *slot;
            // Callback credit remains charged until a later pump, after the
            // terminal callback stack has released its captures. Reclaim only
            // a bounded contiguous completed prefix; out-of-order replies keep
            // conservative credit rather than growing a completion queue.
            for (size_t count = 0; count < 128 && job.reclaim < job.items.size()
                && job.items[job.reclaim].completed; ++count, ++job.reclaim)
            {
                auto& completed = job.items[job.reclaim];
                job.charge -= completed.callback_bytes;
                retainedBytes() -= completed.callback_bytes;
                completed.callback_bytes = 0;
            }
            if (!gDisconnected && !LLApp::isExiting() && job.folders[0].completed
                && job.folders[0].destination.notNull() && !job.waiting_initialized
                && !job.paused && !job.unknown && job.next <= LLTimer::getTotalSeconds())
            {
                job.running = true;
                try
                {
                    if (job.root_copy.isNull())
                        LLMarketplaceData::instance().setValidationWaiting(job.folders[0].destination, (S32)job.items.size());
                    gInventory.notifyObservers();
                    job.waiting_initialized = true;
                }
                catch (const std::bad_alloc&)
                {
                    job.running = false;
                    if (++job.deferrals < 3) job.next = LLTimer::getTotalSeconds() + 0.1;
                    else { job.paused = true; prompt(job.token); }
                    continue;
                }
                job.running = false;
            }
            if (job.folders[0].completed && !job.callback_fired
                && (job.folders[0].destination.isNull() || job.waiting_initialized))
            {
                job.callback_fired = true;
                job.running = true;
                try
                {
                    if (job.callback) job.callback(job.folders[0].destination);
                    if (job.object_callback) job.object_callback->fire(job.folders[0].destination);
                }
                catch (const std::bad_alloc&) { alert("Folder-copy completion display deferred; source ownership is unchanged."); }
                job.running = false;
            }
            if (job.paused || job.unknown || job.next > LLTimer::getTotalSeconds()) continue;
            if (job.agent != gAgent.getID() || gDisconnected || LLApp::isExiting())
            {
                job.paused = true;
                prompt(job.token);
                continue;
            }
            job.running = true;
            Outcome outcome;
            try { outcome = step(job); }
            catch (const std::bad_alloc&) {}
            job.running = false;
            const auto result = outcome.result;
            if (!outcome.local && !result.accepted())
            {
                if (result.retryLater() && ++job.deferrals < 3)
                    job.next = LLTimer::getTotalSeconds() + 0.1;
                else { job.paused = true; prompt(job.token); }
            }
            else job.deferrals = 0;
            if (job.folder == job.folders.size() && job.terminals == 0 && job.reclaim == job.items.size())
            {
                retainedBytes() -= job.charge;
                auto completed = std::move(slot);
            }
        }
        bool retained = false;
        for (const auto& job : sources()) retained = retained || bool(job);
        if (!retained && registered()) { gIdleCallbacks.deleteFunction(pump, nullptr); registered() = false; }
    }

private:
    static bool& alive() { static bool value = true; return value; }
    struct Registry
    {
        std::array<std::unique_ptr<Job>, MAX_SOURCES> slots;
        ~Registry() { alive() = false; }
    };
    static std::array<std::unique_ptr<Job>, MAX_SOURCES>& sources()
    { static Registry value; return value.slots; }
    static size_t& retainedBytes() { static size_t bytes = 0; return bytes; }
    static U64& generation() { static U64 value = 0; return value; }
    static bool& registered() { static bool value = false; return value; }
    static Job* find(U64 token) noexcept
    { if (!alive()) return nullptr; for (auto& job : sources()) if (job && job->token == token) return job.get(); return nullptr; }
    static bool fits(const Job& job, size_t bytes)
    { return bytes <= MAX_BYTES && job.charge <= MAX_BYTES - bytes && retainedBytes() <= MAX_BYTES - job.charge - bytes; }
    template<class T> static bool append(Job& job, std::vector<T>& values, T&& value)
    {
        if (job.folders.size() + job.items.size() >= MAX_IDS) return false;
        if (values.size() == values.capacity())
        {
            const size_t next = llmin(MAX_IDS, llmax(size_t(16), values.capacity() * 2));
            if (!fits(job, next * sizeof(T))) return false; // includes transient old+new allocation
            const size_t previous = values.capacity();
            values.reserve(next);
            job.charge += (values.capacity() - previous) * sizeof(T);
        }
        values.push_back(std::move(value));
        return true;
    }
    static bool mark(Job& job, const LLUUID& id)
    {
        if (job.seen.empty() || (job.seen_count + 1) * 2 > job.seen.size())
        {
            const size_t next = job.seen.empty() ? 16 : job.seen.size() * 2;
            if (next > MAX_IDS * 2 || !fits(job, next * sizeof(LLUUID))) throw TooLarge();
            std::vector<LLUUID> table(next);
            for (const auto& previous : job.seen)
            {
                if (previous.isNull()) continue;
                size_t position = std::hash<LLUUID>{}(previous) & (next - 1);
                while (table[position].notNull()) position = (position + 1) & (next - 1);
                table[position] = previous;
            }
            const size_t before = job.seen.capacity();
            job.seen.swap(table);
            job.charge += (job.seen.capacity() - before) * sizeof(LLUUID);
        }
        size_t position = std::hash<LLUUID>{}(id) & (job.seen.size() - 1);
        for (size_t probes = 0; probes < job.seen.size(); ++probes)
        {
            if (job.seen[position] == id) return false;
            if (job.seen[position].isNull())
            { job.seen[position] = id; ++job.seen_count; return true; }
            position = (position + 1) & (job.seen.size() - 1);
        }
        throw TooLarge();
    }
    struct TooLarge {};
    static LLAdmission snapshot(Job& job, bool preserve_type, bool existing) try
    {
        auto root = gInventory.getCategory(job.source);
        if (!root || root->getVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN)
            return LLAdmission::refused(LLAdmission::Code::Unavailable);
        Folder first;
        first.source = job.source;
        first.name = root->getName();
        first.thumbnail = root->getThumbnailUUID();
        if (preserve_type && root->getPreferredType() == LLFolderType::FT_OUTFIT) first.type = LLFolderType::FT_OUTFIT;
        if (!fits(job, first.name.capacity() + 1)) throw TooLarge();
        job.charge += first.name.capacity() + 1;
        if (!append(job, job.folders, std::move(first))) throw TooLarge();
        mark(job, job.source);
        for (size_t index = 0; index < job.folders.size(); ++index)
        {
            const LLUUID id = job.folders[index].source;
            const auto category = gInventory.getCategory(id);
            if (!category || category->getVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN)
                return LLAdmission::refused(LLAdmission::Code::Unavailable);
            LLInventoryModel::cat_array_t* folders = nullptr;
            LLInventoryModel::item_array_t* items = nullptr;
            gInventory.getDirectDescendentsOf(id, folders, items);
            if (!folders || !items || folders->size() > MAX_IDS || items->size() > MAX_IDS) throw TooLarge();
            job.folders[index].begin = job.items.size();
            // Preserve the previous batch-links behavior: ordinary copies first,
            // links after them when batching is enabled. No producer runs here.
            const unsigned passes = job.batch_links ? 2 : 1;
            for (unsigned pass = 0; pass < passes; ++pass)
                for (const auto& source : *items)
                {
                    const bool link = source->getIsLinkType();
                    if (job.batch_links && link != (pass == 1)) continue;
                    Item item;
                    item.source = source->getUUID();
                    item.owner = source->getPermissions().getOwner();
                    item.linked = source->getLinkedUUID();
                    item.folder = index;
                    item.link = link;
                    item.copyable = source->getPermissions().allowOperationBy(PERM_COPY, job.agent, gAgent.getGroupID());
                    if (!append(job, job.items, std::move(item))) throw TooLarge();
                }
            job.folders[index].end = job.items.size();
            for (const auto& source : *folders)
            {
                const LLUUID child = source->getUUID();
                if (child.isNull() || child == job.root_copy || !mark(job, child)) continue;
                Folder folder;
                folder.source = child;
                folder.parent = index;
                folder.name = source->getName();
                folder.thumbnail = source->getThumbnailUUID();
                if (source->getPreferredType() == LLFolderType::FT_OUTFIT) folder.type = LLFolderType::FT_OUTFIT;
                if (!fits(job, folder.name.capacity() + 1)) throw TooLarge();
                job.charge += folder.name.capacity() + 1;
                if (!append(job, job.folders, std::move(folder))) throw TooLarge();
            }
        }
        job.terminals = job.folders.size() + job.items.size();
        if (existing)
        {
            job.folders[0].destination = job.destination;
            job.folders[0].admitted = job.folders[0].completed = true;
            --job.terminals;
        }
        return LLAdmission::admitted();
    }
    catch (const TooLarge&) { return LLAdmission::refused(LLAdmission::Code::TooLarge); }

    static void charge(Job& job, size_t bytes)
    { job.charge += bytes; retainedBytes() += bytes; }
    static Outcome step(Job& job)
    {
        if (job.folder == job.folders.size()) return progress();
        auto& folder = job.folders[job.folder];
        if (!folder.admitted)
        {
            const LLUUID parent = folder.parent == ROOT ? job.destination : job.folders[folder.parent].destination;
            inventory_func_type callback = [token = job.token, index = job.folder](const LLUUID& id) { folderDone(token, index, id); };
            const auto result = gInventory.createNewCategory(parent, folder.type, folder.name, callback, folder.thumbnail);
            if (result.accepted()) folder.admitted = true;
            return {false, result};
        }
        if (!folder.completed) return progress();
        if (!job.waiting_initialized) return progress();
        if (job.item < folder.begin) job.item = folder.begin;
        if (job.item == folder.end) { ++job.folder; return progress(); }
        auto& item = job.items[job.item];
        if (!item.link && !item.copyable)
        {
            // Preserve the existing one-time UDP move path; it has no HTTP
            // admission result. An exception after entry is uncertain, not a
            // reason to call it again.
            if (job.move_no_copy && !item.legacy_attempted)
            {
                auto source = gInventory.getItem(item.source);
                if (!source) return {false, LLAdmission::refused(LLAdmission::Code::Unavailable)};
                item.legacy_attempted = true;
                try { gInventory.changeItemParent(source, folder.destination, true); }
                catch (const std::bad_alloc&)
                {
                    job.unknown = job.paused = true;
                    alert("Legacy inventory move has an uncertain local outcome. Copy source retained; move is not repeated.");
                    return progress();
                }
            }
            itemDone(job.token, job.item, LLUUID::null);
            ++job.item;
            return progress();
        }
        if (!job.current_callback)
        {
            job.chunk_count = 1;
            if (item.link && job.batch_links)
                while (job.chunk_count < job.batch_size && job.item + job.chunk_count < folder.end
                    && job.items[job.item + job.chunk_count].link) ++job.chunk_count;
            const size_t bytes = item.link ? sizeof(LLFolderCopyLinkResult) : sizeof(LLBoostFuncInventoryCallback) + 256;
            if (!fitsActive(job, bytes)) return {false, LLAdmission::refused(LLAdmission::Code::TooLarge)};
            LLPointer<LLInventoryCallback> callback;
            if (item.link) callback = new LLFolderCopyLinkResult(job.token, job.item, job.chunk_count);
            else callback = new LLBoostFuncInventoryCallback([token = job.token, index = job.item](const LLUUID& id) { itemDone(token, index, id); });
            job.current_callback = callback;
            job.current_callback_bytes = bytes;
            charge(job, bytes);
        }
        if (item.link)
        {
            while (job.targets.size() < job.chunk_count)
            {
                const auto& next = job.items[job.item + job.targets.size()];
                LLConstPointer<LLInventoryObject> target = gInventory.getObject(next.linked);
                if (!target) return {false, LLAdmission::refused(LLAdmission::Code::Unavailable)};
                LLConstPointer<LLInventoryObject> copy;
                size_t bytes;
                if (auto source = dynamic_cast<const LLViewerInventoryItem*>(target.get()))
                {
                    bytes = 128 + sizeof(LLViewerInventoryItem) + llAdmissionPayloadBytes(source->asLLSD());
                    if (!fitsActive(job, bytes)) return {false, LLAdmission::refused(LLAdmission::Code::TooLarge)};
                    copy = new LLViewerInventoryItem(source);
                }
                else if (auto source = dynamic_cast<const LLViewerInventoryCategory*>(target.get()))
                {
                    bytes = 128 + sizeof(LLViewerInventoryCategory) + llAdmissionPayloadBytes(source->asLLSD());
                    if (!fitsActive(job, bytes)) return {false, LLAdmission::refused(LLAdmission::Code::TooLarge)};
                    copy = new LLViewerInventoryCategory(source);
                }
                else return {false, LLAdmission::refused(LLAdmission::Code::Unsupported)};
                job.targets.push_back(copy);
                job.extra += bytes;
                charge(job, bytes);
            }
        }
        const auto result = item.link
            ? link_inventory_array(folder.destination, job.targets, job.current_callback)
            : copy_inventory_item(job.agent, item.owner, item.source, folder.destination, std::string(), job.current_callback);
        if (!result.accepted()) return {false, result};
        item.callback_bytes = job.current_callback_bytes;
        job.current_callback_bytes = 0;
        job.item += job.chunk_count; // commit accepted prefix before any callback/destructor
        if (item.link) static_cast<LLFolderCopyLinkResult*>(job.current_callback.get())->arm();
        job.current_callback = nullptr;
        job.targets.clear();
        job.charge -= job.extra;
        retainedBytes() -= job.extra;
        job.extra = 0;
        return {false, result};
    }
    static bool fitsActive(const Job&, size_t bytes)
    { return bytes <= MAX_BYTES && retainedBytes() <= MAX_BYTES - bytes; }
    static void alert(const char* message) noexcept
    {
        try { LLSD args; args["MESSAGE"] = message; LLNotificationsUtil::add("GenericAlert", args); }
        catch (const std::bad_alloc&)
        {
            try { LL_WARNS("Inventory") << "Folder copy source retained or not admitted; notification deferred" << LL_ENDL; }
            catch (const std::bad_alloc&) {}
        }
    }
    static LLAdmission refuse(LLAdmission::Code code)
    {
        alert(code == LLAdmission::Code::TooLarge
            ? "Folder copy not submitted: TooLarge. Source selection and callbacks are unchanged."
            : "Folder copy not submitted. Source selection and callbacks are unchanged; try again after local capacity is available.");
        return LLAdmission::refused(code);
    }
    static void prompt(U64 token) noexcept
    {
        try
        {
            LLSD args;
            args["MESSAGE"] = "Folder copy paused before a local submission. Source and callbacks are retained. Yes resumes only unsent entries; Cancel keeps the original draft paused.";
            LLNotificationsUtil::add("GenericAlertYesCancel", args, LLSD(),
                [token](const LLSD& notification, const LLSD& response)
                { respond(token, LLNotificationsUtil::getSelectedOption(notification, response) == 0); return false; });
        }
        catch (const std::bad_alloc&) { alert("Folder copy paused; source retained. Reopen the same copy action to resume."); }
    }
};

LLFolderCopyLinkResult::~LLFolderCopyLinkResult()
{
    if (mAdmitted) LLInventoryFolderCopySource::batchDone(mToken, mFirst, mCount, mReceived);
}

LLAdmission copy_inventory_category(LLInventoryModel* model, const LLViewerInventoryCategory* cat,
    const LLUUID& parent, const LLUUID& root_copy, bool move_no_copy)
{
    return LLInventoryFolderCopySource::start(model, cat ? cat->getUUID() : LLUUID::null,
        parent, root_copy, move_no_copy, inventory_func_type(), LLPointer<LLInventoryCallback>(), true);
}

LLAdmission copy_inventory_category(LLInventoryModel* model, const LLViewerInventoryCategory* cat,
    const LLUUID& parent, const LLUUID& root_copy, bool move_no_copy, const inventory_func_type& callback)
{
    return LLInventoryFolderCopySource::start(model, cat ? cat->getUUID() : LLUUID::null,
        parent, root_copy, move_no_copy, callback, LLPointer<LLInventoryCallback>(), false);
}

LLAdmission copy_inventory_category(LLInventoryModel* model, const LLViewerInventoryCategory* cat,
    const LLUUID& parent, const LLUUID& root_copy, bool move_no_copy, const LLPointer<LLInventoryCallback>& callback)
{
    return LLInventoryFolderCopySource::start(model, cat ? cat->getUUID() : LLUUID::null,
        parent, root_copy, move_no_copy, inventory_func_type(), callback, false);
}

LLAdmission copy_inventory_category_content(const LLUUID& destination, LLInventoryModel* model,
    const LLViewerInventoryCategory* cat, const LLUUID& root_copy, bool move_no_copy)
{
    return LLInventoryFolderCopySource::start(model, cat ? cat->getUUID() : LLUUID::null,
        destination, root_copy, move_no_copy, inventory_func_type(), LLPointer<LLInventoryCallback>(), true, true);
}



class LLInventoryCollectAllItems : public LLInventoryCollectFunctor
{
public:
    virtual bool operator()(LLInventoryCategory* cat, LLInventoryItem* item)
    {
        return true;
    }
};

bool get_is_parent_to_worn_item(const LLUUID& id)
{
    const LLViewerInventoryCategory* cat = gInventory.getCategory(id);
    if (!cat)
    {
        return false;
    }

    LLInventoryModel::cat_array_t cats;
    LLInventoryModel::item_array_t items;
    LLInventoryCollectAllItems collect_all;
    gInventory.collectDescendentsIf(LLAppearanceMgr::instance().getCOF(), cats, items, LLInventoryModel::EXCLUDE_TRASH, collect_all);

    for (LLInventoryModel::item_array_t::const_iterator it = items.begin(); it != items.end(); ++it)
    {
        const LLViewerInventoryItem * const item = *it;

        llassert(item->getIsLinkType());

        LLUUID linked_id = item->getLinkedUUID();
        const LLViewerInventoryItem * const linked_item = gInventory.getItem(linked_id);

        if (linked_item)
        {
            LLUUID parent_id = linked_item->getParentUUID();

            while (!parent_id.isNull())
            {
                LLInventoryCategory * parent_cat = gInventory.getCategory(parent_id);

                if (cat == parent_cat)
                {
                    return true;
                }

                parent_id = parent_cat->getParentUUID();
            }
        }
    }

    return false;
}

bool get_is_item_worn(const LLUUID& id, const LLViewerInventoryItem* item)
{
    if (!item)
        return false;

    if (item->getIsLinkType() && !gInventory.getItem(item->getLinkedUUID()))
    {
        return false;
    }

    // Consider the item as worn if it has links in COF.
// [SL:KB] - The code below causes problems across the board so it really just needs to go
//  if (LLAppearanceMgr::instance().isLinkedInCOF(id))
//  {
//      return true;
//  }

    switch(item->getType())
    {
        case LLAssetType::AT_OBJECT:
        {
            if (isAgentAvatarValid() && gAgentAvatarp->isWearingAttachment(item->getLinkedUUID()))
                return true;
            break;
        }
        case LLAssetType::AT_BODYPART:
        case LLAssetType::AT_CLOTHING:
            if(gAgentWearables.isWearingItem(item->getLinkedUUID()))
                return true;
            break;
        case LLAssetType::AT_GESTURE:
            if (LLGestureMgr::instance().isGestureActive(item->getLinkedUUID()))
                return true;
            break;
        default:
            break;
    }
    return false;
}

bool get_is_item_worn(const LLUUID& id)
{
    const LLViewerInventoryItem* item = gInventory.getItem(id);
    return get_is_item_worn(id, item);
}

bool get_is_item_worn(const LLViewerInventoryItem* item)
{
    if (!item)
    {
        return false;
    }
    return get_is_item_worn(item->getUUID(), item);
}

bool get_can_item_be_worn(const LLUUID& id)
{
    const LLViewerInventoryItem* item = gInventory.getItem(id);
    if (!item)
        return false;

    if (LLAppearanceMgr::instance().isLinkedInCOF(item->getLinkedUUID()))
    {
        // an item having links in COF (i.e. a worn item)
        return false;
    }

    if (gInventory.isObjectDescendentOf(id, LLAppearanceMgr::instance().getCOF()))
    {
        // a non-link object in COF (should not normally happen)
        return false;
    }

    const LLUUID trash_id = gInventory.findCategoryUUIDForType(
            LLFolderType::FT_TRASH);

    // item can't be worn if base obj in trash, see EXT-7015
    if (gInventory.isObjectDescendentOf(item->getLinkedUUID(),
            trash_id))
    {
        return false;
    }

    switch(item->getType())
    {
        case LLAssetType::AT_OBJECT:
        {
            if (isAgentAvatarValid() && gAgentAvatarp->isWearingAttachment(item->getLinkedUUID()))
            {
                // Already being worn
                return false;
            }
            else
            {
                // Not being worn yet.
                return true;
            }
            break;
        }
        case LLAssetType::AT_BODYPART:
        case LLAssetType::AT_CLOTHING:
            if(gAgentWearables.isWearingItem(item->getLinkedUUID()))
            {
                // Already being worn
                return false;
            }
            else
            {
                // Not being worn yet.
                return true;
            }
            break;
        default:
            break;
    }
    return false;
}

bool get_is_item_removable(const LLInventoryModel* model, const LLUUID& id, bool check_worn)
{
    if (!model)
    {
        return false;
    }

    // Can't delete an item that's in the library.
    if (!model->isObjectDescendentOf(id, gInventory.getRootFolderID()))
    {
        return false;
    }

    // Disable delete from COF folder; have users explicitly choose "detach/take off",
    // unless the item is not worn but in the COF (i.e. is bugged).
    const LLViewerInventoryItem* obj = model->getItem(id);
    if (LLAppearanceMgr::instance().getIsProtectedCOFItem(obj))
    {
        if (get_is_item_worn(id, obj))
        {
            return false;
        }
    }

// [RLVa:KB] - Checked: 2011-03-29 (RLVa-1.3.0g) | Modified: RLVa-1.3.0g
    if ( (RlvActions::isRlvEnabled()) &&
         (RlvFolderLocks::instance().hasLockedFolder(RLV_LOCK_ANY)) && (!RlvFolderLocks::instance().canRemoveItem(id)) )
    {
        return false;
    }
// [/RLVa:KB]

    if (obj && obj->getIsLinkType())
    {
        return true;
    }
    if (check_worn && get_is_item_worn(id, obj))
    {
        return false;
    }
    return true;
}

bool get_is_item_editable(const LLUUID& inv_item_id)
{
    if (const LLInventoryItem* inv_item = gInventory.getLinkedItem(inv_item_id))
    {
        switch (inv_item->getType())
        {
            case LLAssetType::AT_BODYPART:
            case LLAssetType::AT_CLOTHING:
                return gAgentWearables.isWearableModifiable(inv_item_id);
            case LLAssetType::AT_OBJECT:
// [RLVa:KB] - @touch*
                return (!RlvActions::isRlvEnabled()) || ((isAgentAvatarValid()) && (RlvActions::canEdit(gAgentAvatarp->getWornAttachment(inv_item_id))));
// [/RLVa:KB]
//              return true;
            default:
                return false;;
        }
    }
    return gAgentAvatarp->getWornAttachment(inv_item_id) != nullptr;
}

void handle_item_edit(const LLUUID& inv_item_id)
{
    if (get_is_item_editable(inv_item_id))
    {
        if (const LLInventoryItem* inv_item = gInventory.getLinkedItem(inv_item_id))
        {
            switch (inv_item->getType())
            {
                case LLAssetType::AT_BODYPART:
                case LLAssetType::AT_CLOTHING:
                    LLAgentWearables::editWearable(inv_item_id);
                    break;
                case LLAssetType::AT_OBJECT:
                    handle_attachment_edit(inv_item_id);
                    break;
                default:
                    break;
            }
        }
        else
        {
            handle_attachment_edit(inv_item_id);
        }
    }
}

bool get_is_category_removable(const LLInventoryModel* model, const LLUUID& id)
{
    // NOTE: This function doesn't check the folder's children.
    // See LLFolderBridge::isItemRemovable for a function that does
    // consider the children.

    if (!model)
    {
        return false;
    }

    if (!model->isObjectDescendentOf(id, gInventory.getRootFolderID()))
    {
        return false;
    }

// [RLVa:KB] - Checked: 2011-03-29 (RLVa-1.3.0g) | Modified: RLVa-1.3.0g
    if ( ((RlvActions::isRlvEnabled()) &&
         (RlvFolderLocks::instance().hasLockedFolder(RLV_LOCK_ANY)) && (!RlvFolderLocks::instance().canRemoveFolder(id))) )
    {
        return false;
    }
// [/RLVa:KB]

    if (!isAgentAvatarValid()) return false;

    const LLInventoryCategory* category = model->getCategory(id);
    if (!category)
    {
        return false;
    }

    const LLFolderType::EType folder_type = category->getPreferredType();

    if (LLFolderType::lookupIsProtectedType(folder_type))
    {
        return false;
    }

    // Can't delete the outfit that is currently being worn.
    if (folder_type == LLFolderType::FT_OUTFIT)
    {
        const LLViewerInventoryItem *base_outfit_link = LLAppearanceMgr::instance().getBaseOutfitLink();
        if (base_outfit_link && (category == base_outfit_link->getLinkedCategory()))
        {
            return false;
        }
    }

    return true;
}

bool get_is_category_and_children_removable(LLInventoryModel* model, const LLUUID& folder_id, bool check_worn)
{
    if (!get_is_category_removable(model, folder_id))
    {
        return false;
    }

    LLInventoryModel::cat_array_t cat_array;
    LLInventoryModel::item_array_t item_array;
    model->collectDescendents(
        folder_id,
        cat_array,
        item_array,
        LLInventoryModel::EXCLUDE_TRASH);

    if (check_worn)
    {
        for (LLInventoryModel::item_array_t::value_type& item : item_array)
        {
            // Disable delete/cut from COF folder; have users explicitly choose "detach/take off",
            // unless the item is not worn but in the COF (i.e. is bugged).
            if (item)
            {
                if (LLAppearanceMgr::instance().getIsProtectedCOFItem(item))
                {
                    if (get_is_item_worn(item))
                    {
                        return false;
                    }
                }

                if (!item->getIsLinkType() && get_is_item_worn(item))
                {
                    return false;
                }
            }
        }
    }

    const LLViewerInventoryItem* base_outfit_link = LLAppearanceMgr::instance().getBaseOutfitLink();
    LLViewerInventoryCategory* outfit_linked_category = base_outfit_link ? base_outfit_link->getLinkedCategory() : nullptr;
    for (LLInventoryModel::cat_array_t::value_type& cat : cat_array)
    {
        const LLFolderType::EType folder_type = cat->getPreferredType();
        if (LLFolderType::lookupIsProtectedType(folder_type))
        {
            return false;
        }

        // Can't delete the outfit that is currently being worn.
        if (folder_type == LLFolderType::FT_OUTFIT)
        {
            if (cat == outfit_linked_category)
            {
                return false;
            }
        }
    }

    return true;
}

bool get_is_category_renameable(const LLInventoryModel* model, const LLUUID& id)
{
    if (!model)
    {
        return false;
    }

// [RLVa:KB] - Checked: 2011-03-29 (RLVa-1.3.0g) | Modified: RLVa-1.3.0g
    if ( (RlvActions::isRlvEnabled()) && (model == &gInventory) && (!RlvFolderLocks::instance().canRenameFolder(id)) )
    {
        return false;
    }
// [/RLVa:KB]

    LLViewerInventoryCategory* cat = model->getCategory(id);

    if (cat && !LLFolderType::lookupIsProtectedType(cat->getPreferredType()) &&
        cat->getOwnerID() == gAgent.getID())
    {
        return true;
    }
    return false;
}

void show_task_item_profile(const LLUUID& item_uuid, const LLUUID& object_id)
{
    LLSD params;
    params["id"] = item_uuid;
    params["object"] = object_id;

    LLFloaterReg::showInstance("item_properties", params);
}

void show_item_profile(const LLUUID& item_uuid)
{
    LLUUID linked_uuid = gInventory.getLinkedItemID(item_uuid);
    LLFloaterReg::showInstance("item_properties", LLSD().with("id", linked_uuid));
}

void show_item_original(const LLUUID& item_uuid)
{
    static LLUICachedControl<bool> find_original_new_floater("FindOriginalOpenWindow", false);

    // #703: the native Inventory, while routed, shows the original selected in its tree
    if (ssNewUIShowInInventory(gInventory.getLinkedItemID(item_uuid)))
    {
        return;
    }

    //show in a new single-folder window
    if(find_original_new_floater)
    {
        const LLUUID& linked_item_uuid = gInventory.getLinkedItemID(item_uuid);
        const LLInventoryObject *obj = gInventory.getObject(linked_item_uuid);
        if (obj && obj->getParentUUID().notNull())
        {
            LLPanelMainInventory::newFolderWindow(obj->getParentUUID(), linked_item_uuid);
        }
    }
    //show in main Inventory
    else
    {
        LLFloater* floater_inventory = LLFloaterReg::getInstance("inventory");
    if (!floater_inventory)
    {
        LL_WARNS() << "Could not find My Inventory floater" << LL_ENDL;
        return;
    }
    LLSidepanelInventory *sidepanel_inventory = LLFloaterSidePanelContainer::getPanel<LLSidepanelInventory>("inventory");
    if (sidepanel_inventory)
    {
        LLPanelMainInventory* main_inventory = sidepanel_inventory->getMainInventoryPanel();
        if (main_inventory)
        {
            if(main_inventory->isSingleFolderMode())
            {
                main_inventory->toggleViewMode();
            }
            main_inventory->resetAllItemsFilters();
        }
        reset_inventory_filter();

        if (!LLFloaterReg::getTypedInstance<LLFloaterSidePanelContainer>("inventory")->isInVisibleChain())
        {
            LLFloaterReg::toggleInstanceOrBringToFront("inventory");
        }

        // Received Items is part of the main tree (#489): select it there like any other item.
        sidepanel_inventory->selectAllItemsPanel();
        if (sidepanel_inventory->getActivePanel())
        {
            sidepanel_inventory->getActivePanel()->setSelection(gInventory.getLinkedItemID(item_uuid), TAKE_FOCUS_YES);
        }
    }
    }
}


S32 get_inbox_new_count()
{
    const LLUUID inbox_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_INBOX);
    if (inbox_id.isNull())
    {
        return 0;
    }
    LLInventoryModel::cat_array_t* cats = nullptr;
    LLInventoryModel::item_array_t* items = nullptr;
    gInventory.getDirectDescendentsOf(inbox_id, cats, items);
    if (!cats || !items)
    {
        return 0;
    }
    const time_t last_seen = (time_t)gSavedPerAccountSettings.getU32("LastInventoryInboxActivity");
    S32 count = 0;
    for (const LLPointer<LLViewerInventoryItem>& item : *items)
    {
        if (item && item->getCreationDate() > last_seen)
        {
            ++count;
        }
    }
    // Folders have no creation date of their own: a delivered folder is new if anything in it is.
    for (const LLPointer<LLViewerInventoryCategory>& cat : *cats)
    {
        if (!cat)
        {
            continue;
        }
        LLInventoryModel::cat_array_t sub_cats;
        LLInventoryModel::item_array_t sub_items;
        gInventory.collectDescendents(cat->getUUID(), sub_cats, sub_items, LLInventoryModel::EXCLUDE_TRASH);
        for (const LLPointer<LLViewerInventoryItem>& item : sub_items)
        {
            if (item && item->getCreationDate() > last_seen)
            {
                ++count;
                break;
            }
        }
    }
    return count;
}

void mark_inbox_seen()
{
    gSavedPerAccountSettings.setU32("LastInventoryInboxActivity", (U32)time_corrected());
    relabel_inbox_folder();
}

void relabel_inbox_folder()
{
    // Deferred: this is called from inventory observers and folder view callbacks, and a change
    // mask added while observers are being notified is only picked up later anyway.
    doOnIdleOneTime([]()
    {
        const LLUUID inbox_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_INBOX);
        if (inbox_id.notNull())
        {
            gInventory.addChangedMask(LLInventoryObserver::LABEL, inbox_id);
        }
    });
}

void reset_inventory_filter()
{
    LLSidepanelInventory *sidepanel_inventory = LLFloaterSidePanelContainer::getPanel<LLSidepanelInventory>("inventory");
    if (sidepanel_inventory)
    {
        LLPanelMainInventory* main_inventory = sidepanel_inventory->getMainInventoryPanel();
        if (main_inventory)
        {
            main_inventory->onFilterEdit("");
        }
    }
}

void open_marketplace_listings()
{
    LLFloaterReg::showInstance("marketplace_listings");
}

///----------------------------------------------------------------------------
// Marketplace functions
//
// Handles Copy and Move to or within the Marketplace listings folder.
// Handles creation of stock folders, nesting of listings and version folders,
// permission checking and listings validation.
///----------------------------------------------------------------------------

S32 depth_nesting_in_marketplace(LLUUID cur_uuid)
{
    // Get the marketplace listings root, exit with -1 (i.e. not under the marketplace listings root) if none
    // Todo: findCategoryUUIDForType is somewhat expensive with large
    // flat root folders yet we use depth_nesting_in_marketplace at
    // every turn, find a way to correctly cache this id.
    const LLUUID marketplace_listings_uuid = gInventory.findCategoryUUIDForType(LLFolderType::FT_MARKETPLACE_LISTINGS);
    if (marketplace_listings_uuid.isNull())
    {
        return -1;
    }
    // If not a descendant of the marketplace listings root, then the nesting depth is -1 by definition
    if (!gInventory.isObjectDescendentOf(cur_uuid, marketplace_listings_uuid))
    {
        return -1;
    }

    // Iterate through the parents till we hit the marketplace listings root
    // Note that the marketplace listings root itself will return 0
    S32 depth = 0;
    LLInventoryObject* cur_object = gInventory.getObject(cur_uuid);
    while (cur_uuid != marketplace_listings_uuid)
    {
        depth++;
        cur_uuid = cur_object->getParentUUID();
        cur_object = gInventory.getCategory(cur_uuid);
    }
    return depth;
}

// Returns the UUID of the marketplace listing this object is in
LLUUID nested_parent_id(LLUUID cur_uuid, S32 depth)
{
    if (depth < 1)
    {
        // For objects outside the marketplace listings root (or root itself), we return a NULL UUID
        return LLUUID::null;
    }
    else if (depth == 1)
    {
        // Just under the root, we return the passed UUID itself if it's a folder, NULL otherwise (not a listing)
        LLViewerInventoryCategory* cat = gInventory.getCategory(cur_uuid);
        return (cat ? cur_uuid : LLUUID::null);
    }

    // depth > 1
    LLInventoryObject* cur_object = gInventory.getObject(cur_uuid);
    while (depth > 1)
    {
        depth--;
        cur_uuid = cur_object->getParentUUID();
        cur_object = gInventory.getCategory(cur_uuid);
    }
    return cur_uuid;
}

S32 compute_stock_count(LLUUID cat_uuid, bool force_count /* false */)
{
    // Handle the case of the folder being a stock folder immediately
    LLViewerInventoryCategory* cat = gInventory.getCategory(cat_uuid);
    if (!cat)
    {
        // Not a category so no stock count to speak of
        return COMPUTE_STOCK_INFINITE;
    }
    if (cat->getPreferredType() == LLFolderType::FT_MARKETPLACE_STOCK)
    {
        if (cat->getVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN)
        {
            // If the folder is not completely fetched, we do not want to return any confusing value that could lead to unlisting
            // "COMPUTE_STOCK_NOT_EVALUATED" denotes that a stock folder has a count that cannot be evaluated at this time (folder not up to date)
            return COMPUTE_STOCK_NOT_EVALUATED;
        }
        // Note: stock folders are *not* supposed to have nested subfolders so we stop recursion here but we count only items (subfolders will be ignored)
        // Note: we *always* give a stock count for stock folders, it's useful even if the listing is unassociated
        LLInventoryModel::cat_array_t* cat_array;
        LLInventoryModel::item_array_t* item_array;
        gInventory.getDirectDescendentsOf(cat_uuid,cat_array,item_array);
        return static_cast<S32>(item_array->size());
    }

    // When force_count is true, we do not do any verification of the marketplace status and simply compute
    // the stock amount based on the descendent hierarchy. This is used specifically when creating a listing.
    if (!force_count)
    {
        // Grab marketplace data for this folder
        S32 depth = depth_nesting_in_marketplace(cat_uuid);
        LLUUID listing_uuid = nested_parent_id(cat_uuid, depth);
        if (!LLMarketplaceData::instance().isListed(listing_uuid))
        {
            // If not listed, the notion of stock is meaningless so it won't be computed for any level
            return COMPUTE_STOCK_INFINITE;
        }

        LLUUID version_folder_uuid = LLMarketplaceData::instance().getVersionFolder(listing_uuid);
        // Handle the case of the first 2 levels : listing and version folders
        if (depth == 1)
        {
            if (version_folder_uuid.notNull())
            {
                // If there is a version folder, the stock value for the listing is the version folder stock
                return compute_stock_count(version_folder_uuid, true);
            }
            else
            {
                // If there's no version folder associated, the notion of stock count has no meaning
                return COMPUTE_STOCK_INFINITE;
            }
        }
        else if (depth == 2)
        {
            if (version_folder_uuid.notNull() && (version_folder_uuid != cat_uuid))
            {
                // If there is a version folder but we're not it, our stock count is meaningless
                return COMPUTE_STOCK_INFINITE;
            }
        }
    }

    // In all other cases, the stock count is the min of stock folders count found in the descendents
    // "COMPUTE_STOCK_NOT_EVALUATED" denotes that a stock folder in the hierarchy has a count that cannot be evaluated at this time (folder not up to date)
    LLInventoryModel::cat_array_t* cat_array;
    LLInventoryModel::item_array_t* item_array;
    gInventory.getDirectDescendentsOf(cat_uuid,cat_array,item_array);

    // "COMPUTE_STOCK_INFINITE" denotes a folder that doesn't countain any stock folders in its descendents
    S32 curr_count = COMPUTE_STOCK_INFINITE;

    // Note: marketplace listings have a maximum depth nesting of 4
    LLInventoryModel::cat_array_t cat_array_copy = *cat_array;
    for (LLInventoryModel::cat_array_t::iterator iter = cat_array_copy.begin(); iter != cat_array_copy.end(); iter++)
    {
        LLInventoryCategory* category = *iter;
        S32 count = compute_stock_count(category->getUUID(), true);
        if ((curr_count == COMPUTE_STOCK_INFINITE) || ((count != COMPUTE_STOCK_INFINITE) && (count < curr_count)))
        {
            curr_count = count;
        }
    }

    return curr_count;
}

// local helper
bool can_move_to_marketplace(LLInventoryItem* inv_item, std::string& tooltip_msg, bool resolve_links)
{
    // Collapse links directly to items/folders
    LLViewerInventoryItem * viewer_inv_item = (LLViewerInventoryItem *) inv_item;
    LLViewerInventoryItem * linked_item = viewer_inv_item->getLinkedItem();
    LLViewerInventoryCategory * linked_category = viewer_inv_item->getLinkedCategory();

    // Linked items and folders cannot be put for sale
    if (linked_category || linked_item)
    {
        tooltip_msg = LLTrans::getString("TooltipOutboxLinked");
        return false;
    }

    // A category is always considered as passing...
    if (linked_category != NULL)
    {
        return true;
    }

    // Take the linked item if necessary
    if (linked_item != NULL)
    {
        inv_item = linked_item;
    }

    // Check that the agent has transfer permission on the item: this is required as a resident cannot
    // put on sale items she cannot transfer. Proceed with move if we have permission.
    bool allow_transfer = inv_item->getPermissions().allowOperationBy(PERM_TRANSFER, gAgent.getID());
    if (!allow_transfer)
    {
        tooltip_msg = LLTrans::getString("TooltipOutboxNoTransfer");
        return false;
    }

    // Check worn/not worn status: worn items cannot be put on the marketplace
    bool worn = get_is_item_worn(inv_item->getUUID());
    if (worn)
    {
        tooltip_msg = LLTrans::getString("TooltipOutboxWorn");
        return false;
    }

    // Check library status: library items cannot be put on the marketplace
    if (!gInventory.isObjectDescendentOf(inv_item->getUUID(), gInventory.getRootFolderID()))
    {
        tooltip_msg = LLTrans::getString("TooltipOutboxNotInInventory");
        return false;
    }

    // Check type: for the moment, calling cards cannot be put on the marketplace
    bool calling_card = (LLAssetType::AT_CALLINGCARD == inv_item->getType());
    if (calling_card)
    {
        tooltip_msg = LLTrans::getString("TooltipOutboxCallingCard");
        return false;
    }

    return true;
}

// local helper
// Returns the max tree length (in folder nodes) down from the argument folder
int get_folder_levels(LLInventoryCategory* inv_cat)
{
    LLInventoryModel::cat_array_t* cats;
    LLInventoryModel::item_array_t* items;
    gInventory.getDirectDescendentsOf(inv_cat->getUUID(), cats, items);

    int max_child_levels = 0;

    for (S32 i=0; i < cats->size(); ++i)
    {
        LLInventoryCategory* category = cats->at(i);
        max_child_levels = llmax(max_child_levels, get_folder_levels(category));
    }

    return 1 + max_child_levels;
}

// local helper
// Returns the distance (in folder nodes) between the ancestor and its descendant. Returns -1 if not related.
int get_folder_path_length(const LLUUID& ancestor_id, const LLUUID& descendant_id)
{
    int depth = 0;

    if (ancestor_id == descendant_id) return depth;

    const LLInventoryCategory* category = gInventory.getCategory(descendant_id);

    while (category)
    {
        LLUUID parent_id = category->getParentUUID();

        if (parent_id.isNull()) break;

        depth++;

        if (parent_id == ancestor_id) return depth;

        category = gInventory.getCategory(parent_id);
    }

    LL_WARNS("SLM") << "get_folder_path_length() couldn't trace a path from the descendant to the ancestor" << LL_ENDL;
    return -1;
}

// local helper
// Returns true if all items within the argument folder are fit for sale, false otherwise
bool has_correct_permissions_for_sale(LLInventoryCategory* cat, std::string& error_msg)
{
    LLInventoryModel::cat_array_t* cat_array;
    LLInventoryModel::item_array_t* item_array;
    gInventory.getDirectDescendentsOf(cat->getUUID(),cat_array,item_array);

    LLInventoryModel::item_array_t item_array_copy = *item_array;

    for (LLInventoryModel::item_array_t::iterator iter = item_array_copy.begin(); iter != item_array_copy.end(); iter++)
    {
        LLInventoryItem* item = *iter;
        if (!can_move_to_marketplace(item, error_msg, false))
        {
            return false;
        }
    }

    LLInventoryModel::cat_array_t cat_array_copy = *cat_array;

    for (LLInventoryModel::cat_array_t::iterator iter = cat_array_copy.begin(); iter != cat_array_copy.end(); iter++)
    {
        LLInventoryCategory* category = *iter;
        if (!has_correct_permissions_for_sale(category, error_msg))
        {
            return false;
        }
    }
    return true;
}

// Returns true if inv_item can be dropped in dest_folder, a folder nested in marketplace listings (or merchant inventory) under the root_folder root
// If returns is false, tooltip_msg contains an error message to display to the user (localized and all).
// bundle_size is the amount of sibling items that are getting moved to the marketplace at the same time.
bool can_move_item_to_marketplace(const LLInventoryCategory* root_folder, LLInventoryCategory* dest_folder, LLInventoryItem* inv_item, std::string& tooltip_msg, S32 bundle_size, bool from_paste)
{
    // Check stock folder type matches item type in marketplace listings or merchant outbox (even if of no use there for the moment)
    LLViewerInventoryCategory* view_folder = dynamic_cast<LLViewerInventoryCategory*>(dest_folder);
    bool move_in_stock = (view_folder && (view_folder->getPreferredType() == LLFolderType::FT_MARKETPLACE_STOCK));
    bool accept = (view_folder && view_folder->acceptItem(inv_item));
    if (!accept)
    {
        tooltip_msg = LLTrans::getString("TooltipOutboxMixedStock");
    }

    // Check that the item has the right type and permissions to be sold on the marketplace
    if (accept)
    {
        accept = can_move_to_marketplace(inv_item, tooltip_msg, true);
    }

    // Check that the total amount of items won't violate the max limit on the marketplace
    if (accept)
    {
        // If the dest folder is a stock folder, we do not count the incoming items toward the total (stock items are seen as one)
        unsigned int existing_item_count = (move_in_stock ? 0 : bundle_size);

        // If the dest folder is a stock folder, we do assume that the incoming items are also stock items (they should anyway)
        unsigned int existing_stock_count = (move_in_stock ? bundle_size : 0);

        unsigned int existing_folder_count = 0;

        // Get the version folder: that's where the counts start from
        const LLViewerInventoryCategory * version_folder = ((root_folder && (root_folder != dest_folder)) ? gInventory.getFirstDescendantOf(root_folder->getUUID(), dest_folder->getUUID()) : NULL);

        if (version_folder)
        {
            if (!from_paste && gInventory.isObjectDescendentOf(inv_item->getUUID(), version_folder->getUUID()))
            {
                // Clear those counts or they will be counted twice because we're already inside the version category
                existing_item_count = 0;
            }

            LLInventoryModel::cat_array_t existing_categories;
            LLInventoryModel::item_array_t existing_items;

            gInventory.collectDescendents(version_folder->getUUID(), existing_categories, existing_items, false);

            existing_item_count += count_copyable_items(existing_items) + count_stock_folders(existing_categories);
            existing_stock_count += count_stock_items(existing_items);
            existing_folder_count += static_cast<S32>(existing_categories.size());

            // If the incoming item is a nocopy (stock) item, we need to consider that it will create a stock folder
            if (!inv_item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID(), gAgent.getGroupID()) && !move_in_stock)
            {
                // Note : we do not assume that all incoming items are nocopy of different kinds...
                existing_folder_count += 1;
            }
        }

        if (existing_item_count > gSavedSettings.getU32("InventoryOutboxMaxItemCount"))
        {
            LLStringUtil::format_map_t args;
            U32 amount = gSavedSettings.getU32("InventoryOutboxMaxItemCount");
            args["[AMOUNT]"] = llformat("%d",amount);
            tooltip_msg = LLTrans::getString("TooltipOutboxTooManyObjects", args);
            accept = false;
        }
        else if (existing_stock_count > gSavedSettings.getU32("InventoryOutboxMaxStockItemCount"))
        {
            LLStringUtil::format_map_t args;
            U32 amount = gSavedSettings.getU32("InventoryOutboxMaxStockItemCount");
            args["[AMOUNT]"] = llformat("%d",amount);
            tooltip_msg = LLTrans::getString("TooltipOutboxTooManyStockItems", args);
            accept = false;
        }
        else if (existing_folder_count > gSavedSettings.getU32("InventoryOutboxMaxFolderCount"))
        {
            LLStringUtil::format_map_t args;
            U32 amount = gSavedSettings.getU32("InventoryOutboxMaxFolderCount");
            args["[AMOUNT]"] = llformat("%d",amount);
            tooltip_msg = LLTrans::getString("TooltipOutboxTooManyFolders", args);
            accept = false;
        }
    }

    return accept;
}

// Returns true if inv_cat can be dropped in dest_folder, a folder nested in marketplace listings (or merchant inventory) under the root_folder root
// If returns is false, tooltip_msg contains an error message to display to the user (localized and all).
// bundle_size is the amount of sibling items that are getting moved to the marketplace at the same time.
bool can_move_folder_to_marketplace(const LLInventoryCategory* root_folder, LLInventoryCategory* dest_folder, LLInventoryCategory* inv_cat, std::string& tooltip_msg, S32 bundle_size, bool check_items, bool from_paste)
{
    bool accept = true;

    // Compute the nested folders level we'll add into with that incoming folder
    int incoming_folder_depth = get_folder_levels(inv_cat);
    // Compute the nested folders level we're inserting ourselves in
    // Note: add 1 when inserting under a listing folder as we need to take the root listing folder in the count
    int insertion_point_folder_depth = (root_folder ? get_folder_path_length(root_folder->getUUID(), dest_folder->getUUID()) + 1 : 1);

    // Get the version folder: that's where the folders and items counts start from
    const LLViewerInventoryCategory * version_folder = (insertion_point_folder_depth >= 2 ? gInventory.getFirstDescendantOf(root_folder->getUUID(), dest_folder->getUUID()) : NULL);

    // Compare the whole with the nested folders depth limit
    // Note: substract 2 as we leave root and version folder out of the count threshold
    if ((incoming_folder_depth + insertion_point_folder_depth - 2) > (S32)(gSavedSettings.getU32("InventoryOutboxMaxFolderDepth")))
    {
        LLStringUtil::format_map_t args;
        U32 amount = gSavedSettings.getU32("InventoryOutboxMaxFolderDepth");
        args["[AMOUNT]"] = llformat("%d",amount);
        tooltip_msg = LLTrans::getString("TooltipOutboxFolderLevels", args);
        accept = false;
    }

    if (accept)
    {
        LLInventoryModel::cat_array_t descendent_categories;
        LLInventoryModel::item_array_t descendent_items;
        gInventory.collectDescendents(inv_cat->getUUID(), descendent_categories, descendent_items, false);

        int dragged_folder_count = static_cast<int>(descendent_categories.size()) + bundle_size;  // Note: We assume that we're moving a bunch of folders in. That might be wrong...
        int dragged_item_count = count_copyable_items(descendent_items) + count_stock_folders(descendent_categories);
        int dragged_stock_count = count_stock_items(descendent_items);
        int existing_item_count = 0;
        int existing_stock_count = 0;
        int existing_folder_count = 0;

        if (version_folder)
        {
            if (!from_paste && gInventory.isObjectDescendentOf(inv_cat->getUUID(), version_folder->getUUID()))
            {
                // Clear those counts or they will be counted twice because we're already inside the version category
                dragged_folder_count = 0;
                dragged_item_count = 0;
                dragged_stock_count = 0;
            }

            // Tally the total number of categories and items inside the root folder
            LLInventoryModel::cat_array_t existing_categories;
            LLInventoryModel::item_array_t existing_items;
            gInventory.collectDescendents(version_folder->getUUID(), existing_categories, existing_items, false);

            existing_folder_count += static_cast<int>(existing_categories.size());
            existing_item_count += count_copyable_items(existing_items) + count_stock_folders(existing_categories);
            existing_stock_count += count_stock_items(existing_items);
        }

        const unsigned int total_folder_count = existing_folder_count + dragged_folder_count;
        const unsigned int total_item_count = existing_item_count + dragged_item_count;
        const unsigned int total_stock_count = existing_stock_count + dragged_stock_count;

        if (total_folder_count > gSavedSettings.getU32("InventoryOutboxMaxFolderCount"))
        {
            LLStringUtil::format_map_t args;
            U32 amount = gSavedSettings.getU32("InventoryOutboxMaxFolderCount");
            args["[AMOUNT]"] = llformat("%d",amount);
            tooltip_msg = LLTrans::getString("TooltipOutboxTooManyFolders", args);
            accept = false;
        }
        else if (total_item_count > gSavedSettings.getU32("InventoryOutboxMaxItemCount"))
        {
            LLStringUtil::format_map_t args;
            U32 amount = gSavedSettings.getU32("InventoryOutboxMaxItemCount");
            args["[AMOUNT]"] = llformat("%d",amount);
            tooltip_msg = LLTrans::getString("TooltipOutboxTooManyObjects", args);
            accept = false;
        }
        else if (total_stock_count > gSavedSettings.getU32("InventoryOutboxMaxStockItemCount"))
        {
            LLStringUtil::format_map_t args;
            U32 amount = gSavedSettings.getU32("InventoryOutboxMaxStockItemCount");
            args["[AMOUNT]"] = llformat("%d",amount);
            tooltip_msg = LLTrans::getString("TooltipOutboxTooManyStockItems", args);
            accept = false;
        }

        // Now check that each item in the folder can be moved in the marketplace
        if (accept && check_items)
        {
            for (S32 i=0; i < descendent_items.size(); ++i)
            {
                LLInventoryItem* item = descendent_items[i];
                if (!can_move_to_marketplace(item, tooltip_msg, false))
                {
                    accept = false;
                    break;
                }
            }
        }
    }

    return accept;
}

// Marketplace source ownership starts before the first nested write. Main thread
// only, like LLUploadQueue and inventory callbacks. No URL, inventory name or
// UUID is logged. One root owns the complete selection and its accepted prefix.
namespace MarketplaceSource
{
constexpr size_t MAX_ENTRIES = 4096;
constexpr size_t MAX_BYTES = LL_ADMISSION_BYTE_LIMIT / 2;
enum class Phase { Listing, Version, Stock, Transfer, FolderReceipt, CopyReceipt,
                   MoveAck, MoveCommit, GraphReceipt, Validate, ValidationReceipt, Done, Unknown };

struct Entry
{
    LLUUID id, originalParent, destination, listing, version, stock, copied;
    std::string name;
    LLPointer<LLViewerInventoryItem> item;
    LLPointer<LLViewerInventoryCategory> folder;
    inventory_func_type folderCallback;
    LLMarketplaceValidator::validation_done_callback_t validationCallback;
    LLPointer<LLInventoryCallback> copyCallback;
    Phase phase = Phase::Transfer;
    Phase requested = Phase::Transfer;
    bool noCopy = false, callbackFired = false;
    bool validationFinished = false, validationResult = false;
    F64 receiptDeadline = 0.0;
};
struct Intent
{
    std::vector<Entry> entries;
    LLUUID agent, session;
    LLPointer<LLInventoryCallback> callback;
    size_t cursor = 0;
    bool copy = false, moveNoCopy = false;
};

void notice(const char* message) noexcept
{
    try { LLSD args; args["MESSAGE"] = message; LLNotificationsUtil::add("GenericAlert", args); }
    catch (const std::bad_alloc&)
    {
        try { LL_WARNS("Inventory") << "Marketplace source retained; notification unavailable" << LL_ENDL; }
        catch (const std::bad_alloc&) {}
    }
}
LLAdmission unknown(Entry& entry) noexcept
{
    if (entry.phase != Phase::Unknown)
    {
        entry.phase = Phase::Unknown;
        notice("Marketplace transfer paused: its source and any created folders are retained. The result needs review; do not repeat the transfer before checking inventory.");
    }
    return LLAdmission::refused(LLAdmission::Code::Unavailable);
}

// Native UDP callbacks take an opaque cookie. They never borrow an Entry or a
// stack pointer: the fixed registry consumes each monotonically unique token
// once. Late/duplicate callbacks cannot address a later intent, even after its
// predecessor was released. Saturation refuses before packet submission.
struct AckSlot { uintptr_t token = 0; std::weak_ptr<Intent> intent; size_t index = 0; };
std::array<AckSlot, 64>& ackSlots()
{
    // Same bounded lifetime as LLUploadQueue's retained shutdown source table:
    // a late circuit teardown callback must not access a destroyed registry.
    static auto* slots = new std::array<AckSlot, 64>;
    return *slots;
}
uintptr_t& nextAckToken() { static uintptr_t token = 1; return token; }
void discardAck(uintptr_t token)
{
    for (auto& slot : ackSlots()) if (slot.token == token) { slot = AckSlot(); return; }
}
uintptr_t reserveAck(const std::shared_ptr<Intent>& intent)
{
    if (!nextAckToken()) return 0;
    for (auto& slot : ackSlots()) if (!slot.token)
    {
        slot.intent = intent; slot.index = intent->cursor;
        slot.token = nextAckToken();
        nextAckToken() = nextAckToken() == std::numeric_limits<uintptr_t>::max() ? 0 : nextAckToken() + 1;
        return slot.token;
    }
    return 0;
}
void moved(void** cookie, S32 status)
{
    const auto token = reinterpret_cast<uintptr_t>(cookie);
    for (auto& slot : ackSlots()) if (slot.token == token && token)
    {
        const auto intent = slot.intent.lock(); const auto index = slot.index;
        slot = AckSlot();
        if (!intent || index >= intent->entries.size()) return;
        auto& entry = intent->entries[index];
        if (entry.phase != Phase::MoveAck) return;
        if (status == LL_ERR_NOERR) entry.phase = Phase::MoveCommit;
        else { const auto result = unknown(entry); (void)result; }
        return;
    }
}

void folderReady(const std::weak_ptr<Intent>& weak, size_t index, Phase requested, const LLUUID& id)
{
    const auto intent = weak.lock();
    if (!intent || index >= intent->entries.size()) return;
    auto& entry = intent->entries[index];
    const bool paused = entry.phase == Phase::Unknown;
    if ((!paused && entry.phase != Phase::FolderReceipt) || entry.requested != requested) return;
    const LLUUID parent = requested == Phase::Listing ? entry.destination
        : requested == Phase::Version ? (entry.listing.notNull() ? entry.listing : entry.destination)
        : (entry.version.notNull() ? entry.version : entry.destination);
    const auto* category = gInventory.getCategory(id);
    const auto type = requested == Phase::Stock ? LLFolderType::FT_MARKETPLACE_STOCK : LLFolderType::FT_NONE;
    if (id.isNull() || !category || category->getParentUUID() != parent || category->getPreferredType() != type)
    { const auto result = unknown(entry); (void)result; return; }
    if (requested == Phase::Listing) { entry.listing = id; entry.phase = Phase::Version; }
    else if (requested == Phase::Version) { entry.version = id; entry.phase = Phase::Stock; }
    else { entry.stock = id; entry.phase = Phase::Transfer; }
    if (paused) entry.phase = Phase::Unknown; // retain a late positive prefix; never auto-resume
}
void copyReady(const std::weak_ptr<Intent>& weak, size_t index, const LLUUID& id)
{
    const auto intent = weak.lock();
    if (!intent || index >= intent->entries.size()) return;
    auto& entry = intent->entries[index];
    const bool paused = entry.phase == Phase::Unknown;
    if (!paused && entry.phase != Phase::CopyReceipt) return;
    const LLUUID destination = entry.stock.notNull() ? entry.stock
        : entry.version.notNull() ? entry.version : entry.destination;
    const auto* item = gInventory.getItem(id);
    if (id.isNull() || !item || item->getParentUUID() != destination)
    { const auto result = unknown(entry); (void)result; return; }
    entry.copied = id;
    if (!paused) entry.phase = Phase::Done;
}

void graphReady(const std::weak_ptr<Intent>& weak, size_t index, const LLUUID& id)
{
    const auto intent = weak.lock();
    if (!intent || index >= intent->entries.size()) return;
    auto& entry = intent->entries[index];
    const bool paused = entry.phase == Phase::Unknown;
    if (!paused && entry.phase != Phase::GraphReceipt) return;
    const auto* folder = gInventory.getCategory(id);
    if (id.isNull() || !folder || folder->getParentUUID() != entry.destination)
    { const auto result = unknown(entry); (void)result; return; }
    entry.copied = id;
    if (!paused) entry.phase = Phase::Done; // root receipt ONLY; graph still owns its children
}

void validated(const std::weak_ptr<Intent>& weak, size_t index, bool result)
{
    const auto intent = weak.lock();
    if (!intent || index >= intent->entries.size()) return;
    auto& entry = intent->entries[index];
    if (entry.phase != Phase::ValidationReceipt && entry.phase != Phase::Unknown) return;
    entry.validationFinished = true;
    entry.validationResult = result;
    if (entry.phase == Phase::Unknown) return; // late evidence is retained, never automatic replay
    if (!result) { const auto paused = unknown(entry); (void)paused; return; }
    entry.phase = Phase::Done;
}

LLAdmission step(const std::shared_ptr<Intent>& intent, const std::function<void()>& release)
{
    if (intent->cursor == intent->entries.size()) { release(); return LLAdmission::admitted(); }
    auto& entry = intent->entries[intent->cursor];
    if (entry.phase == Phase::Unknown) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (intent->agent != gAgent.getID() || intent->session != gAgent.getSessionID()) return unknown(entry);
    if (entry.phase == Phase::Done)
    {
        // UI selection notification, once per positive item or graph-root
        // receipt. This callback is never a transaction/graph-terminal signal.
        if (intent->callback && !entry.callbackFired)
        {
            entry.callbackFired = true;
            const auto result = intent->copy ? entry.copied : entry.id;
            if (result.isNull()) return unknown(entry);
            try { intent->callback->fire(result); }
            catch (...) { return unknown(entry); } // no repeat after callback entry
        }
        ++intent->cursor;
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    if (entry.phase == Phase::FolderReceipt || entry.phase == Phase::CopyReceipt || entry.phase == Phase::MoveAck
        || entry.phase == Phase::GraphReceipt || entry.phase == Phase::ValidationReceipt)
    {
        if (LLFrameTimer::getTotalSeconds() >= entry.receiptDeadline) return unknown(entry);
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }

    if (entry.phase == Phase::Validate)
    {
        // Moving a fresh, unlisted folder into the marketplace still requires
        // explicit hierarchy normalization. The observer only revisits known
        // listed/version folders. Keep this intent and its delivered parent
        // through validator admission instead of emitting the UDP move again.
        const auto* category = gInventory.getCategory(entry.id);
        if (!category || category->getParentUUID() != entry.destination
            || !gInventory.getCategory(entry.destination) || depth_nesting_in_marketplace(entry.destination) < 0) return unknown(entry);
        if (!entry.validationCallback)
            entry.validationCallback = [weak = std::weak_ptr<Intent>(intent), index = intent->cursor](bool result)
                { validated(weak, index, result); };
        entry.receiptDeadline = LLFrameTimer::getTotalSeconds() + 300.0;
        entry.phase = Phase::ValidationReceipt;
        LLAdmission result = LLAdmission::refused(LLAdmission::Code::Unavailable);
        try
        {
            result = LLMarketplaceValidator::getInstance()->tryValidateMarketplaceListings(
                entry.destination, entry.validationCallback, LLMarketplaceValidator::validation_msg_callback_t(),
                true, -1, sizeof(std::weak_ptr<Intent>) + sizeof(size_t) + 128);
        }
        catch (...) { return unknown(entry); }
        if (!result.accepted())
        {
            if (entry.phase != Phase::ValidationReceipt) return unknown(entry);
            entry.phase = Phase::Validate;
            return result;
        }
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }

    const LLUUID target = entry.stock.notNull() ? entry.stock
        : entry.version.notNull() ? entry.version : entry.destination;
    auto* destination = gInventory.getCategory(target);
    auto* source = gInventory.getObject(entry.id);
    if (!source || !destination) return unknown(entry);
    if (entry.phase == Phase::MoveCommit && source->getParentUUID() == target)
    { entry.phase = entry.folder ? Phase::Validate : Phase::Done; return LLAdmission::refused(LLAdmission::Code::Busy); }
    if (source->getParentUUID() != entry.originalParent) return unknown(entry);

    if (entry.phase == Phase::Listing || entry.phase == Phase::Version || entry.phase == Phase::Stock)
    {
        if (entry.phase == Phase::Stock && (!entry.noCopy || destination->getPreferredType() == LLFolderType::FT_MARKETPLACE_STOCK))
        { entry.phase = Phase::Transfer; return LLAdmission::refused(LLAdmission::Code::Busy); }
        const auto requested = entry.phase;
        if (!entry.folderCallback)
            entry.folderCallback = [weak = std::weak_ptr<Intent>(intent), index = intent->cursor, requested](const LLUUID& id)
                { folderReady(weak, index, requested, id); };
        const auto parent = requested == Phase::Version && entry.listing.notNull() ? entry.listing : target;
        const auto type = requested == Phase::Stock ? LLFolderType::FT_MARKETPLACE_STOCK : LLFolderType::FT_NONE;
        entry.requested = requested;
        entry.receiptDeadline = LLFrameTimer::getTotalSeconds() + 300.0;
        entry.phase = Phase::FolderReceipt; // arm before a synchronous callback
        LLAdmission result = LLAdmission::refused(LLAdmission::Code::Unavailable);
        try { result = gInventory.createNewCategory(parent, type, entry.name, entry.folderCallback); }
        catch (...) { return unknown(entry); } // entry into a write is an evidence boundary
        if (!result.accepted())
        {
            if (entry.phase != Phase::FolderReceipt) return unknown(entry);
            entry.phase = requested; // definite local refusal; preserve same callback and prefix
            return result;
        }
        entry.folderCallback = inventory_func_type();
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }

    if (entry.phase == Phase::MoveCommit)
    {
        // A reliable ACK proves transport delivery, not semantic server success.
        // Publish the same optimistic cache update as the legacy move, once,
        // after that receipt. Never use it as authority for a server delete or
        // invoke destructive marketplace consistency from this producer.
        entry.phase = Phase::Done;
        try
        {
            gInventory.accountForUpdate(LLInventoryModel::LLCategoryUpdate(entry.originalParent, -1));
            gInventory.accountForUpdate(LLInventoryModel::LLCategoryUpdate(target, 1, false));
            // Move only the live object's parent; never overwrite metadata with
            // the earlier admission snapshot after an asynchronous ACK.
            gInventory.moveObject(entry.id, target);
            update_marketplace_category(entry.originalParent, false);
            update_marketplace_category(target, false);
            gInventory.notifyObservers();
            if (entry.folder) entry.phase = Phase::Validate;
        }
        catch (...) { return unknown(entry); }
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }

    std::string error;
    if (entry.folder)
    {
        auto* category = gInventory.getCategory(entry.id);
        if (!category || !has_correct_permissions_for_sale(category, error)
            || destination->getPreferredType() == LLFolderType::FT_MARKETPLACE_STOCK
            || gInventory.isObjectDescendentOf(target, entry.id) || target == entry.id) return unknown(entry);
        if (intent->copy)
        {
            if (intent->callback && !entry.copyCallback)
                entry.copyCallback = new LLBoostFuncInventoryCallback(
                    [weak = std::weak_ptr<Intent>(intent), index = intent->cursor](const LLUUID& id) { graphReady(weak, index, id); });
            entry.receiptDeadline = LLFrameTimer::getTotalSeconds() + 300.0;
            if (intent->callback) entry.phase = Phase::GraphReceipt;
            LLAdmission result = LLAdmission::refused(LLAdmission::Code::Unavailable);
            try
            {
                result = intent->callback
                    ? LLInventoryFolderCopySource::start(&gInventory, entry.id, target, LLUUID::null,
                        intent->moveNoCopy, inventory_func_type(), entry.copyCallback, true)
                    : copy_inventory_category(&gInventory, category, target, LLUUID::null, intent->moveNoCopy);
            }
            catch (...) { return unknown(entry); }
            if (!result.accepted())
            {
                if (intent->callback && entry.phase != Phase::GraphReceipt) return unknown(entry);
                entry.phase = Phase::Transfer;
                return result;
            }
            // Whole-graph ownership is transferred. A selection callback may
            // wait for its root receipt only; children remain with that graph.
            // Only the fixed weak wrapper escapes, not the original callback's
            // owning graph. Its declared byte credit stays with this root.
            if (!intent->callback) entry.phase = Phase::Done;
            return LLAdmission::refused(LLAdmission::Code::Busy);
        }
    }
    else
    {
        auto* item = gInventory.getItem(entry.id);
        if (!item || !can_move_to_marketplace(item, error, true) || !destination->acceptItem(item)) return unknown(entry);
        const bool noCopy = !item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID(), gAgent.getGroupID());
        if (noCopy != entry.noCopy || (intent->copy && noCopy)) return unknown(entry);
        if (intent->copy)
        {
            if (!entry.copyCallback)
                entry.copyCallback = new LLBoostFuncInventoryCallback(
                    [weak = std::weak_ptr<Intent>(intent), index = intent->cursor](const LLUUID& id) { copyReady(weak, index, id); });
            entry.receiptDeadline = LLFrameTimer::getTotalSeconds() + 300.0;
            entry.phase = Phase::CopyReceipt;
            LLAdmission result = LLAdmission::refused(LLAdmission::Code::Unavailable);
            try { result = copy_inventory_item(intent->agent, item->getPermissions().getOwner(), entry.id, target, std::string(), entry.copyCallback); }
            catch (...) { return unknown(entry); }
            if (!result.accepted())
            {
                if (entry.phase != Phase::CopyReceipt) return unknown(entry);
                entry.phase = Phase::Transfer;
                return result;
            }
            return LLAdmission::refused(LLAdmission::Code::Busy);
        }
    }

    if (target == entry.originalParent)
    { entry.phase = entry.folder ? Phase::Validate : Phase::Done; return LLAdmission::refused(LLAdmission::Code::Busy); }
    if (gDisconnected || !gAgent.getRegion() || !gMessageSystem)
        return LLAdmission::refused(LLAdmission::Code::Closed);
    const auto token = reserveAck(intent);
    if (!token) return LLAdmission::refused(LLAdmission::Code::Busy);
    try
    {
        // Preserve the no-copy reliable UDP wire messages. The old void
        // change*Parent / sendReliableMessage boundary concealed local failure.
        auto& message = gMessageSystem;
        message->newMessageFast(entry.folder ? _PREHASH_MoveInventoryFolder : _PREHASH_MoveInventoryItem);
        message->nextBlockFast(_PREHASH_AgentData);
        message->addUUIDFast(_PREHASH_AgentID, intent->agent);
        message->addUUIDFast(_PREHASH_SessionID, intent->session);
        message->addBOOL("Stamp", !entry.folder);
        message->nextBlockFast(_PREHASH_InventoryData);
        if (entry.folder)
        { message->addUUIDFast(_PREHASH_FolderID, entry.id); message->addUUIDFast(_PREHASH_ParentID, target); }
        else
        { message->addUUIDFast(_PREHASH_ItemID, entry.id); message->addUUIDFast(_PREHASH_FolderID, target); message->addString("NewName", nullptr); }
    }
    catch (const std::bad_alloc&) { discardAck(token); return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }
    entry.receiptDeadline = LLFrameTimer::getTotalSeconds() + 300.0;
    entry.phase = Phase::MoveAck;
    try
    {
        if (gMessageSystem->sendReliable(gAgent.getRegionHost(), LL_DEFAULT_RELIABLE_RETRIES,
            true, LL_PING_BASED_TIMEOUT_DUMMY, &moved, reinterpret_cast<void**>(token)) <= 0)
        { discardAck(token); return unknown(entry); }
    }
    catch (...) { return unknown(entry); } // may already own the cookie; retain source, never resend
    return LLAdmission::refused(LLAdmission::Code::Busy);
}
}

LLAdmission try_move_items_to_marketplacelistings(const std::vector<LLUUID>& ids,
    const LLUUID& destination, bool copy, bool move_no_copy_items,
    const LLPointer<LLInventoryCallback>& callback, size_t retained_callback_bytes) try
{
    using namespace MarketplaceSource;
    if (callback && (!retained_callback_bytes || retained_callback_bytes > MAX_BYTES))
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    if (ids.empty() || ids.size() > MAX_ENTRIES) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    const auto depth = depth_nesting_in_marketplace(destination);
    auto* dest = gInventory.getCategory(destination);
    if (depth < 0 || !dest) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    auto* listing = depth > 0 ? gInventory.getCategory(nested_parent_id(destination, depth)) : dest;
    auto intent = std::make_shared<Intent>();
    intent->agent = gAgent.getID(); intent->session = gAgent.getSessionID();
    intent->copy = copy; intent->moveNoCopy = move_no_copy_items;
    intent->entries.reserve(ids.size());
    size_t bytes = sizeof(Intent) + intent->entries.capacity() * sizeof(Entry) + 4096;
    if (retained_callback_bytes > MAX_BYTES || bytes > MAX_BYTES - retained_callback_bytes)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    bytes += retained_callback_bytes;
    for (const auto& id : ids)
    {
        Entry entry;
        auto* category = gInventory.getCategory(id);
        auto* item = gInventory.getItem(id);
        if (!category && item)
        {
            category = item->getLinkedCategory();
            if (!category && item->getLinkedItem()) item = item->getLinkedItem();
        }
        std::string error;
        size_t payload;
        if (category)
        {
            if (!has_correct_permissions_for_sale(category, error)
                || !can_move_folder_to_marketplace(listing, dest, category, error, static_cast<S32>(ids.size()), true, true)
                || dest->getPreferredType() == LLFolderType::FT_MARKETPLACE_STOCK
                || category->getUUID() == destination || gInventory.isObjectDescendentOf(destination, category->getUUID()))
                return LLAdmission::refused(LLAdmission::Code::Unavailable);
            payload = sizeof(LLViewerInventoryCategory) + llAdmissionPayloadBytes(category->asLLSD());
            if (payload > MAX_BYTES || bytes > MAX_BYTES - payload) return LLAdmission::refused(LLAdmission::Code::TooLarge);
            entry.folder = new LLViewerInventoryCategory(category);
            entry.id = category->getUUID(); entry.originalParent = category->getParentUUID(); entry.name = category->getName();
        }
        else
        {
            if (!item || !can_move_item_to_marketplace(listing, dest, item, error, static_cast<S32>(ids.size()), true))
                return LLAdmission::refused(LLAdmission::Code::Unavailable);
            entry.noCopy = !item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID(), gAgent.getGroupID());
            if (copy && entry.noCopy) return LLAdmission::refused(LLAdmission::Code::Unavailable);
            payload = sizeof(LLViewerInventoryItem) + llAdmissionPayloadBytes(item->asLLSD());
            if (payload > MAX_BYTES || bytes > MAX_BYTES - payload) return LLAdmission::refused(LLAdmission::Code::TooLarge);
            entry.item = new LLViewerInventoryItem(item);
            entry.id = item->getUUID(); entry.originalParent = item->getParentUUID(); entry.name = item->getName();
            entry.phase = depth == 0 ? Phase::Listing : depth == 1 ? Phase::Version : Phase::Stock;
        }
        // Reject duplicates and selected ancestor/descendant overlaps before any
        // child write, including link aliases of the same source.
        for (const auto& prior : intent->entries)
            if (prior.id == entry.id || (prior.folder && gInventory.isObjectDescendentOf(entry.id, prior.id))
                || (entry.folder && gInventory.isObjectDescendentOf(prior.id, entry.id)))
                return LLAdmission::refused(LLAdmission::Code::Unavailable);
        const size_t metadata = entry.name.capacity() + 1 + 4096; // fixed-size weak callbacks / native cookie
        if (metadata > MAX_BYTES || payload > MAX_BYTES - metadata || bytes > MAX_BYTES - metadata - payload)
            return LLAdmission::refused(LLAdmission::Code::TooLarge);
        bytes += payload + metadata;
        entry.destination = destination;
        intent->entries.push_back(std::move(entry));
    }
    intent->callback = callback; // only after the entire selection and declared graph fit
    LLUploadQueue::Job job;
    job.mName = "Marketplace inventory";
    job.mRetainedBytes = bytes;
    job.mAfter = [intent](std::function<void()> release)
    {
        // Local preparation OOM is retryable by the existing bounded source
        // root (three attempts, then explicit resume). Every native write call
        // catches separately after arming its receipt phase, so it never replays.
        try { return MarketplaceSource::step(intent, release); }
        catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }
    };
    const auto result = LLUploadQueue::instance().submit(job);
    if (result.accepted())
    {
        try { open_marketplace_listings(); }
        catch (const std::bad_alloc&) {} // root already owns source; never report refusal after acceptance
    }
    return result;
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

// Compatibility callers receive root admission, never an invented server result.
bool move_item_to_marketplacelistings(LLInventoryItem* item, LLUUID destination, bool copy) try
{
    if (!item) return false;
    return inventory_operation_admitted(try_move_items_to_marketplacelistings({item->getUUID()}, destination, copy));
}
catch (const std::bad_alloc&) { return inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
bool move_folder_to_marketplacelistings(LLInventoryCategory* category, const LLUUID& destination, bool copy, bool move_no_copy_items) try
{
    if (!category) return false;
    return inventory_operation_admitted(try_move_items_to_marketplacelistings({category->getUUID()}, destination, copy, move_no_copy_items));
}
catch (const std::bad_alloc&) { return inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }

bool sort_alpha(const LLViewerInventoryCategory* cat1, const LLViewerInventoryCategory* cat2)
{
    return cat1->getName().compare(cat2->getName()) < 0;
}

// Make all relevant business logic checks on the marketplace listings starting with the folder as argument.
// This function does no deletion of listings but a mere audit and raises issues to the user (through the
// optional callback cb).
// The only inventory changes that are done is to move and sort folders containing no-copy items to stock folders.
// @pending_callbacks - how many callbacks we are waiting for, must be inited before use
// @result - true if things validate, false if issues are raised, must be inited before use
typedef boost::function<void(S32 pending_callbacks, bool result)> validation_result_callback_t;
void validate_marketplacelistings(
    LLInventoryCategory* cat,
    validation_result_callback_t cb_result,
    LLMarketplaceValidator::validation_msg_callback_t cb_msg,
    bool fix_hierarchy,
    S32 depth,
    bool notify_observers,
    S32 &pending_callbacks,
    bool &result, size_t* remaining = nullptr)
{
    size_t local_budget = InventoryFunctionSource::MAX_IDS;
    if (!remaining) remaining = &local_budget;
    if (!cat || !*remaining || depth > 64) { result = false; return; }
    --*remaining;
    // Get the type and the depth of the folder
    const LLFolderType::EType folder_type = cat->getPreferredType();
    if (depth < 0)
    {
        // If the depth argument was not provided, evaluate the depth directly
        depth = depth_nesting_in_marketplace(cat->getUUID());
    }
    if (depth < 0)
    {
        // If the folder is not under the marketplace listings root, we run validation as if it was a listing folder and prevent any hierarchy fix
        // This allows the function to be used to pre-validate a folder anywhere in the inventory
        depth = 1;
        fix_hierarchy = false;
    }

    if (fix_hierarchy)
    {
        const auto admitted = LLMarketplaceValidator::instance().tryValidateMarketplaceListings(cat->getUUID(),
            [cb_result](bool valid) { if (cb_result) cb_result(0, valid); }, cb_msg, true, depth);
        if (admitted.accepted()) ++pending_callbacks;
        else { result = false; inventory_operation_admitted(admitted); }
        return;
    }
    // Set the indentation for print output (typically, audit button in marketplace folder floater)
    std::string indent;
    for (int i = 1; i < depth; i++)
    {
        indent += "    ";
    }

    // Check out that version folders are marketplace ready
    if (depth == 2)
    {
        std::string message;
        // Note: if we fix the hierarchy, we want to check the items individually, hence the last argument here
        if (!can_move_folder_to_marketplace(cat, cat, cat, message, 0, fix_hierarchy))
        {
            result = false;
            if (cb_msg)
            {
                message = indent + cat->getName() + LLTrans::getString("Marketplace Validation Error") + " " + message;
                cb_msg(message,depth,LLError::LEVEL_ERROR);
            }
        }
    }

    // Check out that stock folders are at the right level
    if ((folder_type == LLFolderType::FT_MARKETPLACE_STOCK) && (depth <= 2))
    {
        result = false;
        if (cb_msg)
        {
            std::string message = indent + cat->getName() + LLTrans::getString("Marketplace Validation Error") + " " + LLTrans::getString("Marketplace Validation Warning Stock");
            cb_msg(message,depth,LLError::LEVEL_ERROR);
        }
    }

    // Item sorting and validation : sorting and moving the various stock items is complicated as the set of constraints is high
    // We need to:
    // * separate non stock items, stock items per types in different folders
    // * have stock items nested at depth 2 at least
    // * never ever move the non-stock items

    LLInventoryModel::cat_array_t* cat_array;
    LLInventoryModel::item_array_t* item_array;
    gInventory.getDirectDescendentsOf(cat->getUUID(),cat_array,item_array);

    if (!cat_array || !item_array || item_array->size() > *remaining)
    { result = false; return; }
    *remaining -= item_array->size();
    if (cat_array->size() > *remaining) { result = false; return; }
    // We use a composite (type,permission) key on that map to store UUIDs of items of same (type,permissions)
    std::map<U32, std::vector<LLUUID> > items_vector;

    // Parse the items and create vectors of item UUIDs sorting copyable items and stock items of various types
    bool has_bad_items = false;
    LLInventoryModel::item_array_t item_array_copy = *item_array;
    for (LLInventoryModel::item_array_t::iterator iter = item_array_copy.begin(); iter != item_array_copy.end(); iter++)
    {
        LLInventoryItem* item = *iter;
        LLViewerInventoryItem * viewer_inv_item = (LLViewerInventoryItem *) item;

        // Test but skip items that shouldn't be there to start with, raise an error message for those
        std::string error_msg;
        if (!can_move_to_marketplace(item, error_msg, false))
        {
            has_bad_items = true;
            if (cb_msg && fix_hierarchy)
            {
                std::string message = indent + viewer_inv_item->getName() + LLTrans::getString("Marketplace Validation Error") + " " + error_msg;
                cb_msg(message,depth,LLError::LEVEL_ERROR);
            }
            continue;
        }
        // Update the appropriate vector item for that type
        LLInventoryType::EType type = LLInventoryType::IT_COUNT;    // Default value for non stock items
        U32 perms = 0;
        if (!viewer_inv_item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID(), gAgent.getGroupID()))
        {
            // Get the item type for stock items
            type = viewer_inv_item->getInventoryType();
            perms = viewer_inv_item->getPermissions().getMaskNextOwner();
        }
        U32 key = (((U32)(type) & 0xFF) << 24) | (perms & 0xFFFFFF);
        items_vector[key].push_back(viewer_inv_item->getUUID());
    }

    // How many types of items? Which type is it if only one?
    auto count = items_vector.size();
    U32 default_key = (U32)(LLInventoryType::IT_COUNT) << 24; // This is the key for any normal copyable item
    U32 unique_key = (count == 1 ? items_vector.begin()->first : default_key); // The key in the case of one item type only

    // If we have no items in there (only folders or empty), analyze a bit further
    if ((count == 0) && !has_bad_items)
    {
        if (cat_array->size() == 0)
        {
            // So we have no item and no folder. That's at least a warning.
            if (depth == 2)
            {
                // If this is an empty version folder, warn only (listing won't be delivered by AIS, but only AIS should unlist)
                if (cb_msg)
                {
                    std::string message = indent + cat->getName() + LLTrans::getString("Marketplace Validation Error Empty Version");
                    cb_msg(message,depth,LLError::LEVEL_WARN);
                }
            }
            else if ((folder_type == LLFolderType::FT_MARKETPLACE_STOCK) && (depth > 2))
            {
                // If this is a legit but empty stock folder, warn only (listing must stay searchable when out of stock)
                if (cb_msg)
                {
                    std::string message = indent + cat->getName() + LLTrans::getString("Marketplace Validation Error Empty Stock");
                    cb_msg(message,depth,LLError::LEVEL_WARN);
                }
            }
            else if (cb_msg)
            {
                // We warn if there's nothing in a regular folder (may be it's an under construction listing)
                std::string message = indent + cat->getName() + LLTrans::getString("Marketplace Validation Warning Empty");
                cb_msg(message,depth,LLError::LEVEL_WARN);
            }
        }
        else
        {
            // Done with that folder : Print out the folder name unless we already found an error here
            if (cb_msg && result && (depth >= 1))
            {
                std::string message = indent + cat->getName() + LLTrans::getString("Marketplace Validation Log");
                cb_msg(message,depth,LLError::LEVEL_INFO);
            }
        }
    }
    // If we have a single type of items of the right type in the right place, we're done
    else if ((count == 1) && !has_bad_items && (((unique_key == default_key) && (depth > 1)) || ((folder_type == LLFolderType::FT_MARKETPLACE_STOCK) && (depth > 2) && (cat_array->size() == 0))))
    {
        // Done with that folder : Print out the folder name unless we already found an error here
        if (cb_msg && result && (depth >= 1))
        {
            std::string message = indent + cat->getName() + LLTrans::getString("Marketplace Validation Log");
            cb_msg(message,depth,LLError::LEVEL_INFO);
        }
    }
    else
    {
        if (cb_msg)
        {
            // We are not fixing the hierarchy but reporting problems, report everything we can find
            // Print the folder name
            if (result && (depth >= 1))
            {
                if ((folder_type == LLFolderType::FT_MARKETPLACE_STOCK) && (count >= 2))
                {
                    // Report if a stock folder contains a mix of items
                    result = false;
                    std::string message = indent + cat->getName() + LLTrans::getString("Marketplace Validation Error Mixed Stock");
                    cb_msg(message,depth,LLError::LEVEL_ERROR);
                }
                else if ((folder_type == LLFolderType::FT_MARKETPLACE_STOCK) && (cat_array->size() != 0))
                {
                    // Report if a stock folder contains subfolders
                    result = false;
                    std::string message = indent + cat->getName() + LLTrans::getString("Marketplace Validation Error Subfolder In Stock");
                    cb_msg(message,depth,LLError::LEVEL_ERROR);
                }
                else
                {
                    // Simply print the folder name
                    std::string message = indent + cat->getName() + LLTrans::getString("Marketplace Validation Log");
                    cb_msg(message,depth,LLError::LEVEL_INFO);
                }
            }
            // Scan each item and report if there's a problem
            LLInventoryModel::item_array_t item_array_copy = *item_array;
            for (LLInventoryModel::item_array_t::iterator iter = item_array_copy.begin(); iter != item_array_copy.end(); iter++)
            {
                LLInventoryItem* item = *iter;
                LLViewerInventoryItem * viewer_inv_item = (LLViewerInventoryItem *) item;
                std::string error_msg;
                if (!can_move_to_marketplace(item, error_msg, false))
                {
                    // Report items that shouldn't be there to start with
                    result = false;
                    std::string message = indent + "    " + viewer_inv_item->getName() + LLTrans::getString("Marketplace Validation Error") + " " + error_msg;
                    cb_msg(message,depth,LLError::LEVEL_ERROR);
                }
                else if ((!viewer_inv_item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID(), gAgent.getGroupID())) && (folder_type != LLFolderType::FT_MARKETPLACE_STOCK))
                {
                    // Report stock items that are misplaced
                    result = false;
                    std::string message = indent + "    " + viewer_inv_item->getName() + LLTrans::getString("Marketplace Validation Error Stock Item");
                    cb_msg(message,depth,LLError::LEVEL_ERROR);
                }
                else if (depth == 1)
                {
                    // Report items not wrapped in version folder
                    result = false;
                    std::string message = indent + "    " + viewer_inv_item->getName() + LLTrans::getString("Marketplace Validation Warning Unwrapped Item");
                    cb_msg(message,depth,LLError::LEVEL_ERROR);
                }
            }
        }

        // Empty local state after a reliable move is not server proof. Keep
        // source folders; validation never issues a local/server deletion.

    }

    // Recursion : Perform the same validation on each nested folder
    if (!gInventory.getCategory(cat->getUUID())) { result = false; return; }
    gInventory.getDirectDescendentsOf(cat->getUUID(),cat_array,item_array);
    if (!cat_array) { result = false; return; }
    LLInventoryModel::cat_array_t cat_array_copy = *cat_array;
    // Sort the folders in alphabetical order first
    std::sort(cat_array_copy.begin(), cat_array_copy.end(), sort_alpha);

    for (LLInventoryModel::cat_array_t::iterator iter = cat_array_copy.begin(); iter != cat_array_copy.end(); iter++)
    {
        LLInventoryCategory* category = *iter;
        validate_marketplacelistings(category, cb_result, cb_msg, fix_hierarchy, depth + 1, false, pending_callbacks, result, remaining);
    }

    update_marketplace_category(cat->getUUID(), false, true);
    if (notify_observers)
    {
        gInventory.notifyObservers();
    }
    result &= !has_bad_items;
}

namespace InventoryValidationSource
{
using namespace InventoryFunctionSource;
struct Ref { LLUUID id; size_t task = NO_REF; };
struct Task
{
    bool create = false, folder = false;
    Ref parent, destination;
    LLUUID id, created;
    LLFolderType::EType type = LLFolderType::FT_NONE;
    std::string name;
    Phase phase = Phase::Ready;
    F64 deadline = 0.;
    inventory_func_type receipt;
    std::shared_ptr<Move> move;
};
struct Node { LLUUID id; Ref parent; S32 depth = 0; };
struct Intent
{
    LLUUID root, agent, session;
    std::vector<Task> tasks;
    size_t cursor = 0;
    bool valid = true, done = false, fix = false, uncertain = false, finished = false;
    S32 depth = -1;
    LLMarketplaceValidator::validation_done_callback_t callback;
    LLMarketplaceValidator::validation_msg_callback_t message;
};
std::array<std::weak_ptr<Intent>, 64>& activeRoots()
{
    static auto* roots = new std::array<std::weak_ptr<Intent>, 64>;
    return *roots;
}
size_t retained(const Intent& intent)
{
    size_t bytes = sizeof(Intent) + intent.tasks.capacity() * sizeof(Task) + 4096;
    for (const auto& task : intent.tasks)
    {
        // The only child callback is weak root/index, with no copied item graph.
        const size_t extra = task.name.capacity() + 1 + 1024;
        if (extra > MAX_BYTES || bytes > MAX_BYTES - extra) return MAX_BYTES + 1;
        bytes += extra;
    }
    return bytes;
}
void append(Intent& intent, Task task)
{
    if (intent.tasks.size() == MAX_IDS) throw LLAdmission::Code::TooLarge;
    intent.tasks.push_back(std::move(task));
    if (retained(intent) > MAX_BYTES) throw LLAdmission::Code::TooLarge;
}
Ref create(Intent& intent, Ref parent, const std::string& name, LLFolderType::EType type)
{
    if (name.capacity() + 1 > MAX_BYTES) throw LLAdmission::Code::TooLarge;
    Task task; task.create = true; task.parent = parent; task.name = name; task.type = type;
    const size_t index = intent.tasks.size(); append(intent, std::move(task));
    return {LLUUID::null, index};
}
void move(Intent& intent, const LLUUID& id, Ref parent, Ref destination, bool folder)
{
    Task task; task.id = id; task.parent = parent; task.destination = destination; task.folder = folder;
    append(intent, std::move(task));
}
void plan(Intent& intent)
{
    std::vector<Node> nodes;
    uuid_vec_t seen;
    auto* root = gInventory.getCategory(intent.root);
    if (!root) throw LLAdmission::Code::Unavailable;
    S32 depth = intent.depth < 0 ? depth_nesting_in_marketplace(intent.root) : intent.depth;
    if (depth < 0) { depth = 1; intent.fix = false; }
    nodes.push_back({intent.root, {root->getParentUUID(), NO_REF}, depth});
    size_t objects = 0;
    while (!nodes.empty())
    {
        Node node = nodes.back(); nodes.pop_back();
        if (node.depth > 64 || seen.size() == MAX_IDS
            || std::find(seen.begin(), seen.end(), node.id) != seen.end()) throw LLAdmission::Code::TooLarge;
        seen.push_back(node.id);
        auto* category = gInventory.getCategory(node.id);
        if (!category || category->getName().capacity() + 1 > MAX_BYTES) throw LLAdmission::Code::Unavailable;
        LLInventoryModel::cat_array_t* categories = nullptr;
        LLInventoryModel::item_array_t* items = nullptr;
        gInventory.getDirectDescendentsOf(node.id, categories, items);
        if (!categories || !items) throw LLAdmission::Code::Unavailable;
        const size_t count = 1 + categories->size() + items->size();
        if (count > MAX_IDS || objects > MAX_IDS - count) throw LLAdmission::Code::TooLarge;
        objects += 1 + items->size(); // child nodes count when visited, not twice
        const bool stock = category->getPreferredType() == LLFolderType::FT_MARKETPLACE_STOCK;
        if (intent.fix && stock && node.depth <= 2)
        {
            Ref destination = node.parent;
            for (S32 level = node.depth; level < 3; ++level)
                destination = create(intent, destination, category->getName(), LLFolderType::FT_NONE);
            move(intent, node.id, node.parent, destination, true);
            node.parent = destination; node.depth = 3;
        }
        std::map<U32, uuid_vec_t> groups;
        bool bad = false;
        const U32 normal = U32(LLInventoryType::IT_COUNT) << 24;
        for (const auto& item : *items)
        {
            std::string error;
            if (!can_move_to_marketplace(item, error, false)) { bad = true; intent.valid = false; continue; }
            U32 key = normal;
            if (!item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID(), gAgent.getGroupID()))
                key = ((U32(item->getInventoryType()) & 0xff) << 24) | (item->getPermissions().getMaskNextOwner() & 0xffffff);
            groups[key].push_back(item->getUUID());
        }
        if (intent.fix && !bad && !groups.empty())
        {
            const U32 key = groups.begin()->first;
            const bool need_groups = groups.size() > 1 || node.depth <= 1
                || (stock && key == normal) || (!stock && key != normal);
            if (need_groups)
            {
                for (const auto& group : groups)
                {
                    const bool ordinary = group.first == normal;
                    Ref parent = node.depth > 2 ? node.parent : Ref{node.id, NO_REF};
                    const auto* sample = gInventory.getItem(group.second.back());
                    if (!sample) throw LLAdmission::Code::Unavailable;
                    const std::string& name = node.depth >= 1 ? category->getName() : sample->getName();
                    Ref destination;
                    if (node.depth == 0)
                    {
                        parent = create(intent, parent, name, LLFolderType::FT_NONE); // listing
                        parent = create(intent, parent, name, LLFolderType::FT_NONE); // version
                        destination = ordinary ? parent : create(intent, parent, name, LLFolderType::FT_MARKETPLACE_STOCK);
                    }
                    else
                    {
                        if (!ordinary && !stock && node.depth == 1)
                            parent = create(intent, parent, name, LLFolderType::FT_NONE);
                        destination = create(intent, parent, name, ordinary
                            ? LLFolderType::FT_NONE : LLFolderType::FT_MARKETPLACE_STOCK);
                    }
                    for (const auto& id : group.second) move(intent, id, {node.id, NO_REF}, destination, false);
                }
            }
        }
        LLInventoryModel::cat_array_t children = *categories;
        std::sort(children.begin(), children.end(), sort_alpha);
        for (auto it = children.rbegin(); it != children.rend(); ++it)
        {
            Ref parent{node.id, NO_REF};
            S32 child_depth = node.depth + 1;
            if (intent.fix && stock && !bad)
            {
                move(intent, (*it)->getUUID(), parent, node.parent, true);
                parent = node.parent; child_depth = node.depth;
            }
            nodes.push_back({(*it)->getUUID(), parent, child_depth});
        }
        if (nodes.size() > MAX_IDS) throw LLAdmission::Code::TooLarge;
    }
}
LLUUID resolve(const Intent& intent, const Ref& ref)
{
    return ref.task == NO_REF ? ref.id : intent.tasks.at(ref.task).created;
}
LLAdmission step(const std::shared_ptr<Intent>& intent, const std::function<void()>& release)
{
    if (intent->uncertain) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (intent->agent != gAgent.getID() || intent->session != gAgent.getSessionID())
    {
        if (intent->cursor < intent->tasks.size()) return paused(intent->tasks[intent->cursor].phase);
        return LLAdmission::refused(LLAdmission::Code::Unavailable);
    }
    if (intent->cursor == intent->tasks.size())
    {
        // Read-only audit of bounded live state. ACK/model state can support a
        // validation result, never deletion or proof of an uncertain commit.
        if (!intent->done)
        {
            S32 pending = 0; bool valid = intent->valid;
            size_t budget = MAX_IDS;
            LLPointer<LLViewerInventoryCategory> root = gInventory.getCategory(intent->root);
            if (root) validate_marketplacelistings(root, validation_result_callback_t(), intent->message,
                false, intent->depth, true, pending, valid, &budget);
            else valid = false;
            intent->done = true; // callback exceptions cannot cause replay
            try { if (intent->callback) intent->callback(valid); }
            catch (...) { intent->uncertain = true; return LLAdmission::refused(LLAdmission::Code::Unavailable); }
        }
        intent->finished = true;
        release(); return LLAdmission::admitted();
    }
    auto& task = intent->tasks[intent->cursor];
    if (task.phase == Phase::Unknown) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (task.phase == Phase::Complete) { ++intent->cursor; return LLAdmission::refused(LLAdmission::Code::Busy); }
    if (task.phase == Phase::Receipt)
    {
        if (LLFrameTimer::getTotalSeconds() >= task.deadline) return paused(task.phase);
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    if (task.create)
    {
        const LLUUID parent = resolve(*intent, task.parent);
        if (parent.isNull() || !gInventory.getCategory(parent)) return paused(task.phase);
        if (!task.receipt) task.receipt = [weak = std::weak_ptr<Intent>(intent), index = intent->cursor](const LLUUID& id)
        {
            auto current = weak.lock();
            if (!current || index >= current->tasks.size()) return;
            auto& target = current->tasks[index];
            if ((target.phase != Phase::Receipt && target.phase != Phase::Unknown) || target.created.notNull()) return;
            const bool was_unknown = target.phase == Phase::Unknown;
            auto* category = gInventory.getCategory(id);
            if (id.isNull() || !category || category->getParentUUID() != resolve(*current, target.parent)
                || category->getPreferredType() != target.type)
            { const auto result = paused(target.phase); (void)result; return; }
            target.created = id;
            target.phase = was_unknown ? Phase::Unknown : Phase::Complete;
        };
        task.phase = Phase::Receipt; task.deadline = LLFrameTimer::getTotalSeconds() + 300.;
        LLAdmission result = LLAdmission::refused(LLAdmission::Code::Unavailable);
        try { result = gInventory.createNewCategory(parent, task.type, task.name, task.receipt); }
        catch (...) { return paused(task.phase); }
        if (!result.accepted())
        {
            if (task.phase != Phase::Receipt) return paused(task.phase);
            task.phase = Phase::Ready; return result;
        }
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    if (!task.move)
    {
        auto receipt = std::make_shared<Move>();
        receipt->id = task.id; receipt->parent = resolve(*intent, task.parent);
        receipt->target = resolve(*intent, task.destination); receipt->folder = task.folder;
        receipt->restamp = !task.folder;
        receipt->agent = intent->agent; receipt->session = intent->session;
        task.move = std::move(receipt);
    }
    const auto result = moveParent(task.move);
    if (result.accepted()) { task.phase = Phase::Complete; return LLAdmission::refused(LLAdmission::Code::Busy); }
    return result;
}
}


void change_item_parent(const LLUUID& item_id, const LLUUID& new_parent_id)
{
    LLViewerInventoryItem* inv_item = gInventory.getItem(item_id);
    if (inv_item)
    {
        gInventory.changeItemParent(inv_item, new_parent_id, false);
    }
}

void move_items_to_folder(const LLUUID& new_cat_uuid, const uuid_vec_t& selected_uuids)
{
    {
    // Same per-object move messages in the same order; observers are notified once.
    LLInventoryModel::LLDeferredMoveNotify defer_notify("move_items_to_folder");
    for (uuid_vec_t::const_iterator it = selected_uuids.begin(); it != selected_uuids.end(); ++it)
    {
        LLViewerInventoryItem* inv_item = gInventory.getItem(*it);
        if (inv_item)
        {
            gInventory.changeItemParent(inv_item, new_cat_uuid, false);
        }
        else
        {
            LLViewerInventoryCategory* inv_cat = gInventory.getCategory(*it);
            if (inv_cat && !LLFolderType::lookupIsProtectedType(inv_cat->getPreferredType()))
            {
                gInventory.changeCategoryParent(inv_cat, new_cat_uuid, false);
            }
        }
    }
    }

    LLFloater* floater_inventory = LLFloaterReg::getInstance("inventory");
    if (!floater_inventory)
    {
        LL_WARNS() << "Could not find My Inventory floater" << LL_ENDL;
        return;
    }
    LLSidepanelInventory *sidepanel_inventory = LLFloaterSidePanelContainer::getPanel<LLSidepanelInventory>("inventory");
    if (sidepanel_inventory)
    {
        if (sidepanel_inventory->getActivePanel())
        {
            sidepanel_inventory->getActivePanel()->setSelection(new_cat_uuid, TAKE_FOCUS_YES);
            LLFolderViewItem* fv_folder = sidepanel_inventory->getActivePanel()->getItemByID(new_cat_uuid);
            if (fv_folder)
            {
                fv_folder->setOpen(true);
            }
        }
    }
}

bool is_only_cats_selected(const uuid_vec_t& selected_uuids)
{
    for (uuid_vec_t::const_iterator it = selected_uuids.begin(); it != selected_uuids.end(); ++it)
    {
        LLInventoryCategory* inv_cat = gInventory.getCategory(*it);
        if (!inv_cat)
        {
            return false;
        }
    }
    return true;
}

bool is_only_items_selected(const uuid_vec_t& selected_uuids)
{
    for (uuid_vec_t::const_iterator it = selected_uuids.begin(); it != selected_uuids.end(); ++it)
    {
        LLViewerInventoryItem* inv_item = gInventory.getItem(*it);
        if (!inv_item)
        {
            return false;
        }
    }
    return true;
}


void move_items_to_new_subfolder(const uuid_vec_t& selected_uuids, const std::string& folder_name)
{
    const auto admission = InventoryFunctionSource::queueSubfolder(selected_uuids, folder_name);
    if (!admission.accepted()) inventory_operation_admitted(admission);
}

std::string get_category_path(LLUUID cat_id)
{
    LLViewerInventoryCategory *cat = gInventory.getCategory(cat_id);
    std::string localized_cat_name;
    if (!LLTrans::findString(localized_cat_name, "InvFolder " + cat->getName()))
    {
        localized_cat_name = cat->getName();
    }

    if (cat->getParentUUID().notNull())
    {
        return get_category_path(cat->getParentUUID()) + " > " + localized_cat_name;
    }
    else
    {
        return localized_cat_name;
    }
}
// Returns true if the item can be moved to Current Outfit or any outfit folder.
bool can_move_to_outfit(LLInventoryItem* inv_item, bool move_is_into_current_outfit)
{
    LLInventoryType::EType inv_type = inv_item->getInventoryType();
    if ((inv_type != LLInventoryType::IT_WEARABLE) &&
        (inv_type != LLInventoryType::IT_GESTURE) &&
        (inv_type != LLInventoryType::IT_ATTACHMENT) &&
        (inv_type != LLInventoryType::IT_OBJECT) &&
        (inv_type != LLInventoryType::IT_SNAPSHOT) &&
        (inv_type != LLInventoryType::IT_TEXTURE))
    {
        return false;
    }

    U32 flags = inv_item->getFlags();
    if(flags & LLInventoryItemFlags::II_FLAGS_OBJECT_HAS_MULTIPLE_ITEMS)
    {
        return false;
    }

    if((inv_type == LLInventoryType::IT_TEXTURE) || (inv_type == LLInventoryType::IT_SNAPSHOT))
    {
        return !move_is_into_current_outfit;
    }

    if (move_is_into_current_outfit && get_is_item_worn(inv_item->getUUID()))
    {
        return false;
    }

    return true;
}

// Returns true if item is a landmark or a link to a landmark
// and can be moved to Favorites or Landmarks folder.
bool can_move_to_landmarks(LLInventoryItem* inv_item)
{
    // Need to get the linked item to know its type because LLInventoryItem::getType()
    // returns actual type AT_LINK for links, not the asset type of a linked item.
    if (LLAssetType::AT_LINK == inv_item->getType())
    {
        LLInventoryItem* linked_item = gInventory.getItem(inv_item->getLinkedUUID());
        if (linked_item)
        {
            return LLAssetType::AT_LANDMARK == linked_item->getType();
        }
    }

    return LLAssetType::AT_LANDMARK == inv_item->getType();
}

// Returns true if folder's content can be moved to Current Outfit or any outfit folder.
bool can_move_to_my_outfits_as_outfit(LLInventoryModel* model, LLInventoryCategory* inv_cat, U32 wear_limit)
{
    LLInventoryModel::cat_array_t *cats;
    LLInventoryModel::item_array_t *items;
    model->getDirectDescendentsOf(inv_cat->getUUID(), cats, items);

    if (items->size() > wear_limit)
    {
        return false;
    }

    if (items->size() == 0 && inv_cat->getPreferredType() != LLFolderType::FT_OUTFIT)
    {
        // Nothing to create an outfit folder from
        return false;
    }

    if (cats->size() > 0)
    {
        // We do not allow subfolders in outfits of "My Outfits" yet
        return false;
    }

    LLInventoryModel::item_array_t::iterator iter = items->begin();
    LLInventoryModel::item_array_t::iterator end = items->end();

    while (iter != end)
    {
        LLViewerInventoryItem *item = *iter;
        if (!can_move_to_outfit(item, false))
        {
            return false;
        }
        iter++;
    }

    return true;
}

bool can_move_to_my_outfits_as_subfolder(LLInventoryModel* model, LLInventoryCategory* inv_cat, S32 depth)
{
    LLInventoryModel::cat_array_t* cats;
    LLInventoryModel::item_array_t* items;
    model->getDirectDescendentsOf(inv_cat->getUUID(), cats, items);

    if (items->size() > 0)
    {
        // subfolders don't allow items
        return false;
    }

    if (inv_cat->getPreferredType() != LLFolderType::FT_NONE)
    {
        // only normal folders can become subfodlers
        return false;
    }

    constexpr size_t MAX_CONTENT = 255;
    if (cats->size() > MAX_CONTENT)
    {
        // don't allow massive folders
        return false;
    }

    for (LLPointer<LLViewerInventoryCategory>& cat : *cats)
    {
        // outfits are valid to move, check non-outfit folders
        if (cat->getPreferredType() != LLFolderType::FT_OUTFIT)
        {
            if (depth == 3)
            {
                // don't allow massive folders
                return false;
            }
            if (!can_move_to_my_outfits_as_subfolder(model, cat, depth + 1))
            {
                return false;
            }
        }
    }

    return true;
}

std::string get_localized_folder_name(LLUUID cat_uuid)
{
    std::string localized_root_name;
    const LLViewerInventoryCategory* cat = gInventory.getCategory(cat_uuid);
    if (cat)
    {
        LLFolderType::EType preferred_type = cat->getPreferredType();

        // Translation of Accessories folder in Library inventory folder
        bool accessories = false;
        if(cat->getName() == "Accessories")
        {
            const LLUUID& parent_folder_id = cat->getParentUUID();
            accessories = (parent_folder_id == gInventory.getLibraryRootFolderID());
        }

        //"Accessories" inventory category has folder type FT_NONE. So, this folder
        //can not be detected as protected with LLFolderType::lookupIsProtectedType
        localized_root_name.assign(cat->getName());
        if (accessories || LLFolderType::lookupIsProtectedType(preferred_type))
        {
            LLTrans::findString(localized_root_name, std::string("InvFolder ") + cat->getName(), LLSD());
        }
    }

    return localized_root_name;
}

void new_folder_window(const LLUUID& folder_id)
{
    LLPanelMainInventory::newFolderWindow(folder_id);
}

void ungroup_folder_items(const LLUUID& folder_id)
{
    LLInventoryCategory* inv_cat = gInventory.getCategory(folder_id);
    if (!inv_cat || LLFolderType::lookupIsProtectedType(inv_cat->getPreferredType()))
    {
        return;
    }
    const LLUUID &new_cat_uuid = inv_cat->getParentUUID();
    LLInventoryModel::cat_array_t* cat_array;
    LLInventoryModel::item_array_t* item_array;
    gInventory.getDirectDescendentsOf(inv_cat->getUUID(), cat_array, item_array);
    LLInventoryModel::cat_array_t cats = *cat_array;
    LLInventoryModel::item_array_t items = *item_array;

    {
        // Same per-object move messages in the same order; observers are notified once,
        // before the (now empty) folder is removed, exactly as after the last move before.
        LLInventoryModel::LLDeferredMoveNotify defer_notify("ungroup_folder_items");
        for (const LLPointer<LLViewerInventoryCategory>& cat : cats)
        {
            if (cat)
            {
                gInventory.changeCategoryParent(cat, new_cat_uuid, false);
            }
        }
        for (const LLPointer<LLViewerInventoryItem>& item : items)
        {
            if (item)
            {
                gInventory.changeItemParent(item, new_cat_uuid, false);
            }
        }
    }
    gInventory.removeCategory(inv_cat->getUUID());
    gInventory.notifyObservers();
}

class LLUpdateFavorite : public LLInventoryCallback
{
public:
    LLUpdateFavorite(const LLUUID& inv_item_id)
        : mInvItemID(inv_item_id)
    {}
    /* virtual */ void fire(const LLUUID& inv_item_id) override
    {
        gInventory.addChangedMask(LLInventoryObserver::UPDATE_FAVORITE, mInvItemID);

        // Links to the item anywhere under My Inventory (trash included), from the
        // backlink index instead of walking the whole inventory (#347). Only marks
        // observer change flags.
        uuid_vec_t link_ids;
        gInventory.collectLinkIDsTo(mInvItemID, link_ids);
        const LLUUID& root_id = gInventory.getRootFolderID();
        for (const LLUUID& link_id : link_ids)
        {
            if (gInventory.isObjectDescendentOf(link_id, root_id))
            {
                gInventory.addChangedMask(LLInventoryObserver::UPDATE_FAVORITE, link_id);
            }
        }

        gInventory.notifyObservers();
    }
private:
    LLUUID mInvItemID;
};

void favorite_send(LLInventoryObject* obj, const LLUUID& obj_id, bool favorite)
{
    if (!obj || obj->getUUID() != obj_id) return;
    try
    {
        LLPointer<LLInventoryCallback> callback = new LLUpdateFavorite(obj_id);
        const auto admission = InventoryFunctionSource::queueUpdate(&gInventory, obj_id, std::string(), false, favorite, callback);
        if (!admission.accepted()) inventory_operation_admitted(admission);
    }
    catch (const std::bad_alloc&) { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
}

bool get_is_favorite(const LLInventoryObject* object)
{
    if (object->getIsLinkType())
    {
        LLInventoryObject* obj = gInventory.getObject(object->getLinkedUUID());
        return obj && obj->getIsFavorite();
    }

    return object->getIsFavorite();
}

bool get_is_favorite(const LLUUID& obj_id)
{
    LLInventoryObject* object = gInventory.getObject(obj_id);
    if (object && object->getIsLinkType())
    {
        LLInventoryObject* obj = gInventory.getObject(object->getLinkedUUID());
        return obj && obj->getIsFavorite();
    }

    return object->getIsFavorite();
}

void set_favorite(const LLUUID& obj_id, bool favorite)
{
    LLInventoryObject* obj = gInventory.getObject(obj_id);

    if (obj && obj->getIsLinkType())
    {
        if (!favorite && obj->getIsFavorite())
        {
            // Links currently aren't supposed to be favorites,
            // instead should show state of the original
            LL_INFOS("Inventory") << "Recovering proper 'favorites' state of a link " << obj_id << LL_ENDL;
            favorite_send(obj, obj_id, false);
        }
        obj = gInventory.getObject(obj->getLinkedUUID());
    }

    if (obj && obj->getIsFavorite() != favorite)
    {
        favorite_send(obj, obj->getUUID(), favorite);
    }
}

void toggle_favorite(const LLUUID& obj_id)
{
    LLInventoryObject* obj = gInventory.getObject(obj_id);
    if (obj && obj->getIsLinkType())
    {
        obj = gInventory.getObject(obj->getLinkedUUID());
    }

    if (obj)
    {
        favorite_send(obj, obj->getUUID(), !obj->getIsFavorite());
    }
}

void toggle_favorites(const uuid_vec_t& ids)
{
    if (ids.size() == 0)
    {
        return;
    }
    if (ids.size() == 1)
    {
        toggle_favorite(ids[0]);
        return;
    }

    bool new_val = !get_is_favorite(ids.front());
    for (uuid_vec_t::const_iterator it = ids.begin(); it != ids.end(); ++it)
    {
        set_favorite(*it, new_val);
    }
}

std::string get_searchable_description(LLInventoryModel* model, const LLUUID& item_id)
{
    if (model)
    {
        if (const LLInventoryItem* item = model->getItem(item_id))
        {
            std::string desc = item->getDescription();
            LLStringUtil::toUpper(desc);
            return desc;
        }
    }
    return LLStringUtil::null;
}

std::string get_searchable_creator_name(LLInventoryModel* model, const LLUUID& item_id)
{
    if (model)
    {
        if (const LLInventoryItem* item = model->getItem(item_id))
        {
            LLAvatarName av_name;
            if (LLAvatarNameCache::get(item->getCreatorUUID(), &av_name))
            {
                std::string username = av_name.getUserName();
                LLStringUtil::toUpper(username);
                return username;
            }
        }
    }
    return LLStringUtil::null;
}

std::string get_searchable_UUID(LLInventoryModel* model, const LLUUID& item_id)
{
    if (model)
    {
        const LLViewerInventoryItem *item = model->getItem(item_id);
        if(item && (item->getIsFullPerm() || gAgent.isGodlikeWithoutAdminMenuFakery()))
        {
            std::string uuid = item->getAssetUUID().asString();
            LLStringUtil::toUpper(uuid);
            return uuid;
        }
    }
    return LLStringUtil::null;
}

bool can_share_item(const LLUUID& item_id)
{
    bool can_share = false;

    if (gInventory.isObjectDescendentOf(item_id, gInventory.getRootFolderID()))
    {
            const LLViewerInventoryItem *item = gInventory.getItem(item_id);
            if (item)
            {
                if (LLInventoryCollectFunctor::itemTransferCommonlyAllowed(item))
                {
                    can_share = LLGiveInventory::isInventoryGiveAcceptable(item);
                }
            }
            else
            {
                can_share = (gInventory.getCategory(item_id) != NULL);
            }

            const LLUUID trash_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
            if ((item_id == trash_id) || gInventory.isObjectDescendentOf(item_id, trash_id))
            {
                can_share = false;
            }
    }

    return can_share;
}

EMyOutfitsSubfolderType myoutfit_object_subfolder_type(
    LLInventoryModel* model,
    const LLUUID& obj_id,
    const LLUUID& my_outfits_id)
{
    if (obj_id == my_outfits_id) return MY_OUTFITS_NO;

    const LLViewerInventoryCategory* test_cat = model->getCategory(obj_id);
    if (test_cat->getPreferredType() == LLFolderType::FT_OUTFIT)
    {
        return MY_OUTFITS_OUTFIT;
    }
    while (test_cat)
    {
        if (test_cat->getPreferredType() == LLFolderType::FT_OUTFIT)
        {
            return MY_OUTFITS_SUBOUTFIT;
        }

        const LLUUID& parent_id = test_cat->getParentUUID();
        if (parent_id.isNull())
        {
            return MY_OUTFITS_NO;
        }
        if (parent_id == my_outfits_id)
        {
            return MY_OUTFITS_SUBFOLDER;
        }
        test_cat = model->getCategory(parent_id);
    }

    return MY_OUTFITS_NO;
}
///----------------------------------------------------------------------------
/// LLMarketplaceValidator implementations
///----------------------------------------------------------------------------


LLMarketplaceValidator::LLMarketplaceValidator() = default;
LLMarketplaceValidator::~LLMarketplaceValidator() = default;

LLAdmission LLMarketplaceValidator::tryValidateMarketplaceListings(
    const LLUUID& category_id, const validation_done_callback_t& cb_done,
    const validation_msg_callback_t& cb_msg, bool fix_hierarchy, S32 depth, size_t retainedCallbackBytes) try
{
    using namespace InventoryValidationSource;
    if (retainedCallbackBytes > MAX_BYTES) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    size_t free_slot = NO_REF;
    for (size_t index = 0; index < activeRoots().size(); ++index)
    {
        auto active = activeRoots()[index].lock();
        if (!active || active->finished) { free_slot = index; continue; }
        if ((fix_hierarchy || active->fix) && (active->root == category_id
            || gInventory.isObjectDescendentOf(category_id, active->root)
            || gInventory.isObjectDescendentOf(active->root, category_id)))
            return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    if (free_slot == NO_REF) return LLAdmission::refused(LLAdmission::Code::Busy);
    auto intent = std::make_shared<Intent>();
    intent->root = category_id; intent->agent = gAgent.getID(); intent->session = gAgent.getSessionID();
    intent->fix = fix_hierarchy; intent->depth = depth;
    plan(*intent); // complete bounded source admission before any repair writes
    const size_t bytes = retained(*intent);
    if (bytes > MAX_BYTES || retainedCallbackBytes > MAX_BYTES - bytes)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    intent->callback = cb_done; intent->message = cb_msg;
    activeRoots()[free_slot] = intent; // weak only; refusal destroys the unowned plan
    LLUploadQueue::Job job; job.mName = "Marketplace hierarchy validation";
    job.mRetainedBytes = bytes + retainedCallbackBytes;
    job.mAfter = [intent](std::function<void()> release)
    {
        try { return step(intent, release); }
        catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }
    };
    return LLUploadQueue::instance().submit(job);
}
catch (LLAdmission::Code code) { return LLAdmission::refused(code); }
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

void LLMarketplaceValidator::validateMarketplaceListings(
    const LLUUID& category_id, validation_done_callback_t cb_done,
    validation_msg_callback_t cb_msg, bool fix_hierarchy, S32 depth)
{
    const auto admission = tryValidateMarketplaceListings(category_id, cb_done, cb_msg, fix_hierarchy, depth);
    if (!admission.accepted()) inventory_operation_admitted(admission);
}

///----------------------------------------------------------------------------
/// LLInventoryCollectFunctor implementations
///----------------------------------------------------------------------------

// static
bool LLInventoryCollectFunctor::itemTransferCommonlyAllowed(const LLInventoryItem* item)
{
    if (!item)
        return false;

    switch(item->getType())
    {
        case LLAssetType::AT_OBJECT:
        case LLAssetType::AT_BODYPART:
        case LLAssetType::AT_CLOTHING:
            if (!get_is_item_worn(item->getUUID()))
                return true;
            break;
        default:
            return true;
            break;
    }
    return false;
}

bool LLIsFolderType::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    return cat && cat->getPreferredType() == mType;
}

bool LLIsType::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    if(mType == LLAssetType::AT_CATEGORY)
    {
        if(cat) return true;
    }
    if(item)
    {
        if(item->getType() == mType) return true;
    }
    return false;
}

bool LLIsOneOfTypes::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    for (LLAssetType::EType &type : mTypes)
    {
        if (type == LLAssetType::AT_CATEGORY)
        {
            if (cat) return true;
        }
        if (item)
        {
            if (item->getType() == type) return true;
        }
    }
    return false;
}

bool LLIsNotType::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    if(mType == LLAssetType::AT_CATEGORY)
    {
        if(cat) return false;
    }
    if(item)
    {
        if(item->getType() == mType) return false;
        else return true;
    }
    return true;
}

bool LLIsOfAssetType::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    if(mType == LLAssetType::AT_CATEGORY)
    {
        if(cat) return true;
    }
    if(item)
    {
        if(item->getActualType() == mType) return true;
    }
    return false;
}

bool LLAssetIDAndTypeMatches::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    if (!item) return false;
    return (item->getActualType() == mType && item->getAssetUUID() == mAssetID);
}

bool LLIsValidItemLink::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    LLViewerInventoryItem *vitem = dynamic_cast<LLViewerInventoryItem*>(item);
    if (!vitem) return false;
    return (vitem->getActualType() == LLAssetType::AT_LINK  && !vitem->getIsBrokenLink());
}

bool LLIsTypeWithPermissions::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    if(mType == LLAssetType::AT_CATEGORY)
    {
        if(cat)
        {
            return true;
        }
    }
    if(item)
    {
        if(item->getType() == mType)
        {
            LLPermissions perm = item->getPermissions();
            if ((perm.getMaskBase() & mPerm) == mPerm)
            {
                return true;
            }
        }
    }
    return false;
}

bool LLFavoritesCollector::operator()(LLInventoryCategory* cat,
    LLInventoryItem* item)
{
    if (item && item->getIsFavorite())
    {
        return true;
    }
    if (cat && cat->getIsFavorite())
    {
        return true;
    }
    return false;
}

bool LLBuddyCollector::operator()(LLInventoryCategory* cat,
                                  LLInventoryItem* item)
{
    if(item)
    {
        if((LLAssetType::AT_CALLINGCARD == item->getType())
           && (!item->getCreatorUUID().isNull())
           && (item->getCreatorUUID() != gAgent.getID()))
        {
            return true;
        }
    }
    return false;
}


bool LLUniqueBuddyCollector::operator()(LLInventoryCategory* cat,
                                        LLInventoryItem* item)
{
    if(item)
    {
        if((LLAssetType::AT_CALLINGCARD == item->getType())
           && (item->getCreatorUUID().notNull())
           && (item->getCreatorUUID() != gAgent.getID()))
        {
            mSeen.insert(item->getCreatorUUID());
            return true;
        }
    }
    return false;
}


bool LLParticularBuddyCollector::operator()(LLInventoryCategory* cat,
                                            LLInventoryItem* item)
{
    if(item)
    {
        if((LLAssetType::AT_CALLINGCARD == item->getType())
           && (item->getCreatorUUID() == mBuddyID))
        {
            return true;
        }
    }
    return false;
}


bool LLNameCategoryCollector::operator()(
    LLInventoryCategory* cat, LLInventoryItem* item)
{
    if(cat)
    {
        if (!LLStringUtil::compareInsensitive(mName, cat->getName()))
        {
            return true;
        }
    }
    return false;
}

bool LLFindCOFValidItems::operator()(LLInventoryCategory* cat,
                                     LLInventoryItem* item)
{
    // Valid COF items are:
    // - links to wearables (body parts or clothing)
    // - links to attachments
    // - links to gestures
    // - links to ensemble folders
    LLViewerInventoryItem *linked_item = ((LLViewerInventoryItem*)item)->getLinkedItem();
    if (linked_item)
    {
        LLAssetType::EType type = linked_item->getType();
        return (type == LLAssetType::AT_CLOTHING ||
                type == LLAssetType::AT_BODYPART ||
                type == LLAssetType::AT_GESTURE ||
                type == LLAssetType::AT_OBJECT);
    }
    else
    {
        LLViewerInventoryCategory *linked_category = ((LLViewerInventoryItem*)item)->getLinkedCategory();
        // BAP remove AT_NONE support after ensembles are fully working?
        return (linked_category &&
                ((linked_category->getPreferredType() == LLFolderType::FT_NONE) ||
                 (LLFolderType::lookupIsEnsembleType(linked_category->getPreferredType()))));
    }
}

bool LLFindBrokenLinks::operator()(LLInventoryCategory* cat,
    LLInventoryItem* item)
{
    // only for broken links getType will be a link
    // otherwise it's supposed to have the type of an item
    // it is linked too
    if (item && LLAssetType::lookupIsLinkType(item->getType()))
    {
        return true;
    }
    return false;
}

bool LLFindWearables::operator()(LLInventoryCategory* cat,
                                 LLInventoryItem* item)
{
    if(item)
    {
        if((item->getType() == LLAssetType::AT_CLOTHING)
           || (item->getType() == LLAssetType::AT_BODYPART))
        {
            return true;
        }
    }
    return false;
}

LLFindWearablesEx::LLFindWearablesEx(bool is_worn, bool include_body_parts)
:   mIsWorn(is_worn)
,   mIncludeBodyParts(include_body_parts)
{}

bool LLFindWearablesEx::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    LLViewerInventoryItem *vitem = dynamic_cast<LLViewerInventoryItem*>(item);
    if (!vitem) return false;

    // Skip non-wearables.
    if (!vitem->isWearableType() && vitem->getType() != LLAssetType::AT_OBJECT && vitem->getType() != LLAssetType::AT_GESTURE)
    {
        return false;
    }

    // Skip body parts if requested.
    if (!mIncludeBodyParts && vitem->getType() == LLAssetType::AT_BODYPART)
    {
        return false;
    }

    // Skip broken links.
    if (vitem->getIsBrokenLink())
    {
        return false;
    }

    return (bool) get_is_item_worn(item->getUUID()) == mIsWorn;
}

bool LLFindWearablesOfType::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    if (!item) return false;
    if (item->getType() != LLAssetType::AT_CLOTHING &&
        item->getType() != LLAssetType::AT_BODYPART)
    {
        return false;
    }

    LLViewerInventoryItem *vitem = dynamic_cast<LLViewerInventoryItem*>(item);
    if (!vitem || vitem->getWearableType() != mWearableType) return false;

    return true;
}

void LLFindWearablesOfType::setType(LLWearableType::EType type)
{
    mWearableType = type;
}

bool LLIsTextureType::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    return item && (item->getType() == LLAssetType::AT_TEXTURE);
}

bool LLFindNonRemovableObjects::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    if (item)
    {
        return !get_is_item_removable(&gInventory, item->getUUID(), true);
    }
    if (cat)
    {
        return !get_is_category_removable(&gInventory, cat->getUUID());
    }

    LL_WARNS() << "Not a category and not an item?" << LL_ENDL;
    return false;
}

///----------------------------------------------------------------------------
/// LLAssetIDMatches
///----------------------------------------------------------------------------
bool LLAssetIDMatches::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    return (item && item->getAssetUUID() == mAssetID);
}

///----------------------------------------------------------------------------
/// LLLinkedItemIDMatches
///----------------------------------------------------------------------------
bool LLLinkedItemIDMatches::operator()(LLInventoryCategory* cat, LLInventoryItem* item)
{
    return (item &&
            (item->getIsLinkType()) &&
            (item->getLinkedUUID() == mBaseItemID)); // A linked item's assetID will be the compared-to item's itemID.
}

void LLSaveFolderState::setApply(bool apply)
{
    mApply = apply;
    // before generating new list of open folders, clear the old one
    if(!apply)
    {
        clearOpenFolders();
    }
}

void LLSaveFolderState::doFolder(LLFolderViewFolder* folder)
{
    LLInvFVBridge* bridge = (LLInvFVBridge*)folder->getViewModelItem();
    if(!bridge) return;

    if(mApply)
    {
        // we're applying the open state
        LLUUID id(bridge->getUUID());
        if(mOpenFolders.find(id) != mOpenFolders.end())
        {
            if (!folder->isOpen())
            {
                folder->setOpen(true);
            }
        }
        else
        {
            // keep selected filter in its current state, this is less jarring to user
            if (!folder->isSelected() && folder->isOpen())
            {
                folder->setOpen(false);
            }
        }
    }
    else
    {
        // we're recording state at this point
        if(folder->isOpen())
        {
            mOpenFolders.insert(bridge->getUUID());
        }
    }
}

void LLOpenFilteredFolders::doItem(LLFolderViewItem *item)
{
    if (item->passedFilter())
    {
        item->getParentFolder()->setOpenArrangeRecursively(true, LLFolderViewFolder::RECURSE_UP);
    }
}

void LLOpenFilteredFolders::doFolder(LLFolderViewFolder* folder)
{
    if (folder->LLFolderViewItem::passedFilter() && folder->getParentFolder())
    {
        folder->getParentFolder()->setOpenArrangeRecursively(true, LLFolderViewFolder::RECURSE_UP);
    }
    // if this folder didn't pass the filter, and none of its descendants did
    else if (!folder->getViewModelItem()->passedFilter() && !folder->getViewModelItem()->descendantsPassedFilter())
    {
        folder->setOpenArrangeRecursively(false, LLFolderViewFolder::RECURSE_NO);
    }
}

void LLSelectFirstFilteredItem::doItem(LLFolderViewItem *item)
{
    if (item->passedFilter() && !mItemSelected)
    {
        item->getRoot()->setSelection(item, false, false);
        if (item->getParentFolder())
        {
            item->getParentFolder()->setOpenArrangeRecursively(true, LLFolderViewFolder::RECURSE_UP);
        }
        mItemSelected = true;
    }
}

void LLSelectFirstFilteredItem::doFolder(LLFolderViewFolder* folder)
{
    // Skip if folder or item already found, if not filtered or if no parent (root folder is not selectable)
    if (!mFolderSelected && !mItemSelected && folder->LLFolderViewItem::passedFilter() && folder->getParentFolder())
    {
        folder->getRoot()->setSelection(folder, false, false);
        folder->getParentFolder()->setOpenArrangeRecursively(true, LLFolderViewFolder::RECURSE_UP);
        mFolderSelected = true;
    }
}

void LLOpenFoldersWithSelection::doItem(LLFolderViewItem *item)
{
    if (item->getParentFolder() && item->isSelected())
    {
        item->getParentFolder()->setOpenArrangeRecursively(true, LLFolderViewFolder::RECURSE_UP);
    }
}

void LLOpenFoldersWithSelection::doFolder(LLFolderViewFolder* folder)
{
    if (folder->getParentFolder() && folder->isSelected())
    {
        folder->getParentFolder()->setOpenArrangeRecursively(true, LLFolderViewFolder::RECURSE_UP);
    }
}

// Callback for doToSelected if DAMA required...
void LLInventoryAction::callback_doToSelected(const LLSD& notification, const LLSD& response, class LLInventoryModel* model, class LLFolderView* root, const std::string& action)
{
    S32 option = LLNotificationsUtil::getSelectedOption(notification, response);
    if (option == 0) // YES
    {
        doToSelected(model, root, action, false);
    }
}

void LLInventoryAction::callback_copySelected(const LLSD& notification, const LLSD& response, class LLInventoryModel* model, class LLFolderView* root, const std::string& action)
{
    S32 option = LLNotificationsUtil::getSelectedOption(notification, response);
    if (option == 0) // YES, Move no copy item(s)
    {
        doToSelected(model, root, "copy_or_move_to_marketplace_listings", false);
    }
    else if (option == 1) // NO, Don't move no copy item(s) (leave them behind)
    {
        doToSelected(model, root, "copy_to_marketplace_listings", false);
    }
}

// Succeeds iff all selected items are bridges to objects, in which
// case returns their corresponding uuids.
bool get_selection_object_uuids(LLFolderView *root, uuid_vec_t& ids)
{
    uuid_vec_t results;
    S32 non_object = 0;
    LLFolderView::selected_items_t selectedItems = root->getSelectedItems();
    for(LLFolderView::selected_items_t::iterator it = selectedItems.begin(); it != selectedItems.end(); ++it)
    {
        LLObjectBridge *view_model = dynamic_cast<LLObjectBridge *>((*it)->getViewModelItem());

        if(view_model && view_model->getUUID().notNull())
        {
            results.push_back(view_model->getUUID());
        }
        else
        {
            non_object++;
        }
    }
    if (non_object == 0)
    {
        ids = results;
        return true;
    }
    return false;
}


void LLInventoryAction::doToSelected(LLInventoryModel* model, LLFolderView* root, const std::string& action, bool user_confirm,
                                   std::shared_ptr<SelectionSnapshot> selection_snapshot)
{
    if (!root) return;
    // Snapshot callers own an isolated root. Keep it alive across confirmation dialogs, and
    // never fall back to a different inventory/gallery window if its selection disappears.
    const auto root_handle = root->getHandle();
    const auto confirm_action = [model, root_handle, action, selection_snapshot](const LLSD& notification, const LLSD& response)
    {
        if (LLNotificationsUtil::getSelectedOption(notification, response) == 0 && !root_handle.isDead())
            doToSelected(model, root_handle.get(), action, false, selection_snapshot);
    };
    const auto confirm_delete = [root_handle, selection_snapshot](const LLSD& notification, const LLSD& response)
    {
        onItemsRemovalConfirmation(notification, response, root_handle);
    };
    std::set<LLFolderViewItem*> selected_items = root->getSelectionList();
    if (selected_items.empty()
        && (selection_snapshot || (action != "wear"
        && action != "wear_add"
        && !isRemoveAction(action))))
    {
        // Was item removed while user was checking menu?
        // "wear" and removal exlusions are due to use of
        // getInventorySelectedUUIDs() below
        LL_WARNS("Inventory") << "Menu tried to operate on empty selection" << LL_ENDL;

        if (("copy" == action) || ("cut" == action))
        {
            LLClipboard::instance().reset();
        }

        return;
    }

    // Prompt the user and check for authorization for some marketplace active listing edits
    if (user_confirm && (("delete" == action) || ("cut" == action) || ("rename" == action) || ("properties" == action) || ("task_properties" == action) || ("open" == action)))
    {
        std::set<LLFolderViewItem*>::iterator set_iter = selected_items.begin();
        LLFolderViewModelItemInventory * viewModel = NULL;
        for (; set_iter != selected_items.end(); ++set_iter)
        {
            viewModel = dynamic_cast<LLFolderViewModelItemInventory *>((*set_iter)->getViewModelItem());
            if (viewModel && (depth_nesting_in_marketplace(viewModel->getUUID()) >= 0))
            {
                break;
            }
        }
        if (set_iter != selected_items.end())
        {
            if ("open" == action)
            {
                if (get_can_item_be_worn(viewModel->getUUID()))
                {
                    // Wearing an object from any listing, active or not, is verbotten
                    LLNotificationsUtil::add("AlertMerchantListingCannotWear");
                    return;
                }
                // Note: we do not prompt for change when opening items (e.g. textures or note cards) on the marketplace...
            }
            else if (LLMarketplaceData::instance().isInActiveFolder(viewModel->getUUID()) ||
                     LLMarketplaceData::instance().isListedAndActive(viewModel->getUUID()))
            {
                // If item is in active listing, further confirmation is required
                if ((("cut" == action) || ("delete" == action)) && (LLMarketplaceData::instance().isListed(viewModel->getUUID()) || LLMarketplaceData::instance().isVersionFolder(viewModel->getUUID())))
                {
                    // Cut or delete of the active version folder or listing folder itself will unlist the listing so ask that question specifically
                    LLNotificationsUtil::add("ConfirmMerchantUnlist", LLSD(), LLSD(), confirm_action);
                    return;
                }
                // Any other case will simply modify but not unlist a listing
                LLNotificationsUtil::add("ConfirmMerchantActiveChange", LLSD(), LLSD(), confirm_action);
                return;
            }
            // Cutting or deleting a whole listing needs confirmation as SLM will be archived and inaccessible to the user
            else if (LLMarketplaceData::instance().isListed(viewModel->getUUID()) && (("cut" == action) || ("delete" == action)))
            {
                LLNotificationsUtil::add("ConfirmListingCutOrDelete", LLSD(), LLSD(), confirm_action);
                return;
            }
        }
    }
    // Copying to the marketplace needs confirmation if nocopy items are involved
    if (user_confirm && ("copy_to_marketplace_listings" == action))
    {
        std::set<LLFolderViewItem*>::iterator set_iter = selected_items.begin();
        LLFolderViewModelItemInventory * viewModel = dynamic_cast<LLFolderViewModelItemInventory *>((*set_iter)->getViewModelItem());
        if (contains_nocopy_items(viewModel->getUUID()))
        {
            LLNotificationsUtil::add("ConfirmCopyToMarketplace", LLSD(), LLSD(), [model, root_handle, selection_snapshot](const LLSD& notification, const LLSD& response)
            {
                const S32 option = LLNotificationsUtil::getSelectedOption(notification, response);
                if ((option == 0 || option == 1) && !root_handle.isDead())
                    doToSelected(model, root_handle.get(), option == 0 ? "copy_or_move_to_marketplace_listings" : "copy_to_marketplace_listings", false, selection_snapshot);
            });
            return;
        }
    }

    // Keep track of the marketplace folders that will need update of their status/name after the operation is performed
    buildMarketplaceFolders(root);

    if ("rename" == action)
    {
        if (selection_snapshot && selection_snapshot->rename) selection_snapshot->rename();
        else root->startRenamingSelectedItem();
        // Update the marketplace listings that have been affected by the operation
        updateMarketplaceFolders();
        return;
    }

    if ("delete" == action)
    {
        const LLUUID &marketplacelistings_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_MARKETPLACE_LISTINGS);
        bool marketplacelistings_item = false;
        bool has_worn = false;
        bool needs_replacement = false;
        LLAllDescendentsPassedFilter f;
        for (std::set<LLFolderViewItem*>::iterator it = selected_items.begin(); (it != selected_items.end()) && (f.allDescendentsPassedFilter()); ++it)
        {
            if (LLFolderViewFolder* folder = dynamic_cast<LLFolderViewFolder*>(*it))
            {
                folder->applyFunctorRecursively(f);
            }
            LLFolderViewModelItemInventory * viewModel = dynamic_cast<LLFolderViewModelItemInventory *>((*it)->getViewModelItem());
            LLUUID obj_id = viewModel->getUUID();
            if (viewModel && gInventory.isObjectDescendentOf(obj_id, marketplacelistings_id))
            {
                marketplacelistings_item = true;
                break;
            }

            LLViewerInventoryCategory* cat = gInventory.getCategory(obj_id);
            if (cat)
            {
                LLInventoryModel::cat_array_t categories;
                LLInventoryModel::item_array_t items;

                gInventory.collectDescendents(obj_id, categories, items, false);

                for (LLInventoryModel::item_array_t::value_type& item : items)
                {
                    if (!item->getIsLinkType() && get_is_item_worn(item))
                    {
                        has_worn = true;
                        LLWearableType::EType type = item->getWearableType();
                        if (type == LLWearableType::WT_SHAPE
                            || type == LLWearableType::WT_SKIN
                            || type == LLWearableType::WT_HAIR
                            || type == LLWearableType::WT_EYES)
                        {
                            needs_replacement = true;
                            break;
                        }
                    }
                }
                if (needs_replacement)
                {
                    break;
                }
            }
            LLViewerInventoryItem* item = gInventory.getItem(obj_id);
            if (item && !item->getIsLinkType() && get_is_item_worn(item))
            {
                has_worn = true;
                LLWearableType::EType type = item->getWearableType();
                if (type == LLWearableType::WT_SHAPE
                    || type == LLWearableType::WT_SKIN
                    || type == LLWearableType::WT_HAIR
                    || type == LLWearableType::WT_EYES)
                {
                    needs_replacement = true;
                    break;
                }
            }
        }
        // Fall through to the generic confirmation if the user choose to ignore the specialized one
        if (needs_replacement)
        {
            LLNotificationsUtil::add("CantDeleteRequiredClothing");
        }
        else if (has_worn)
        {
            LLSD payload;
            payload["has_worn"] = true;
            LLNotificationsUtil::add("DeleteWornItems", LLSD(), payload, confirm_delete);
        }
        else if ( (!f.allDescendentsPassedFilter()) && !marketplacelistings_item && (!LLNotifications::instance().getIgnored("DeleteFilteredItems")) )
        {
            LLNotificationsUtil::add("DeleteFilteredItems", LLSD(), LLSD(), confirm_delete);
        }
        else
        {
            if (!sDeleteConfirmationDisplayed) // ask for the confirmation at least once per session
            {
                LLNotifications::instance().setIgnored("DeleteItems", false);
                sDeleteConfirmationDisplayed = true;
            }

            LLSD args;
            args["QUESTION"] = LLTrans::getString(root->getSelectedCount() > 1 ? "DeleteItems" :  "DeleteItem");
            LLNotificationsUtil::add("DeleteItems", args, LLSD(), confirm_delete);
        }
        // Note: marketplace listings will be updated in the callback if delete confirmed
        return;
    }
    if (("copy" == action) || ("cut" == action))
    {
        // Clear the clipboard before we start adding things on it
        LLClipboard::instance().reset();
    }
    if ("replace_links" == action)
    {
        LLSD params;
        if (root->getSelectedCount() == 1)
        {
            LLFolderViewItem* folder_item = root->getSelectedItems().front();
            LLInvFVBridge* bridge = (LLInvFVBridge*)folder_item->getViewModelItem();

            if (bridge)
            {
                LLInventoryObject* obj = bridge->getInventoryObject();
                if (obj && obj->getType() != LLAssetType::AT_CATEGORY && obj->getActualType() != LLAssetType::AT_LINK_FOLDER)
                {
                    params = LLSD(obj->getUUID());
                }
            }
        }
        LLFloaterReg::showInstance("linkreplace", params);
        return;
    }

    static const std::string change_folder_string = "change_folder_type_";
    if (action.length() > change_folder_string.length() &&
        (action.compare(0,change_folder_string.length(),"change_folder_type_") == 0))
    {
        LLFolderType::EType new_folder_type = LLViewerFolderType::lookupTypeFromXUIName(action.substr(change_folder_string.length()));
        LLFolderViewModelItemInventory* inventory_item = static_cast<LLFolderViewModelItemInventory*>(root->getViewModelItem());
        LLViewerInventoryCategory *cat = model->getCategory(inventory_item->getUUID());
        if (!cat) return;
        if (!inventory_operation_admitted(cat->changeType(new_folder_type))) return;
        // Update the marketplace listings that have been affected by the operation
        updateMarketplaceFolders();
        return;
    }


    LLMultiPreview* multi_previewp = NULL;
    LLMultiItemProperties* multi_itempropertiesp = nullptr;

    if (("task_open" == action  || "open" == action) && selected_items.size() > 1)
    {
        bool open_multi_preview = true;

        if ("open" == action)
        {
            for (std::set<LLFolderViewItem*>::iterator set_iter = selected_items.begin(); set_iter != selected_items.end(); ++set_iter)
            {
                LLFolderViewItem* folder_item = *set_iter;
                if (folder_item)
                {
                    LLInvFVBridge* bridge = dynamic_cast<LLInvFVBridge*>(folder_item->getViewModelItem());
                    if (!bridge || !bridge->isMultiPreviewAllowed())
                    {
                        open_multi_preview = false;
                        break;
                    }
                }
            }
        }

        if (open_multi_preview)
        {
            multi_previewp = new LLMultiPreview();
            gFloaterView->addChild(multi_previewp);

            LLFloater::setFloaterHost(multi_previewp);
        }

    }
    else if (("task_properties" == action || "properties" == action) && selected_items.size() > 1)
    {
        multi_itempropertiesp = new LLMultiItemProperties("item_properties");
        gFloaterView->addChild(multi_itempropertiesp);
        LLFloater::setFloaterHost(multi_itempropertiesp);
    }

    // The panel the command comes from owns the selection. Asking "the active inventory panel"
    // (the main inventory) is only right when that is the same panel; any other panel (the
    // Favorite Wearables window, #1132) would otherwise wear / remove the main inventory's
    // selection. With nothing selected here (menu closed, wear/remove only) keep the old lookup.
    std::set<LLUUID> selected_uuid_set;
    for (LLFolderViewItem* selected_item : selected_items)
    {
        const LLFolderViewModelItemInventory* selected_model = selected_item
            ? dynamic_cast<const LLFolderViewModelItemInventory*>(selected_item->getViewModelItem()) : nullptr;
        if (selected_model)
        {
            selected_uuid_set.insert(selected_model->getUUID());
        }
    }
    if (selected_uuid_set.empty() && !selection_snapshot)
    {
        selected_uuid_set = LLAvatarActions::getInventorySelectedUUIDs();
    }

    // copy list of applicable items into a vector for bulk handling
    uuid_vec_t ids;
    if (action == "wear" || action == "wear_add")
    {
        const LLUUID trash_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
        const LLUUID mp_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_MARKETPLACE_LISTINGS);
        std::copy_if(selected_uuid_set.begin(),
            selected_uuid_set.end(),
            std::back_inserter(ids),
            [trash_id, mp_id](LLUUID id)
        {
            if (get_is_item_worn(id)
                || LLAppearanceMgr::instance().getIsInCOF(id)
                || gInventory.isObjectDescendentOf(id, trash_id))
            {
                return false;
            }
            if (mp_id.notNull() && gInventory.isObjectDescendentOf(id, mp_id))
            {
                return false;
            }
            LLInventoryObject* obj = (LLInventoryObject*)gInventory.getObject(id);
            if (!obj)
            {
                return false;
            }
            if (obj->getIsLinkType() && gInventory.isObjectDescendentOf(obj->getLinkedUUID(), trash_id))
            {
                return false;
            }
            if (obj->getIsLinkType() && LLAssetType::lookupIsLinkType(obj->getType()))
            {
                // missing
                return false;
            }
            return true;
        }
        );
    }
    else if (isRemoveAction(action))
    {
        std::copy_if(selected_uuid_set.begin(),
            selected_uuid_set.end(),
            std::back_inserter(ids),
            [](LLUUID id)
        {
            return get_is_item_worn(id);
        }
        );
    }
    else
    {
        for (std::set<LLFolderViewItem*>::iterator it = selected_items.begin(), end_it = selected_items.end();
            it != end_it;
            ++it)
        {
            ids.push_back(static_cast<LLFolderViewModelItemInventory*>((*it)->getViewModelItem())->getUUID());
        }
    }

    // Check for actions that get handled in bulk
    if (action == "wear")
    {
        wear_multiple(ids, true);
    }
    else if (action == "wear_add")
    {
        wear_multiple(ids, false);
    }
    else if (isRemoveAction(action))
    {
        LLAppearanceMgr::instance().removeItemsFromAvatar(ids);
    }
    else if ("save_selected_as" == action)
    {
        (new LLDirPickerThread([selected_items, model, selection_snapshot](const std::vector<std::string>& filenames, std::string)
        {
            saveMultipleTextures(filenames, selected_items, model);
        }, std::string()))->getFile();
    }
    else if ("new_folder_from_selected" == action)
    {
        LLInventoryObject* first_item = gInventory.getObject(*ids.begin());
        if (!first_item)
        {
            return;
        }
        const LLUUID& parent_uuid = first_item->getParentUUID();
        for (uuid_vec_t::const_iterator it = ids.begin(); it != ids.end(); ++it)
        {
            LLInventoryObject *item = gInventory.getObject(*it);
            if (!item || item->getParentUUID() != parent_uuid)
            {
                LLNotificationsUtil::add("SameFolderRequired");
                return;
            }
        }

        LLSD args;
        args["DESC"] = LLTrans::getString("New Folder");

        LLNotificationsUtil::add("CreateSubfolder", args, LLSD(),
            [ids](const LLSD& notification, const LLSD& response)
        {
            S32 opt = LLNotificationsUtil::getSelectedOption(notification, response);
            if (opt == 0)
            {
                std::string settings_name = response["message"].asString();

                LLInventoryObject::correctInventoryName(settings_name);
                if (settings_name.empty())
                {
                    settings_name = LLTrans::getString("New Folder");
                }
                move_items_to_new_subfolder(ids, settings_name);
            }
        });
    }
    else if ("ungroup_folder_items" == action)
    {
        if (ids.size() == 1)
        {
            ungroup_folder_items(*ids.begin());
        }
    }
    else if ("add_to_favorites" == action)
    {
        for (const LLUUID& id : ids)
        {
            set_favorite(id, true);
        }
    }
    else if ("remove_from_favorites" == action)
    {
        for (const LLUUID& id : ids)
        {
            set_favorite(id, false);
        }
    }
    // <GMDX>
    else if ("gmdx_pin_toolbar" == action)
    {
        GMDXToolbarPins::pin(ids);
    }
    // </GMDX>
    else if ("add_to_favorite_wearables" == action)
    {
        // links to the originals in the favorites folder; nothing is moved or copied (#1132)
        SLWearableFavorites::add(ids);
    }
    else if ("remove_from_favorite_wearables" == action)
    {
        // removes the favorite LINKS only (#1132)
        SLWearableFavorites::remove(ids);
    }
    else if ("thumbnail" == action)
    {
        if (selected_items.size() > 0)
        {
            LLSD data;
            std::set<LLFolderViewItem*>::iterator set_iter;
            for (set_iter = selected_items.begin(); set_iter != selected_items.end(); ++set_iter)
            {
                LLFolderViewItem* folder_item = *set_iter;
                if (!folder_item) continue;
                LLInvFVBridge* bridge = (LLInvFVBridge*)folder_item->getViewModelItem();
                if (!bridge) continue;
                data.append(bridge->getUUID());
            }
            LLFloaterReg::showInstance("change_item_thumbnail", data);
        }
    }
    else
    {
        std::set<LLFolderViewItem*>::iterator set_iter;
        for (set_iter = selected_items.begin(); set_iter != selected_items.end(); ++set_iter)
        {
            LLFolderViewItem* folder_item = *set_iter;
            if(!folder_item) continue;
            LLInvFVBridge* bridge = (LLInvFVBridge*)folder_item->getViewModelItem();
            if(!bridge) continue;
            bridge->performAction(model, action);
        }
        if(root->isSingleFolderMode() && selected_items.empty())
        {
            LLInvFVBridge* bridge = (LLInvFVBridge*)root->getViewModelItem();
            if(bridge)
            {
                bridge->performAction(model, action);
            }
        }
    }

    // Update the marketplace listings that have been affected by the operation
    updateMarketplaceFolders();

    LLFloater::setFloaterHost(NULL);
    if (multi_previewp)
    {
        multi_previewp->openFloater(LLSD());
    }
    else if (multi_itempropertiesp)
    {
        multi_itempropertiesp->openFloater(LLSD());
    }
}

void LLInventoryAction::saveMultipleTextures(const std::vector<std::string>& filenames, std::set<LLFolderViewItem*> selected_items, LLInventoryModel* model)
{
    gSavedSettings.setString("TextureSaveLocation", filenames[0]);

    LLMultiPreview* multi_previewp = new LLMultiPreview();
    gFloaterView->addChild(multi_previewp);

    LLFloater::setFloaterHost(multi_previewp);

    std::map<std::string, S32> tex_names_map;
    std::set<LLFolderViewItem*>::iterator set_iter;

    for (set_iter = selected_items.begin(); set_iter != selected_items.end(); ++set_iter)
    {
        LLFolderViewItem* folder_item = *set_iter;
        if(!folder_item) continue;
        LLTextureBridge* bridge = (LLTextureBridge*)folder_item->getViewModelItem();
        if(!bridge) continue;

        std::string tex_name = bridge->getName();
        if(!tex_names_map.insert(std::pair<std::string, S32>(tex_name, 0)).second)
        {
            tex_names_map[tex_name]++;
            bridge->setFileName(tex_name + llformat("_%.3d", tex_names_map[tex_name]));
        }
        bridge->performAction(model, "save_selected_as");
    }

    LLFloater::setFloaterHost(NULL);
    if (multi_previewp)
    {
        multi_previewp->openFloater(LLSD());
    }
}

void LLInventoryAction::removeItemFromDND(LLFolderView* root)
{
    if(gAgent.isDoNotDisturb())
    {
        //Get selected items
        LLFolderView::selected_items_t selectedItems = root->getSelectedItems();
        LLFolderViewModelItemInventory * viewModel = NULL;

        //If user is in DND and deletes item, make sure the notification is not displayed by removing the notification
        //from DND history and .xml file. Once this is done, upon exit of DND mode the item deleted will not show a notification.
        for(LLFolderView::selected_items_t::iterator it = selectedItems.begin(); it != selectedItems.end(); ++it)
        {
            viewModel = dynamic_cast<LLFolderViewModelItemInventory *>((*it)->getViewModelItem());

            if(viewModel && viewModel->getUUID().notNull())
            {
                //Will remove the item offer notification
                LLDoNotDisturbNotificationStorage::instance().removeNotification(LLDoNotDisturbNotificationStorage::offerName, viewModel->getUUID());
            }
        }
    }
}

void LLInventoryAction::fileUploadLocation(const LLUUID& dest_id, const std::string& action)
{
    if (action == "def_model")
    {
        gSavedPerAccountSettings.setString("ModelUploadFolder", dest_id.asString());
    }
    else if (action == "def_texture")
    {
        gSavedPerAccountSettings.setString("TextureUploadFolder", dest_id.asString());
    }
    else if (action == "def_sound")
    {
        gSavedPerAccountSettings.setString("SoundUploadFolder", dest_id.asString());
    }
    else if (action == "def_animation")
    {
        gSavedPerAccountSettings.setString("AnimationUploadFolder", dest_id.asString());
    }
    else if (action == "def_pbr_material")
    {
        gSavedPerAccountSettings.setString("PBRUploadFolder", dest_id.asString());
    }
    else if (action == "def_accepted_inventory")
    {
        // Preferences > Chat > Alerts > Put accepted items in. Picking a folder here turns
        // "A folder I choose" on if accepted items were going to their usual folders.
        std::string reason;
        if (!SLAcceptDestination::isUsableFolder(dest_id, &reason))
        {
            LL_WARNS("Inventory") << "Folder " << dest_id << " can't hold accepted items: " << reason << LL_ENDL;
            return;
        }
        gSavedPerAccountSettings.setString("AcceptedInventoryFolder", dest_id.asString());
        if (gSavedSettings.getS32("AcceptedInventoryDestination") == SLAcceptDestination::MODE_DEFAULT)
        {
            gSavedSettings.setS32("AcceptedInventoryDestination", SLAcceptDestination::MODE_CHOSEN);
        }
    }
    else if (action == "upload_texture")
    {
        LLFilePickerReplyThread::startPicker(boost::bind(&upload_single_file, _1, _2, dest_id), LLFilePicker::FFLOAD_IMAGE, false);
    }
    else if (action == "upload_sound")
    {
        LLFilePickerReplyThread::startPicker(boost::bind(&upload_single_file, _1, _2, dest_id), LLFilePicker::FFLOAD_WAV, false);
    }
    else if (action == "upload_animation")
    {
        LLFilePickerReplyThread::startPicker(boost::bind(&upload_single_file, _1, _2, dest_id), LLFilePicker::FFLOAD_ANIM, false);
    }
    else if (action == "upload_model")
    {
        LLFloaterModelPreview::showModelPreview(dest_id);
    }
    else if (action == "upload_model_bulk")
    {
        LLFloaterMeshBulkUpload::showBulkUpload(dest_id);
    }
    else if (action == "upload_pbr_material")
    {
        LLMaterialEditor::importMaterial(dest_id);
    }
    else if (action == "upload_bulk")
    {
        LLFilePickerReplyThread::startPicker(boost::bind(&upload_bulk, _1, _2, true, dest_id), LLFilePicker::FFLOAD_ALL, true);
    }
}

void LLInventoryAction::onItemsRemovalConfirmation(const LLSD& notification, const LLSD& response, LLHandle<LLFolderView> root)
{
    S32 option = LLNotificationsUtil::getSelectedOption(notification, response);
    if (option == 0 && !root.isDead() && !root.get()->isDead())
    {
        bool has_worn = notification["payload"]["has_worn"].asBoolean();
        LLFolderView* folder_root = root.get();
        //Need to remove item from DND before item is removed from root folder view
        //because once removed from root folder view the item is no longer a selected item
        removeItemFromDND(folder_root);

        // removeSelectedItems will change selection, collect worn items beforehand
        uuid_vec_t worn;
        uuid_vec_t item_deletion_list;
        uuid_vec_t cat_deletion_list;
        if (has_worn)
        {
            //Get selected items
            LLFolderView::selected_items_t selectedItems = folder_root->getSelectedItems();

            //If user is in DND and deletes item, make sure the notification is not displayed by removing the notification
            //from DND history and .xml file. Once this is done, upon exit of DND mode the item deleted will not show a notification.
            for (LLFolderView::selected_items_t::iterator it = selectedItems.begin(); it != selectedItems.end(); ++it)
            {
                LLFolderViewModelItemInventory* viewModel = dynamic_cast<LLFolderViewModelItemInventory*>((*it)->getViewModelItem());

                LLUUID obj_id = viewModel->getUUID();
                LLViewerInventoryCategory* cat = gInventory.getCategory(obj_id);
                bool cat_has_worn = false;
                if (cat)
                {
                    LLInventoryModel::cat_array_t categories;
                    LLInventoryModel::item_array_t items;

                    gInventory.collectDescendents(obj_id, categories, items, false);

                    for (LLInventoryModel::item_array_t::value_type& item : items)
                    {
                        if (get_is_item_worn(item))
                        {
                            worn.push_back(item->getUUID());
                            cat_has_worn = true;
                        }
                    }
                    if (cat_has_worn)
                    {
                        cat_deletion_list.push_back(obj_id);
                    }
                }
                LLViewerInventoryItem* item = gInventory.getItem(obj_id);
                if (item && get_is_item_worn(item))
                {
                    worn.push_back(obj_id);
                    item_deletion_list.push_back(obj_id);
                }
            }
        }

        // removeSelectedItems will check if items are worn before deletion,
        // don't 'unwear' yet to prevent race conditions from unwearing
        // and removing simultaneously
        folder_root->removeSelectedItems();

        // unwear then delete the rest
        if (!worn.empty())
        {
            // should fire once after every item gets detached
            LLAppearanceMgr::instance().removeItemsFromAvatar(worn,
                                                              [item_deletion_list, cat_deletion_list]()
                                                              {
                                                                  for (const LLUUID& id : item_deletion_list)
                                                                  {
                                                                      gInventory.removeItem(id);
                                                                  }
                                                                  for (const LLUUID& id : cat_deletion_list)
                                                                  {
                                                                      gInventory.removeCategory(id);
                                                                  }
                                                              });
        }

        // Update the marketplace listings that have been affected by the operation
        updateMarketplaceFolders();
    }
}

void LLInventoryAction::buildMarketplaceFolders(LLFolderView* root)
{
    // Make a list of all marketplace folders containing the elements in the selected list
    // as well as the elements themselves.
    // Once those elements are updated (cut, delete in particular but potentially any action), their
    // containing folder will need to be updated as well as their initially containing folder. For
    // instance, moving a stock folder from a listed folder to another will require an update of the
    // target listing *and* the original listing. So we need to keep track of both.
    // Note: do not however put the marketplace listings root itself in this list or the whole marketplace data will be rebuilt.
    sMarketplaceFolders.clear();
    const LLUUID &marketplacelistings_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_MARKETPLACE_LISTINGS);
    if (marketplacelistings_id.isNull())
    {
        return;
    }

    std::set<LLFolderViewItem*> selected_items = root->getSelectionList();
    std::set<LLFolderViewItem*>::iterator set_iter = selected_items.begin();
    LLFolderViewModelItemInventory * viewModel = NULL;
    for (; set_iter != selected_items.end(); ++set_iter)
    {
        viewModel = dynamic_cast<LLFolderViewModelItemInventory *>((*set_iter)->getViewModelItem());
        if (!viewModel) continue;
        LLInventoryObject* inv_obj = viewModel->getInventoryObject();
        if (!inv_obj) continue;
        if (gInventory.isObjectDescendentOf(inv_obj->getParentUUID(), marketplacelistings_id))
        {
            const LLUUID &parent_id = inv_obj->getParentUUID();
            if (parent_id != marketplacelistings_id)
            {
                sMarketplaceFolders.push_back(parent_id);
            }
            const LLUUID &curr_id = inv_obj->getUUID();
            if (curr_id != marketplacelistings_id)
            {
                sMarketplaceFolders.push_back(curr_id);
            }
        }
    }
    // Suppress dupes in the list so we won't update listings twice
    sMarketplaceFolders.sort();
    sMarketplaceFolders.unique();
}

void LLInventoryAction::updateMarketplaceFolders()
{
    while (!sMarketplaceFolders.empty())
    {
        update_marketplace_category(sMarketplaceFolders.back());
        sMarketplaceFolders.pop_back();
    }
}


