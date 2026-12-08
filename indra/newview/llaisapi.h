/**
 * @file llaisapi.h
 * @brief classes and functions for interfacing with the v3+ ais inventory service.
 *
 * $LicenseInfo:firstyear=2013&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2013, Linden Research, Inc.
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

#ifndef LL_LLAISAPI_H
#define LL_LLAISAPI_H

#include "lluuid.h"
#include <map>
#include <set>
#include <string>
#include "llviewerinventory.h"
#include "llcorehttputil.h"
#include "llcoproceduremanager.h"

class AISAPI
{
public:
    static const S32 HTTP_TIMEOUT;
    typedef enum {
        INVENTORY,
        LIBRARY
    } ITEM_TYPE;

    typedef boost::function<void(const LLUUID &invItem)>    completion_t;
    // Optional failure handler (RemoveCategory / PurgeDescendents only). When one
    // is passed and the request fails, it is called INSTEAD of the completion
    // callback (callers that pass none keep the old "completion fires regardless"
    // behaviour). http_status is the HTTP status (or an internal error code),
    // error_description the server's "error_description" field, if any.
    typedef boost::function<void(S32 http_status, const std::string& error_description)> failure_t;

    // The server's refusal to delete a folder tree with too many subfolders in one
    // request (403 "Too many subcategories in request"; Empty Trash on a 14k-folder
    // Trash). Nothing is deleted when this is returned.
    static bool isTooManySubcategories(S32 http_status, const std::string& error_description);

    static bool isAvailable();
    static void getCapNames(LLSD& capNames);

    static LLAdmission CreateInventory(const LLUUID& parentId, const LLSD& newInventory, const completion_t& callback = completion_t(), size_t retainedCallbackBytes = 0);
    static LLAdmission SlamFolder(const LLUUID& folderId, const LLSD& newInventory, const completion_t& callback = completion_t());
    static LLAdmission RemoveCategory(const LLUUID &categoryId, const completion_t& callback = completion_t(), const failure_t& failure = failure_t());
    static LLAdmission RemoveItem(const LLUUID &itemId, const completion_t& callback = completion_t());
    static LLAdmission PurgeDescendents(const LLUUID &categoryId, const completion_t& callback = completion_t(), const failure_t& failure = failure_t());
    static LLAdmission UpdateCategory(const LLUUID &categoryId, const LLSD &updates, const completion_t& callback = completion_t());
    static LLAdmission UpdateItem(const LLUUID &itemId, const LLSD &updates, const completion_t& callback = completion_t());
    static LLAdmission FetchItem(const LLUUID &itemId, ITEM_TYPE type, const completion_t& callback = completion_t());
    static LLAdmission FetchCategoryChildren(const LLUUID &catId, ITEM_TYPE type = AISAPI::ITEM_TYPE::INVENTORY, bool recursive = false, const completion_t& callback = completion_t(), S32 depth = 0);
    static LLAdmission FetchCategoryChildren(const std::string &identifier, bool recursive = false, const completion_t& callback = completion_t(), S32 depth = 0);
    static LLAdmission FetchCategoryCategories(const LLUUID &catId, ITEM_TYPE type = AISAPI::ITEM_TYPE::INVENTORY, bool recursive = false, const completion_t& callback = completion_t(), S32 depth = 0);
    static LLAdmission FetchCategorySubset(const LLUUID& catId, const uuid_vec_t& specificChildren, ITEM_TYPE type = AISAPI::ITEM_TYPE::INVENTORY, bool recursive = false, const completion_t& callback = completion_t(), S32 depth = 0);
    static LLAdmission FetchCOF(const completion_t& callback = completion_t());
    static LLAdmission FetchCategoryLinks(const LLUUID &catId, const completion_t& callback = completion_t());
    static LLAdmission FetchOrphans(const completion_t& callback = completion_t() );
    static LLAdmission CopyLibraryCategory(const LLUUID& sourceId, const LLUUID& destId, bool copySubfolders, const completion_t& callback = completion_t());

    typedef enum {
        COPYINVENTORY,
        SLAMFOLDER,
        REMOVECATEGORY,
        REMOVEITEM,
        PURGEDESCENDENTS,
        UPDATECATEGORY,
        UPDATEITEM,
        COPYLIBRARYCATEGORY,
        CREATEINVENTORY,
        FETCHITEM,
        FETCHCATEGORYCHILDREN,
        FETCHCATEGORYCATEGORIES,
        FETCHCATEGORYSUBSET,
        FETCHCOF,
        FETCHORPHANS,
        FETCHCATEGORYLINKS
    } COMMAND_TYPE;

private:
    static const std::string INVENTORY_CAP_NAME;
    static const std::string LIBRARY_CAP_NAME;

    typedef boost::function < LLSD (LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t, LLCore::HttpRequest::ptr_t,
        const std::string, LLSD, LLCore::HttpOptions::ptr_t, LLCore::HttpHeaders::ptr_t) > invokationFn_t;

    static LLAdmission EnqueueAISCommand(const std::string& procName,
        const LLCoprocedureManager::CoProcedureFactory& construct, size_t retainedBytes, COMMAND_TYPE type);
    static void onUpdateReceived(const LLSD& update, COMMAND_TYPE type, const LLSD& request_body);

    static std::string getInvCap();
    static std::string getLibCap();

    static LLSD invokeWithAdmissionWait(const LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t& adapter,
        const invokationFn_t& invoke, const LLCore::HttpRequest::ptr_t& request,
        const std::string& url, const LLSD& body, const LLCore::HttpOptions::ptr_t& options,
        const LLCore::HttpHeaders::ptr_t& headers);

    static void InvokeAISCommandCoro(LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t httpAdapter,
        invokationFn_t invoke, std::string url, LLUUID targetId, LLSD body,
        completion_t callback, COMMAND_TYPE type);
    static void InvokeAISCommandCoroEx(LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t httpAdapter,
        invokationFn_t invoke, std::string url, LLUUID targetId, LLSD body,
        completion_t callback, COMMAND_TYPE type, failure_t failure);

};

class AISUpdate
{
public:
    AISUpdate(const LLSD& update, AISAPI::COMMAND_TYPE type, const LLSD& request_body);
    void parseUpdate(const LLSD& update);
    void parseMeta(const LLSD& update);
    void parseContent(const LLSD& update);
// [SL:KB] - Patch: Appearance-SyncAttach | Checked: Catznip-3.7
    static void parseUUIDArray(const LLSD& content, const std::string& name, uuid_list_t& ids);
// [/SL:KB]
//  void parseUUIDArray(const LLSD& content, const std::string& name, uuid_list_t& ids);
    void parseLink(const LLSD& link_map, S32 depth);
    void parseItem(const LLSD& link_map);
    void parseCategory(const LLSD& link_map, S32 depth);
    void parseDescendentCount(const LLUUID& category_id, LLFolderType::EType type, const LLSD& embedded);
    void parseEmbedded(const LLSD& embedded, S32 depth);
    void parseEmbeddedLinks(const LLSD& links, S32 depth);
    void parseEmbeddedItems(const LLSD& items);
    void parseEmbeddedCategories(const LLSD& categories, S32 depth);
    void parseEmbeddedItem(const LLSD& item);
    void parseEmbeddedCategory(const LLSD& category, S32 depth);
    void doUpdate();
private:
    void clearParseResults();
    void checkTimeout();

    // Fetch can return large packets of data, throttle it to not cause lags
    // Todo: make throttle work over all fetch requests isntead of per-request
    const F32 AIS_EXPIRY_SECONDS = 0.008f;

    typedef std::map<LLUUID,size_t> uuid_int_map_t;
    uuid_int_map_t mCatDescendentDeltas;
    uuid_int_map_t mCatDescendentsKnown;
    uuid_int_map_t mCatVersionsUpdated;

    typedef std::map<LLUUID,LLPointer<LLViewerInventoryItem> > deferred_item_map_t;
    deferred_item_map_t mItemsCreated;
    deferred_item_map_t mItemsLost;
    deferred_item_map_t mItemsUpdated;
    typedef std::map<LLUUID,LLPointer<LLViewerInventoryCategory> > deferred_category_map_t;
    deferred_category_map_t mCategoriesCreated;
    deferred_category_map_t mCategoriesUpdated;

    // These keep track of uuid's mentioned in meta values.
    // Useful for filtering out which content we are interested in.
    uuid_list_t mObjectsDeletedIds;
    uuid_list_t mItemIds;
    uuid_list_t mCategoryIds;
    bool mFetch;
    S32 mFetchDepth;
    LLTimer mTimer;
    AISAPI::COMMAND_TYPE mType;
};

#endif
