/**
 * @file slacceptdestination.cpp
 * @brief Where accepted inventory offers go. See slacceptdestination.h.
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

#include "slacceptdestination.h"

#include "llagent.h"
#include "llappearancemgr.h"
#include "llavatarname.h"
#include "llavatarnamecache.h"
#include "llcachename.h"
#include "llcallbacklist.h"
#include "llframetimer.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llinventorymodelbackgroundfetch.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewermessage.h"
#include "rlvactions.h"
#include "rlvdefines.h"
#include "rlvhandler.h"
#include "rlvlocks.h"

#include <functional>
#include <map>
#include <memory>

namespace
{
    // How often a pending resolution or move looks at the inventory model.
    constexpr F32 POLL_SECONDS = 0.25f;
    // Giver name + parent fetch + folder creation. An object offer's accept waits at most
    // this long; then it goes to the parent folder (or the usual folder).
    constexpr F64 RESOLVE_TIMEOUT_SECONDS = 20.0;
    // A resident's gift must show up in the inventory model within this time to be moved.
    constexpr F64 MOVE_WAIT_SECONDS = 30.0;
    // Unknown accepted writes are retained, never expired into a second create.
    constexpr size_t MAX_PENDING_CREATES = 64;
    constexpr size_t MAX_PENDING_CREATE_BYTES = 64 * 1024;
    constexpr size_t MAX_RESOLVERS = 64;
    constexpr unsigned MAX_CREATE_ATTEMPTS = 3;
    size_t active_resolvers = 0;
    constexpr size_t MAX_MOVE_WAITS = 64;
    size_t active_move_waits = 0;
    struct GiftMoveWait
    {
        GiftMoveWait() { ++active_move_waits; }
        ~GiftMoveWait() { --active_move_waits; }
    };

    typedef std::function<void(const LLUUID&)> destination_cb_t;

    F64 now_seconds()
    {
        return LLFrameTimer::getTotalSeconds();
    }

    bool is_under(const LLUUID& id, const LLUUID& ancestor_id)
    {
        // isObjectDescendentOf() says yes when both ids are null.
        return ancestor_id.notNull() && gInventory.isObjectDescendentOf(id, ancestor_id);
    }

    // One folder creation per (parent, name) at a time: two gifts from the same giver
    // arriving together must not make two "<Giver>" folders.
    struct PendingCreate
    {
        bool   mDone = false;
        LLUUID mResult;
        size_t mCharge = 0;
    };
    typedef std::map<std::string, std::shared_ptr<PendingCreate>> pending_create_map_t;

    pending_create_map_t& pending_creates()
    {
        static pending_create_map_t sPending;
        return sPending;
    }

    std::string pending_key(const LLUUID& parent_id, const std::string& name)
    {
        std::string lower = name;
        LLStringUtil::toLower(lower);
        return parent_id.asString() + "/" + lower;
    }

    void prune_pending_creates()
    {
        pending_create_map_t& pending = pending_creates();
        for (auto it = pending.begin(); it != pending.end();)
        {
            // Only an observable confirmed ID retires the prefix. A null/missing
            // callback or absent model record cannot prove creation was unsent.
            if (it->second->mResult.notNull() && gInventory.getCategory(it->second->mResult))
                it = pending.erase(it);
            else
                ++it;
        }
    }

    size_t pending_create_bytes()
    {
        size_t total = 0;
        for (const auto& entry : pending_creates()) total += entry.second->mCharge;
        return total;
    }

    // An existing plain folder directly under parent_id with this name (case ignored).
    LLUUID find_child_folder(const LLUUID& parent_id, const std::string& name)
    {
        LLInventoryModel::cat_array_t* cats = nullptr;
        LLInventoryModel::item_array_t* items = nullptr;
        gInventory.getDirectDescendentsOf(parent_id, cats, items);
        if (!cats)
        {
            return LLUUID::null;
        }
        for (const LLPointer<LLViewerInventoryCategory>& cat : *cats)
        {
            if (cat && cat->getPreferredType() == LLFolderType::FT_NONE
                && LLStringUtil::compareInsensitive(cat->getName(), name) == 0)
            {
                return cat->getUUID();
            }
        }
        return LLUUID::null;
    }

    // Resolves a giver subfolder. Driven by a poll so every wait (name lookup, parent
    // fetch, folder creation) shares one deadline and the answer goes out exactly once.
    struct GiverResolve
    {
        LLUUID           mParent;    // validated: the chosen folder or the usual folder
        LLUUID           mFallback;  // the usual folder for this offer (today's behaviour)
        std::string      mName;      // sanitised folder name, once known
        bool             mNameReady = false;
        bool             mNameFailed = false;
        bool             mFetchStarted = false;
        std::shared_ptr<PendingCreate> mCreate;
        F64              mDeadline = 0.0;
        F64              mNextCreateAttempt = 0.0;
        unsigned         mCreateAttempts = 0;
        GiverResolve() { ++active_resolvers; }
        ~GiverResolve() { --active_resolvers; }
        destination_cb_t mDone;
        bool             mAnswered = false;
        LLAvatarNameCache::callback_connection_t mNameConnection;

        void answer(const LLUUID& folder_id, const char* why)
        {
            if (mAnswered) return;
            LLUUID dest = folder_id;
            if (dest != mFallback && !SLAcceptDestination::isUsableFolder(dest)) dest = mFallback;
            // Move, never copy, the continuation before retiring the source slot.
            destination_cb_t done = std::move(mDone);
            mAnswered = true;
            mNameConnection.disconnect();
            try
            {
                LL_INFOS("InvCreate") << "Accept destination resolved; usual_folder=" << (dest == mFallback)
                                      << "; " << why << LL_ENDL;
            }
            catch (const std::bad_alloc&) {}
            if (done) done(dest);
        }

        void setName(std::string name)
        {
            LLInventoryObject::correctInventoryName(name);
            if (name.empty())
            {
                mNameFailed = true;
            }
            else
            {
                mName = name;
                mNameReady = true;
            }
        }

        // Returns true when finished (doPeriodically stops).
        bool step()
        try
        {
            if (mAnswered)
            {
                return true;
            }
            if (now_seconds() > mDeadline)
            {
                answer(mParent, "timed out waiting for the giver folder");
                return true;
            }
            if (!gInventory.isInventoryUsable())
            {
                return false;
            }
            if (mNameFailed)
            {
                answer(mParent, "giver name unavailable");
                return true;
            }
            if (!mNameReady)
            {
                return false;
            }

            // Look for an existing "<Giver>" folder only once the parent's children are
            // known; otherwise a folder right after login could be created twice.
            if (!gInventory.isCategoryComplete(mParent))
            {
                if (!mFetchStarted)
                {
                    mFetchStarted = true;
                    LLInventoryModelBackgroundFetch::instance().start(mParent, false);
                }
                return false;
            }

            if (!mCreate)
            {
                const LLUUID existing_id = find_child_folder(mParent, mName);
                if (existing_id.notNull())
                {
                    answer(existing_id, "existing giver folder");
                    return true;
                }

                if (now_seconds() < mNextCreateAttempt) return false;
                prune_pending_creates();
                const std::string key = pending_key(mParent, mName);
                pending_create_map_t& pending = pending_creates();
                auto it = pending.find(key);
                if (it != pending.end())
                {
                    mCreate = it->second;
                }
                else
                {
                    // Bound node count and charged retained names/control blocks.
                    // The callback captures only the fixed receipt, not a name.
                    if (key.capacity() >= MAX_PENDING_CREATE_BYTES / 2)
                    {
                        answer(mParent, "giver folder key too large; existing parent retained");
                        return true;
                    }
                    const size_t charge = 2 * (key.capacity() + 1) + sizeof(PendingCreate)
                        + sizeof(pending_create_map_t::value_type) + 128;
                    if (pending.size() >= MAX_PENDING_CREATES || charge > MAX_PENDING_CREATE_BYTES ||
                        pending_create_bytes() > MAX_PENDING_CREATE_BYTES - charge)
                    {
                        answer(mParent, "giver folder admission full; existing parent retained");
                        return true;
                    }
                    auto create = std::make_shared<PendingCreate>();
                    create->mCharge = charge;
                    const inventory_func_type callback = [create](const LLUUID& new_id)
                    {
                        create->mResult = new_id;
                        create->mDone = true;
                    };
                    // All potentially allocating capture preparation precedes
                    // admission; refusal invokes no callback and rolls this back.
                    const auto inserted = pending.emplace(key, create);
                    mCreate = create;
                    ++mCreateAttempts;
                    const auto admission = gInventory.createNewCategory(mParent, LLFolderType::FT_NONE, mName,
                        callback, LLUUID::null, sizeof(PendingCreate) + 32);
                    if (!admission.accepted())
                    {
                        pending.erase(inserted.first);
                        mCreate.reset();
                        mNextCreateAttempt = now_seconds() + POLL_SECONDS;
                        if (!admission.retryLater() || mCreateAttempts >= MAX_CREATE_ATTEMPTS)
                        {
                            answer(mParent, "giver folder refused; existing parent retained");
                            return true;
                        }
                    }
                }
                // The creation may already have answered (inventory unusable); the next
                // poll reads it.
                return false;
            }

            if (!mCreate->mDone)
            {
                return false;
            }
            if (mCreate->mResult.isNull())
            {
                answer(mParent, "creating the giver folder failed");
                return true;
            }
            if (!gInventory.getCategory(mCreate->mResult) || !SLAcceptDestination::isUsableFolder(mCreate->mResult))
            {
                answer(mParent, "the new giver folder is not usable");
                return true;
            }
            answer(mCreate->mResult, "created giver folder");
            return true;
        }
        catch (const std::bad_alloc&)
        {
            // Never retry a prefix held by mCreate, even if local publication
            // failed. Allocation before admission is rederivable and paced.
            if (mAnswered) throw; // never swallow a destination continuation failure
            if (mCreate || ++mCreateAttempts >= MAX_CREATE_ATTEMPTS)
            {
                answer(mParent, "allocation pressure; existing parent retained");
                return true;
            }
            mNextCreateAttempt = now_seconds() + POLL_SECONDS;
            return false;
        }
    };

    // The folder accepted items would go into before any giver subfolder: the chosen
    // folder if it is usable, else the offer's usual folder.
    LLUUID base_folder(const LLOfferInfo& offer)
    {
        const LLUUID chosen_id = SLAcceptDestination::getChosenFolder();
        if (chosen_id.isNull())
        {
            return offer.mFolderID;
        }
        std::string reason;
        if (!SLAcceptDestination::isUsableFolder(chosen_id, &reason))
        {
            LL_WARNS("InvCreate") << "Accept destination: chosen folder unusable; using usual folder" << LL_ENDL;
            return offer.mFolderID;
        }
        return chosen_id;
    }

    // Calls done exactly once with the destination (possibly before returning).
    void resolve(const LLOfferInfo& offer, destination_cb_t done)
    {
        static LLCachedControl<S32> mode(gSavedSettings, "AcceptedInventoryDestination", SLAcceptDestination::MODE_DEFAULT);

        const LLUUID parent_id = (mode() == SLAcceptDestination::MODE_DEFAULT) ? offer.mFolderID : base_folder(offer);
        if (mode() != SLAcceptDestination::MODE_GIVER)
        {
            LL_INFOS("InvCreate") << "Accept destination: using existing parent" << LL_ENDL;
            done(parent_id);
            return;
        }

        // A folder named after the giver would show a name RLVa is hiding.
        if (RlvActions::isRlvEnabled() && !offer.mFromGroup && !RlvActions::canShowName(RlvActions::SNC_DEFAULT, offer.mFromID))
        {
            LL_INFOS("InvCreate") << "Accept destination: giver name hidden; using existing parent" << LL_ENDL;
            done(parent_id);
            return;
        }

        if (active_resolvers >= MAX_RESOLVERS)
        {
            done(parent_id);
            return;
        }
        std::shared_ptr<GiverResolve> state;
        try
        {
            state = std::make_shared<GiverResolve>();
            state->mParent = parent_id;
            state->mFallback = offer.mFolderID;
            state->mDeadline = now_seconds() + RESOLVE_TIMEOUT_SECONDS;
            state->mDone = done;

            // The giver: the resident for a resident's gift, the object's owner for an object's.
            if (offer.mFromGroup)
            {
                std::string group_name;
                if (gCacheName && gCacheName->getGroupName(offer.mFromID, group_name))
                {
                    state->setName(group_name);
                }
                else
                {
                    state->mNameFailed = true;
                }
            }
            else
            {
                LLAvatarName av_name;
                if (LLAvatarNameCache::get(offer.mFromID, &av_name))
                {
                    state->setName(av_name.getLegacyName());
                }
                else
                {
                    std::weak_ptr<GiverResolve> weak_state = state;
                    state->mNameConnection = LLAvatarNameCache::get(offer.mFromID,
                        [weak_state](const LLUUID&, const LLAvatarName& name)
                        {
                            if (std::shared_ptr<GiverResolve> pending_state = weak_state.lock())
                            {
                                pending_state->setName(name.getLegacyName());
                            }
                        });
                }
            }

            if (state->step())
            {
                return;
            }
            doPeriodically([state]() { return state->step(); }, POLL_SECONDS);
        }
        catch (const std::bad_alloc&)
        {
            if (state && state->mAnswered) throw;
            if (state && state->mDone) state->answer(parent_id, "allocation pressure during resolution");
            else if (!state || !state->mAnswered) done(parent_id);
        }
    }
}

namespace SLAcceptDestination
{
    LLUUID getChosenFolder()
    {
        return LLUUID(gSavedPerAccountSettings.getString("AcceptedInventoryFolder"));
    }

    bool isUsableFolder(const LLUUID& folder_id, std::string* reason)
    {
        auto fail = [reason](const char* why)
        {
            if (reason)
            {
                *reason = why;
            }
            return false;
        };

        if (folder_id.isNull())
        {
            return fail("no folder");
        }
        const LLViewerInventoryCategory* cat = gInventory.getCategory(folder_id);
        if (!cat)
        {
            return fail("the folder no longer exists");
        }
        if (!is_under(folder_id, gInventory.getRootFolderID()))
        {
            return fail("the folder is not in My Inventory");
        }
        if (is_under(folder_id, gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH)))
        {
            return fail("the folder is in the Trash");
        }
        if (is_under(folder_id, LLAppearanceMgr::instance().getCOF()))
        {
            return fail("the folder is in the Current Outfit");
        }
        if (depth_nesting_in_marketplace(folder_id) >= 0)
        {
            return fail("the folder is in the Marketplace listings");
        }
        if (is_under(folder_id, gInventory.findCategoryUUIDForType(LLFolderType::FT_INBOX)))
        {
            return fail("the folder is in Received Items");
        }
        if (is_under(folder_id, gInventory.findCategoryUUIDForType(LLFolderType::FT_OUTBOX)))
        {
            return fail("the folder is in the Outbox");
        }
        switch (cat->getPreferredType())
        {
            case LLFolderType::FT_TRASH:
            case LLFolderType::FT_CURRENT_OUTFIT:
            case LLFolderType::FT_INBOX:
            case LLFolderType::FT_OUTBOX:
            case LLFolderType::FT_MARKETPLACE_LISTINGS:
            case LLFolderType::FT_MARKETPLACE_STOCK:
            case LLFolderType::FT_MARKETPLACE_VERSION:
                return fail("that system folder can't hold accepted items");
            default:
                break;
        }
        return true;
    }

    bool appliesTo(const LLOfferInfo& offer, bool auto_accepted)
    {
        static LLCachedControl<S32> mode(gSavedSettings, "AcceptedInventoryDestination", MODE_DEFAULT);
        static LLCachedControl<S32> scope(gSavedSettings, "AcceptedInventoryDestinationScope", SCOPE_ALL);

        if (mode() == MODE_DEFAULT)
        {
            return false;
        }
        if (!auto_accepted && scope() == SCOPE_AUTO_ONLY)
        {
            return false;
        }
        // Group notice attachments and anything else keep their own handling.
        if (offer.mIM != IM_INVENTORY_OFFERED && offer.mIM != IM_TASK_INVENTORY_OFFERED)
        {
            return false;
        }
        if (!gInventory.isInventoryUsable() || offer.mFolderID.isNull())
        {
            return false;
        }
        if (offer.mIM == IM_TASK_INVENTORY_OFFERED && offer.mTransactionID.isNull())
        {
            return false;
        }
        if (offer.mIM == IM_INVENTORY_OFFERED && offer.mObjectID.isNull())
        {
            return false;
        }
        // Calling cards keep the server's handling.
        if (offer.mType == LLAssetType::AT_CALLINGCARD)
        {
            return false;
        }
        // "#RLV/~..." folders: RLVa's shared-folder handling decides (resident gives carry the
        // prefix at the start of the description, object gives after the opening quote).
        if (offer.mType == LLAssetType::AT_CATEGORY)
        {
            const std::string::size_type prefix_at = offer.mDesc.find(RLV_PUTINV_PREFIX);
            if (prefix_at == 0 || prefix_at == 1)
            {
                return false;
            }
        }
        return true;
    }

    void acceptObjectOffer(LLOfferInfo& offer)
    {
        // The continuation owns a copy: the offer itself may be deleted when its
        // notification callback returns.
        LLOfferInfo* pending = new LLOfferInfo(offer);
        offer.mTransactionID.setNull();
        resolve(*pending, [pending](const LLUUID& dest)
            {
                pending->sendAccept(dest);
                delete pending;
            });
    }

    void moveAcceptedAgentOffer(const LLOfferInfo& offer)
    {
        const LLUUID object_id = offer.mObjectID;
        const LLUUID usual_id = offer.mFolderID;

        resolve(offer, [object_id, usual_id](const LLUUID& dest)
            {
                if (dest == usual_id)
                {
                    return;
                }
                // A saturated read/rederivation queue leaves the already accepted
                // gift in its usual folder. No server write has been entered.
                try
                {
                    if (active_move_waits >= MAX_MOVE_WAITS)
                    {
                        LL_WARNS("InvCreate") << "Accept destination: filing wait full; gift remains in usual folder" << LL_ENDL;
                        return;
                    }
                    const auto wait = std::make_shared<GiftMoveWait>();
                    const F64 deadline = now_seconds() + MOVE_WAIT_SECONDS;
                    // Moves run from the idle loop, never from inside an inventory notification.
                    doPeriodically([object_id, usual_id, dest, deadline, wait]() -> bool
                    {
                        try
                        {
                            LLInventoryObject* obj = gInventory.getObject(object_id);
                            if (!obj)
                            {
                                if (now_seconds() > deadline)
                                {
                                    LL_WARNS("InvCreate") << "Accept destination: gift not observed; leaving usual folder" << LL_ENDL;
                                    return true;
                                }
                                return false;
                            }

                            const LLUUID parent_id = obj->getParentUUID();
                            if (parent_id == dest)
                            {
                                return true;
                            }
                            // Only move a gift that is still where the server put it: a resident
                            // may already have filed it, deleted it, or RLVa may have moved it.
                            if (parent_id != usual_id)
                            {
                                LL_INFOS("InvCreate") << "Accept destination: gift already filed; skipping move" << LL_ENDL;
                                return true;
                            }
                            std::string reason;
                            if (!SLAcceptDestination::isUsableFolder(dest, &reason))
                            {
                                LL_WARNS("InvCreate") << "Accept destination: destination unavailable; leaving usual folder" << LL_ENDL;
                                return true;
                            }

                            LLViewerInventoryCategory* cat = gInventory.getCategory(object_id);
                            LLViewerInventoryItem* item = cat ? nullptr : gInventory.getItem(object_id);
                            if (rlv_handler_t::isEnabled())
                            {
                                const bool allowed = cat ? RlvFolderLocks::instance().canMoveFolder(object_id, dest)
                                                         : RlvFolderLocks::instance().canMoveItem(object_id, dest);
                                if (!allowed)
                                {
                                    LL_INFOS("InvCreate") << "Accept destination: folder locks prohibit move; leaving usual folder" << LL_ENDL;
                                    return true;
                                }
                            }

                            LL_INFOS("InvCreate") << "Accept destination: dispatching legacy gift move" << LL_ENDL;
                            if (cat)
                            {
                                gInventory.changeCategoryParent(cat, dest, false);
                            }
                            else if (item)
                            {
                                gInventory.changeItemParent(item, dest, false);
                            }
                            return true;
                        }
                        catch (const std::bad_alloc&)
                        {
                            // A legacy move may already have entered its void owner.
                            // Stop this timer rather than blindly replaying that move.
                            try
                            {
                                LL_WARNS("InvCreate") << "Accept destination: filing deferred or uncertain; inspect inventory" << LL_ENDL;
                            }
                            catch (const std::bad_alloc&) {}
                            return true;
                        }
                    }, POLL_SECONDS);
                }
                catch (const std::bad_alloc&)
                {
                    try
                    {
                        LL_WARNS("InvCreate") << "Accept destination: filing wait allocation deferred; gift remains in usual folder" << LL_ENDL;
                    }
                    catch (const std::bad_alloc&) {}
                }
            });
    }

    std::string describeDestination()
    {
        static LLCachedControl<S32> mode(gSavedSettings, "AcceptedInventoryDestination", MODE_DEFAULT);

        if (mode() == MODE_DEFAULT)
        {
            return LLTrans::getString("AcceptDestUsualFolders");
        }
        if (!gInventory.isInventoryUsable())
        {
            return LLTrans::getString("AcceptDestInventoryNotReady");
        }

        const LLUUID chosen_id = getChosenFolder();
        std::string reason;
        LLStringUtil::format_map_t args;
        if (chosen_id.notNull() && isUsableFolder(chosen_id, &reason))
        {
            args["[PATH]"] = get_category_path(chosen_id);
            return LLTrans::getString(mode() == MODE_GIVER ? "AcceptDestGiverIn" : "AcceptDestChosen", args);
        }
        if (chosen_id.notNull())
        {
            args["[REASON]"] = reason;
            return LLTrans::getString(mode() == MODE_GIVER ? "AcceptDestGiverChosenUnusable" : "AcceptDestChosenUnusable", args);
        }
        return LLTrans::getString(mode() == MODE_GIVER ? "AcceptDestGiverInUsual" : "AcceptDestNoneChosen");
    }
}
