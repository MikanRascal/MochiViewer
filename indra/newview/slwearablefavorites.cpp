/**
 * @file slwearablefavorites.cpp
 * @brief Favorite Wearables (#1132): the folder of links behind the Favorite Wearables window.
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

#include "slwearablefavorites.h"

#include <algorithm>
#include <array>
#include "llappviewer.h"
#include <set>
#include <vector>

#include "llcallbacklist.h"
#include "llinventorymodel.h"
#include "llinventorymodelbackgroundfetch.h"
#include "lltimer.h"
#include "llviewerinventory.h"

const std::string SLWearableFavorites::PARENT_FOLDER_NAME = "#Firestorm";
const std::string SLWearableFavorites::FOLDER_NAME = "#Wearable Favorites";

namespace
{
    constexpr F32 FETCH_POLL_SECS = 0.5f;
    constexpr F64 FETCH_TIMEOUT_SECS = 30.0;

    LLUUID find_child_folder(const LLUUID& parent_id, const std::string& name)
    {
        if (parent_id.isNull())
        {
            return LLUUID::null;
        }
        LLInventoryModel::cat_array_t* cats = nullptr;
        LLInventoryModel::item_array_t* items = nullptr;
        gInventory.getDirectDescendentsOf(parent_id, cats, items);
        if (cats)
        {
            for (const LLPointer<LLViewerInventoryCategory>& cat : *cats)
            {
                if (cat->getName() == name)
                {
                    return cat->getUUID();
                }
            }
        }
        return LLUUID::null;
    }

    bool folder_fetched(const LLUUID& cat_id)
    {
        const LLViewerInventoryCategory* cat = gInventory.getCategory(cat_id);
        return cat
            && cat->getVersion() != LLViewerInventoryCategory::VERSION_UNKNOWN
            && cat->getDescendentCount() != LLViewerInventoryCategory::DESCENDENT_COUNT_UNKNOWN
            && cat->getDescendentCount() == cat->getViewerDescendentCount();
    }

    // The original an item stands for (the item itself when it is not a link); null if unknown.
    const LLViewerInventoryItem* original_of(const LLUUID& item_id)
    {
        const LLViewerInventoryItem* item = gInventory.getItem(item_id);
        if (!item)
        {
            return nullptr;
        }
        return gInventory.getItem(item->getLinkedUUID());
    }

    // Every favorite link (an item link inside the favorites folder or one of its subfolders).
    void collect_favorite_links(const LLUUID& folder_id, LLInventoryModel::item_array_t& links)
    {
        if (folder_id.isNull())
        {
            return;
        }
        LLInventoryModel::cat_array_t cats;
        LLInventoryModel::item_array_t items;
        gInventory.collectDescendents(folder_id, cats, items, false);
        for (const LLPointer<LLViewerInventoryItem>& item : items)
        {
            if (item && item->getActualType() == LLAssetType::AT_LINK)
            {
                links.push_back(item);
            }
        }
    }

    // One bounded source controller for folder creation. Accepted mutations
    // wait for their own result; refusal keeps the original callback/stage.
    std::array<SLWearableFavorites::folder_callback_t, 16> sWaiters;
    size_t sWaiterCount = 0;
    bool sBusy = false, sFolderWaiting = false, sFolderPaused = false;
    unsigned sFolderAllocationAttempts = 0;
    F64 sFolderStarted = 0;

    void finish(const LLUUID& folder_id)
    {
        auto waiters = std::move(sWaiters);
        const size_t count = sWaiterCount;
        sWaiterCount = 0;
        sBusy = sFolderWaiting = sFolderPaused = false;
        for (size_t i = 0; i < count; ++i)
            if (waiters[i]) { try { waiters[i](folder_id); } catch (...) {} }
    }

    bool folder_source_tick()
    {
        if (!sBusy) return true;
        if (LLApp::isExiting() || gDisconnected) { finish(LLUUID::null); return true; }
        if (sFolderWaiting || sFolderPaused) return false;
        const LLUUID existing = SLWearableFavorites::getFolderID();
        if (existing.notNull()) { finish(existing); return true; }
        const LLUUID root = gInventory.getRootFolderID();
        const LLUUID parent = find_child_folder(root, SLWearableFavorites::PARENT_FOLDER_NAME);
        if (parent.notNull() && !folder_fetched(parent))
        {
            LLInventoryModelBackgroundFetch::instance().start(parent, true);
            if (LLTimer::getTotalSeconds() - sFolderStarted > FETCH_TIMEOUT_SECS)
            { finish(LLUUID::null); return true; }
            return false;
        }
        const bool creating_parent = parent.isNull();
        auto result = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
        try
        {
            const inventory_func_type callback = [creating_parent](const LLUUID& id)
            {
                sFolderWaiting = false;
                if (id.isNull() || !creating_parent) finish(id);
            };
            sFolderWaiting = true;
            result = gInventory.createNewCategory(creating_parent ? root : parent,
                LLFolderType::FT_NONE, creating_parent ? SLWearableFavorites::PARENT_FOLDER_NAME
                    : SLWearableFavorites::FOLDER_NAME, callback);
        }
        catch (const std::bad_alloc&) {}
        if (result.accepted()) { sFolderAllocationAttempts = 0; return !sBusy; }
        sFolderWaiting = false;
        if (result.code() == LLAdmission::Code::Busy) return false;
        if (result.code() == LLAdmission::Code::AllocationDeferred && ++sFolderAllocationAttempts < 3) return false;
        sFolderPaused = true;
        inventory_operation_admitted(result);
        return false;
    }
}

LLUUID SLWearableFavorites::getFolderID()
{
    const LLUUID parent_id = find_child_folder(gInventory.getRootFolderID(), PARENT_FOLDER_NAME);
    return find_child_folder(parent_id, FOLDER_NAME);
}

LLAdmission SLWearableFavorites::ensureFolder(const folder_callback_t& cb) try
{
    if (!gInventory.isInventoryUsable() || gInventory.getRootFolderID().isNull())
        return LLAdmission::refused(LLAdmission::Code::Unavailable);
    const LLUUID existing = getFolderID();
    if (existing.notNull())
    {
        if (cb) { try { cb(existing); } catch (...) {} }
        return LLAdmission::admitted();
    }
    if (sWaiterCount == sWaiters.size()) return LLAdmission::refused(LLAdmission::Code::Busy);
    // Copy first, and register the one existing poll before publishing source
    // ownership. Failure cannot consume a callback or start a mutation.
    folder_callback_t copied = cb;
    if (!sBusy)
    {
        doPeriodically(folder_source_tick, FETCH_POLL_SECS);
        sBusy = true;
        sFolderWaiting = sFolderPaused = false;
        sFolderAllocationAttempts = 0;
        sFolderStarted = LLTimer::getTotalSeconds();
    }
    sWaiters[sWaiterCount++] = std::move(copied);
    return LLAdmission::admitted();
}
catch (const std::bad_alloc&)
{
    return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
}

bool SLWearableFavorites::canFavorite(const LLUUID& item_id)
{
    const LLViewerInventoryItem* original = original_of(item_id);
    if (!original)
    {
        return false;
    }
    switch (original->getActualType())
    {
        case LLAssetType::AT_CLOTHING:
        case LLAssetType::AT_BODYPART:
        case LLAssetType::AT_OBJECT:
            break;
        default:
            return false;
    }
    const LLUUID trash_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
    if (gInventory.isObjectDescendentOf(original->getUUID(), trash_id)
        || gInventory.isObjectDescendentOf(original->getUUID(), gInventory.getLibraryRootFolderID()))
    {
        return false;
    }
    // Only items of My Inventory (not the library, not another avatar's or an object's contents).
    return gInventory.isObjectDescendentOf(original->getUUID(), gInventory.getRootFolderID());
}

bool SLWearableFavorites::isFavorite(const LLUUID& item_id)
{
    const LLViewerInventoryItem* original = original_of(item_id);
    if (!original)
    {
        return false;
    }
    LLInventoryModel::item_array_t links;
    collect_favorite_links(getFolderID(), links);
    for (const LLPointer<LLViewerInventoryItem>& link : links)
    {
        if (link->getLinkedUUID() == original->getUUID())
        {
            return true;
        }
    }
    return false;
}

namespace
{
    // Current favorites selection is source state, not a queue of closures.
    // At most65536 UUIDs (1MiB payload), one cursor and one folder callback.
    struct FavoritesSource
    {
        uuid_vec_t ids;
        size_t cursor = 0;
        LLUUID folder;
        bool active = false, waiting = false, paused = false, filtered = false, removing = false, folderFailed = false;
        unsigned allocationAttempts = 0;
    } sFavoriteSource;

    bool favorite_source_tick()
    {
        auto& source = sFavoriteSource;
        if (!source.active) return true;
        if (LLApp::isExiting() || gDisconnected)
        { source.ids.clear(); source.active = false; return true; }
        if (source.waiting || source.paused) return false;
        auto result = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
        try
        {
            if (source.folder.isNull())
            {
                source.waiting = true;
                result = SLWearableFavorites::ensureFolder([](const LLUUID& id)
                {
                    sFavoriteSource.waiting = false;
                    sFavoriteSource.folder = id;
                    if (id.isNull())
                    {
                        sFavoriteSource.paused = sFavoriteSource.folderFailed = true;
                        inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::Unavailable));
                    }
                });
                if (result.accepted()) return false;
                source.waiting = false;
            }
            else if (source.removing)
            {
                const LLUUID id = source.ids[source.cursor];
                const auto* item = gInventory.getItem(id);
                if (!item)
                {
                    // Already absent satisfies this source delete intent.
                    result = LLAdmission::admitted();
                }
                else if (item->getActualType() != LLAssetType::AT_LINK
                    || !gInventory.isObjectDescendentOf(id, source.folder))
                {
                    result = LLAdmission::refused(LLAdmission::Code::Unsupported);
                }
                else result = remove_inventory_item(id, LLPointer<LLInventoryCallback>());
                if (result.accepted()) ++source.cursor;
                if (source.cursor == source.ids.size())
                { source.active = false; source.ids.clear(); return true; }
            }
            else
            {
                if (!source.filtered)
                {
                    // One model snapshot per source action, rather than an
                    // O(folder size) lookup for every link of every batch.
                    LLInventoryModel::item_array_t links;
                    collect_favorite_links(source.folder, links);
                    if (links.size() > 65536)
                    {
                        source.paused = true;
                        inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge));
                        return false;
                    }
                    std::set<LLUUID> existing;
                    for (const auto& link : links) existing.insert(link->getLinkedUUID());
                    source.ids.erase(std::remove_if(source.ids.begin(), source.ids.end(),
                        [&](const LLUUID& id) { return existing.count(id); }), source.ids.end());
                    source.filtered = true;
                    if (source.ids.empty()) { source.active = false; return true; }
                }
                LLInventoryObject::const_object_list_t chunk;
                std::array<size_t, 100> positions{};
                size_t scan = source.cursor;
                while (scan < source.ids.size() && scan - source.cursor < 100 && chunk.size() < 100)
                {
                    const LLUUID id = source.ids[scan];
                    const LLViewerInventoryItem* original = original_of(id);
                    if (!original || !SLWearableFavorites::canFavorite(id))
                    {
                        source.paused = true;
                        inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::Unsupported));
                        return false;
                    }
                    positions[chunk.size()] = scan + 1;
                    chunk.push_back(LLConstPointer<LLInventoryObject>(original));
                    ++scan;
                }
                if (chunk.empty()) { source.cursor = scan; result = LLAdmission::admitted(); }
                else
                {
                    size_t cursor = 0;
                    result = link_inventory_array_verified(source.folder, chunk,
                        LLPointer<LLInventoryCallback>(), cursor);
                    if (result.accepted()) source.cursor = positions[cursor - 1];
                }
                if (source.cursor == source.ids.size())
                { source.active = false; source.ids.clear(); return true; }
            }
        }
        catch (const std::bad_alloc&) {}
        if (result.accepted()) { source.allocationAttempts = 0; return false; }
        if (result.code() == LLAdmission::Code::Busy) return false;
        if (result.code() == LLAdmission::Code::AllocationDeferred && ++source.allocationAttempts < 3) return false;
        source.paused = true;
        inventory_operation_admitted(result);
        return false;
    }
}

void SLWearableFavorites::add(const uuid_vec_t& item_ids)
{
    auto& source = sFavoriteSource;
    if (source.active)
    {
        // Accepted category creation can have committed despite a null result.
        // A retry action may use a positively observed folder, but must never
        // reissue that uncertain create merely because a later snapshot lacks it.
        if (source.folderFailed)
        {
            const LLUUID found = getFolderID();
            if (found.isNull())
            { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::Unavailable)); return; }
            source.folder = found;
            source.folderFailed = false;
        }
        // An explicit source action resumes only pre-admission held work.
        source.paused = sFolderPaused = false;
        source.allocationAttempts = sFolderAllocationAttempts = 0;
        inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::Busy));
        return;
    }
    if (item_ids.size() > 65536)
    { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    try
    {
        uuid_vec_t ids;
        ids.reserve(item_ids.size());
        std::set<LLUUID> seen;
        for (const auto& id : item_ids)
        {
            const auto* original = original_of(id);
            if (original && canFavorite(id) && seen.insert(original->getUUID()).second)
                ids.push_back(original->getUUID());
        }
        if (ids.empty()) return;
        doPeriodically(favorite_source_tick, 0.25f);
        source.ids = std::move(ids);
        source.cursor = 0;
        source.folder.setNull();
        source.waiting = source.paused = source.filtered = source.removing = source.folderFailed = false;
        source.allocationAttempts = 0;
        source.active = true;
    }
    catch (const std::bad_alloc&)
    { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
}

void SLWearableFavorites::remove(const uuid_vec_t& item_ids)
{
    auto& source = sFavoriteSource;
    if (source.active)
    {
        if (source.folderFailed)
        { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::Unavailable)); return; }
        source.paused = sFolderPaused = false;
        source.allocationAttempts = sFolderAllocationAttempts = 0;
        inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::Busy));
        return;
    }
    if (item_ids.size() > 65536)
    { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
    try
    {
        const LLUUID folder_id = getFolderID();
        if (folder_id.isNull()) return;
        LLInventoryModel::item_array_t links;
        collect_favorite_links(folder_id, links);
        if (links.size() > 65536)
        { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::TooLarge)); return; }
        std::set<LLUUID> selected;
        for (const auto& id : item_ids)
            if (const auto* item = gInventory.getItem(id)) selected.insert(item->getLinkedUUID());
        uuid_vec_t ids;
        ids.reserve(links.size());
        for (const auto& link : links)
            if (selected.count(link->getLinkedUUID())) ids.push_back(link->getUUID());
        if (ids.empty()) return;
        doPeriodically(favorite_source_tick, 0.25f);
        source.ids = std::move(ids);
        source.cursor = 0;
        source.folder = folder_id;
        source.waiting = source.paused = source.folderFailed = false;
        source.filtered = source.removing = true;
        source.allocationAttempts = 0;
        source.active = true;
    }
    catch (const std::bad_alloc&)
    { inventory_operation_admitted(LLAdmission::refused(LLAdmission::Code::AllocationDeferred)); }
}
