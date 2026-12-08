/**
 * @file llpanelcontents.cpp
 * @brief Object contents panel in the tools floater.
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

// file include
#include "llpanelcontents.h"

// linden library includes
#include "llerror.h"
#include "llfiltereditor.h"
#include "llfloaterreg.h"
#include "llfontgl.h"
#include "llinventorydefines.h"
#include "llinventorytype.h"
#include "llmenubutton.h"
#include "llmenugl.h"
#include "lltoggleablemenu.h"
#include "llwearabletype.h"
#include "llmaterialtable.h"
#include "llpermissionsflags.h"
#include "llrect.h"
#include "llstring.h"
#include "llui.h"
#include "m3math.h"
#include "material_codes.h"

// project includes
#include "llagent.h"
#include "llinventoryfilter.h"
#include "llpanelobjectinventory.h"
#include "llpreviewscript.h"
#include "llresmgr.h"
#include "llselectmgr.h"
#include "lltool.h"
#include "lltoolcomp.h"
#include "lltoolmgr.h"
#include "lltrans.h"
#include "llviewerassettype.h"
#include "llviewerinventory.h"
#include "llviewermenu.h"
#include "llviewerobject.h"
#include "llviewerregion.h"
#include "llviewerwindow.h"
#include "llworld.h"
#include "llfloaterperms.h"
#include "llviewerassetupload.h"
#include "slprimdefaults.h"
// [RLVa:KB] - Checked: 2011-05-22 (RLVa-1.3.1a)
#include "rlvhandler.h"
#include "rlvlocks.h"
// [/RLVa:KB]

//
// Imported globals
//


//
// Globals
//
const char* LLPanelContents::TENTATIVE_SUFFIX = "_tentative";
const char* LLPanelContents::PERMS_OWNER_INTERACT_KEY = "perms_owner_interact";
const char* LLPanelContents::PERMS_OWNER_CONTROL_KEY = "perms_owner_control";
const char* LLPanelContents::PERMS_GROUP_INTERACT_KEY = "perms_group_interact";
const char* LLPanelContents::PERMS_GROUP_CONTROL_KEY = "perms_group_control";
const char* LLPanelContents::PERMS_ANYONE_INTERACT_KEY = "perms_anyone_interact";
const char* LLPanelContents::PERMS_ANYONE_CONTROL_KEY = "perms_anyone_control";

namespace
{
    // The types an object's contents can hold (LLTaskInvFVBridge::createObjectBridge), in
    // menu order. Each entry is one bit of LLPanelContents::mTypeSelection and one item of
    // menu_contents_type_filter.xml, named "type_<name>". The object-type bits match the
    // inventory's own type filter (LLFloaterInventoryFinder); clothing and body parts share
    // IT_WEARABLE and are told apart by the wearable-type filter.
    enum EContentsType : U32
    {
        CT_SCRIPTS,
        CT_NOTECARDS,
        CT_OBJECTS,
        CT_TEXTURES,
        CT_SNAPSHOTS,
        CT_SOUNDS,
        CT_ANIMATIONS,
        CT_GESTURES,
        CT_LANDMARKS,
        CT_CLOTHING,
        CT_BODYPARTS,
        CT_MATERIALS,
        CT_SETTINGS,
        CT_CALLINGCARDS,
        CT_COUNT
    };

    struct ContentsTypeOption
    {
        const char* mName;
        U64 mObjectTypes;
    };

    constexpr U64 inv_bit(LLInventoryType::EType type)
    {
        return U64(1) << type;
    }

    const ContentsTypeOption CONTENTS_TYPES[CT_COUNT] =
    {
        { "scripts",      inv_bit(LLInventoryType::IT_LSL) },
        { "notecards",    inv_bit(LLInventoryType::IT_NOTECARD) },
        { "objects",      inv_bit(LLInventoryType::IT_OBJECT) | inv_bit(LLInventoryType::IT_ATTACHMENT) },
        { "textures",     inv_bit(LLInventoryType::IT_TEXTURE) },
        { "snapshots",    inv_bit(LLInventoryType::IT_SNAPSHOT) },
        { "sounds",       inv_bit(LLInventoryType::IT_SOUND) },
        { "animations",   inv_bit(LLInventoryType::IT_ANIMATION) },
        { "gestures",     inv_bit(LLInventoryType::IT_GESTURE) },
        { "landmarks",    inv_bit(LLInventoryType::IT_LANDMARK) },
        { "clothing",     inv_bit(LLInventoryType::IT_WEARABLE) },
        { "bodyparts",    inv_bit(LLInventoryType::IT_WEARABLE) },
        { "materials",    inv_bit(LLInventoryType::IT_MATERIAL) },
        { "settings",     inv_bit(LLInventoryType::IT_SETTINGS) },
        { "callingcards", inv_bit(LLInventoryType::IT_CALLINGCARD) },
    };

    constexpr U32 type_bit(U32 index)
    {
        return U32(1) << index;
    }

    // Index of the type named by a menu parameter, or CT_COUNT
    U32 find_contents_type(const std::string& name)
    {
        for (U32 i = 0; i < CT_COUNT; ++i)
        {
            if (name == CONTENTS_TYPES[i].mName)
            {
                return i;
            }
        }
        return CT_COUNT;
    }
}

bool LLPanelContents::postBuild()
{
    setMouseOpaque(false);

    childSetAction("button new script",&LLPanelContents::onClickNewScript, this);
    childSetAction("button permissions",&LLPanelContents::onClickPermissions, this);

    mFilterEditor = getChild<LLFilterEditor>("contents_filter");
    mFilterEditor->setCommitCallback([&](LLUICtrl*, const LLSD&) { onFilterEdit(); });

    mPanelInventoryObject = getChild<LLPanelObjectInventory>("contents_inventory");

    // Type filter menu: the callbacks must be registered before the menu is built
    LLUICtrl::CommitCallbackRegistry::ScopedRegistrar registrar;
    LLUICtrl::EnableCallbackRegistry::ScopedRegistrar enable_registrar;
    registrar.add("Contents.TypeFilter", [this](LLUICtrl*, const LLSD& param) { onTypeFilterClicked(param); });
    enable_registrar.add("Contents.TypeFilter.Check", [this](LLUICtrl*, const LLSD& param) { return isTypeFilterChecked(param); });

    mTypeFilterButton = getChild<LLMenuButton>("contents_type_filter");
    mTypeFilterButtonFont = mTypeFilterButton->getFont();
    if (LLToggleableMenu* type_menu = LLUICtrlFactory::getInstance()->createFromFile<LLToggleableMenu>(
            "menu_contents_type_filter.xml", gMenuHolder, LLViewerMenuHolderGL::child_registry_t::instance()))
    {
        mTypeFilterMenuHandle = type_menu->getHandle();
        // The button owns the menu and destroys it with itself
        mTypeFilterButton->setMenu(type_menu, LLMenuButton::MP_BOTTOM_LEFT, true);
    }
    updateTypeFilterButton();

    // update permission filter once UI is fully initialized
    mSavedFolderState.setApply(false);

    return true;
}

LLPanelContents::LLPanelContents()
    :   LLPanel(),
        mPanelInventoryObject(NULL)
{
}


LLPanelContents::~LLPanelContents()
{
    // Children all cleaned up by default view destructor.
}


void LLPanelContents::getState(LLViewerObject *objectp )
{
    if( !objectp )
    {
        getChildView("button new script")->setEnabled(false);
        getChildView("button reset scripts")->setEnabled(false);
        return;
    }

    LLUUID group_id;            // used for SL-23488
    LLSelectMgr::getInstance()->selectGetGroup(group_id);  // sets group_id as a side effect SL-23488

    // BUG? Check for all objects being editable?
    bool editable = gAgent.isGodlike()
                    || (objectp->permModify() && !objectp->isPermanentEnforced()
                           && ( objectp->permYouOwner() || ( !group_id.isNull() && gAgent.isInGroup(group_id) )));  // solves SL-23488
    bool all_volume = LLSelectMgr::getInstance()->selectionAllPCode( LL_PCODE_VOLUME );

// [RLVa:KB] - Checked: 2010-04-01 (RLVa-1.2.0c) | Modified: RLVa-1.0.5a
    if ( (rlv_handler_t::isEnabled()) && (editable) )
    {
        // Don't allow creation of new scripts if it's non-detachable
        if (objectp->isAttachment())
            editable = !gRlvAttachmentLocks.isLockedAttachment(objectp->getRootEdit());

        // Don't allow creation of new scripts if we're @unsit=n or @sittp=n restricted and we're sitting on the selection
        if ( (editable) && ((gRlvHandler.hasBehaviour(RLV_BHVR_UNSIT)) || (gRlvHandler.hasBehaviour(RLV_BHVR_SITTP))) )
        {
            // Only check the first (non-)root object because nothing else would result in enabling the button (see below)
            LLViewerObject* pObj = LLSelectMgr::getInstance()->getSelection()->getFirstRootObject(true);

            editable =
                (pObj) && (isAgentAvatarValid()) && ((!gAgentAvatarp->isSitting()) || (gAgentAvatarp->getRoot() != pObj->getRootEdit()));
        }
    }
// [/RLVa:KB]

    // Edit script button - ok if object is editable and there's an unambiguous destination for the object.
    getChildView("button new script")->setEnabled(
        editable &&
        all_volume &&
        ((LLSelectMgr::getInstance()->getSelection()->getRootObjectCount() == 1)
            || (LLSelectMgr::getInstance()->getSelection()->getObjectCount() == 1)));

    getChildView("button permissions")->setEnabled(!objectp->isPermanentEnforced());
    // Same gate as the Tools menu "Reset Scripts" item; its handler does the per-script permission checks
    getChildView("button reset scripts")->setEnabled(
        LLSelectMgr::getInstance()->getSelection()->getFirstEditableObject() != NULL);
    mPanelInventoryObject->setEnabled(!objectp->isPermanentEnforced());
    if (mFilterEditor)
    {
        // Restore the filter the local-only branch above disables, so it isn't
        // left stuck disabled after selecting a normal object next.
        mFilterEditor->setEnabled(true);
    }
}

void LLPanelContents::onFilterEdit()
{
    const std::string& filter_substring = mFilterEditor->getText();
    updateFolderStateForFilter(!filter_substring.empty() || mTypeSelection != 0);
    mPanelInventoryObject->getFilter().setFilterSubString(filter_substring);
}

void LLPanelContents::updateFolderStateForFilter(bool will_be_filtered)
{
    if (!mPanelInventoryObject->hasInventory())
    {
        mDirtyFilter = true;
        return;
    }

    // Filtered now = filter text or a type filter (or anything else off its default)
    const bool was_filtered = mPanelInventoryObject->getFilter().isActive();
    if (was_filtered == will_be_filtered)
    {
        return;
    }

    LLFolderView* root_folder = mPanelInventoryObject->getRootFolder();
    if (!will_be_filtered)
    {
        // Last filter removed: restore the folder state saved when filtering began
        if (mDirtyFilter && !mSavedFolderState.hasOpenFolders())
        {
            if (root_folder)
            {
                root_folder->setOpenArrangeRecursively(true, LLFolderViewFolder::ERecurseType::RECURSE_DOWN);
            }
        }
        else
        {
            mSavedFolderState.setApply(true);
            if (root_folder)
            {
                root_folder->applyFunctorRecursively(mSavedFolderState);
            }
        }
        mDirtyFilter = false;

        // Add a folder with the current item to the list of previously opened folders
        if (root_folder)
        {
            LLOpenFoldersWithSelection opener;
            root_folder->applyFunctorRecursively(opener);
            root_folder->scrollToShowSelection();
        }
    }
    else
    {
        // First filter applied: save the existing folder open state
        mSavedFolderState.setApply(false);
        if (root_folder)
        {
            root_folder->applyFunctorRecursively(mSavedFolderState);
        }
        mDirtyFilter = false;
    }
}

void LLPanelContents::onTypeFilterClicked(const LLSD& param)
{
    const std::string name = param.asString();
    if (name == "all")
    {
        setTypeSelection(0);
        return;
    }

    const U32 index = find_contents_type(name);
    if (index < CT_COUNT)
    {
        // Toggle the type; unchecking the last one goes back to all types
        setTypeSelection(mTypeSelection ^ type_bit(index));
    }
}

bool LLPanelContents::isTypeFilterChecked(const LLSD& param) const
{
    const std::string name = param.asString();
    if (name == "all")
    {
        return mTypeSelection == 0;
    }

    const U32 index = find_contents_type(name);
    return index < CT_COUNT && (mTypeSelection & type_bit(index)) != 0;
}

void LLPanelContents::resetTypeFilter()
{
    setTypeSelection(0);
}

void LLPanelContents::setTypeSelection(U32 selection)
{
    if (selection == mTypeSelection || !mPanelInventoryObject)
    {
        return;
    }

    updateFolderStateForFilter(!mPanelInventoryObject->getFilter().getFilterSubString().empty() || selection != 0);
    mTypeSelection = selection;
    applyTypeSelection();
    updateTypeFilterButton();
}

void LLPanelContents::applyTypeSelection()
{
    LLInventoryFilter& filter = mPanelInventoryObject->getFilter();
    if (mTypeSelection == 0)
    {
        // All types: exactly the default mask, so the filter reads as default again
        filter.setFilterObjectTypes(0xffffffffffffffffULL);
        filter.clearFilterWearableTypes();
        return;
    }

    // Folders always pass (the panel shows all folders); keep their bit anyway
    U64 object_types = U64(1) << LLInventoryType::IT_CATEGORY;
    for (U32 i = 0; i < CT_COUNT; ++i)
    {
        if (mTypeSelection & type_bit(i))
        {
            object_types |= CONTENTS_TYPES[i].mObjectTypes;
        }
    }
    filter.setFilterObjectTypes(object_types);

    // Clothing and body parts share IT_WEARABLE; split them by wearable type when only one is on
    const bool clothing = (mTypeSelection & type_bit(CT_CLOTHING)) != 0;
    const bool body_parts = (mTypeSelection & type_bit(CT_BODYPARTS)) != 0;
    if (clothing != body_parts)
    {
        U64 body_part_types = 0;
        U64 clothing_types = 0;
        LLWearableType* wearable_types = LLWearableType::getInstance();
        for (S32 i = 0; i < LLWearableType::WT_COUNT; ++i)
        {
            if (wearable_types->getAssetType((LLWearableType::EType)i) == LLAssetType::AT_BODYPART)
            {
                body_part_types |= U64(1) << i;
            }
            else
            {
                clothing_types |= U64(1) << i;
            }
        }
        filter.setFilterWearableTypes(clothing ? clothing_types : body_part_types);
    }
    else
    {
        filter.clearFilterWearableTypes();
    }
}

void LLPanelContents::updateTypeFilterButton()
{
    if (!mTypeFilterButton)
    {
        return;
    }

    U32 count = 0;
    U32 single = CT_COUNT;
    for (U32 i = 0; i < CT_COUNT; ++i)
    {
        if (mTypeSelection & type_bit(i))
        {
            ++count;
            single = i;
        }
    }

    std::string label;
    if (count == 0)
    {
        label = LLTrans::getString("ContentsTypeFilterAll");
    }
    else if (count == 1)
    {
        // The menu item's own label names the type
        LLView* menu = mTypeFilterMenuHandle.get();
        LLMenuItemGL* item = menu ? menu->findChild<LLMenuItemGL>(std::string("type_") + CONTENTS_TYPES[single].mName) : nullptr;
        if (item)
        {
            label = item->getLabel();
        }
    }
    if (label.empty())
    {
        LLStringUtil::format_map_t args;
        args["[COUNT]"] = llformat("%u", count);
        label = LLTrans::getString("ContentsTypeFilterCount", args);
    }

    mTypeFilterButton->setLabel(label);
    // Bold while a type filter is on, so a filtered list never looks like an empty object
    mTypeFilterButton->setFont(count ? LLFontGL::getFontSansSerifSmallBold() : mTypeFilterButtonFont);
}

void LLPanelContents::refresh()
{
    const bool children_ok = true;
    LLViewerObject* object = LLSelectMgr::getInstance()->getSelection()->getFirstRootObject(children_ok);

    getState(object);
    if (mPanelInventoryObject)
    {
        mPanelInventoryObject->refresh();
    }
}

void LLPanelContents::clearContents()
{
    if (mPanelInventoryObject)
    {
        mPanelInventoryObject->clearInventoryTask();
    }
}

//
// Static functions
//

// static
void LLPanelContents::onClickNewScript(void *userdata)
{
    const bool children_ok = true;
    LLViewerObject* object = LLSelectMgr::getInstance()->getSelection()->getFirstRootObject(children_ok);
    if (object)
    {
// [RLVa:KB] - Checked: 2010-03-31 (RLVa-1.2.0c) | Modified: RLVa-1.0.5a
        if (rlv_handler_t::isEnabled()) // Fallback code [see LLPanelContents::getState()]
        {
            if (gRlvAttachmentLocks.isLockedAttachment(object->getRootEdit()))
            {
                return;                 // Disallow creating new scripts in a locked attachment
            }
            else if ( (gRlvHandler.hasBehaviour(RLV_BHVR_UNSIT)) || (gRlvHandler.hasBehaviour(RLV_BHVR_SITTP)) )
            {
                if ( (isAgentAvatarValid()) && (gAgentAvatarp->isSitting()) && (gAgentAvatarp->getRoot() == object->getRootEdit()) )
                    return;             // .. or in a linkset the avie is sitting on under @unsit=n/@sittp=n
            }
        }
// [/RLVa:KB]

        // Custom default new script (Preferences > Building, #466): RezScript
        // a copy of it, as dropping it from inventory would. The sim copies
        // the item as it is, so it keeps its inventory name.
        if (LLViewerInventoryItem* default_script = SLPrimDefaults::getDefaultScriptItem())
        {
            LLPointer<LLViewerInventoryItem> new_script = new LLViewerInventoryItem(default_script);
            object->saveScript(new_script, true, true);
            return;
        }

        LLPermissions perm;
        perm.init(gAgent.getID(), gAgent.getID(), LLUUID::null, LLUUID::null);

        // Parameters are base, owner, everyone, group, next
        perm.initMasks(
            PERM_ALL,
            PERM_ALL,
            LLFloaterPerms::getEveryonePerms("Scripts"),
            LLFloaterPerms::getGroupPerms("Scripts"),
            PERM_MOVE | LLFloaterPerms::getNextOwnerPerms("Scripts"));
        std::string desc;
        LLViewerAssetType::generateDescriptionFor(LLAssetType::AT_LSL_TEXT, desc);

        // --------------------------------------------------------------------------------------------------
        // Begin hack
        //
        // The current state of the server doesn't allow specifying a default script template,
        // so we have to update its code immediately after creation instead.
        //
        // Moreover, _PREHASH_RezScript has more complex server-side logic than _PREHASH_CreateInventoryItem,
        // which changes the item's attributes, such as its name and UUID. The simplest way to mitigate this
        // is to create a temporary item in the user's inventory, modify it as in create_inventory_item()'s
        // callback, and then call _PREHASH_RezScript to move it into the object's inventory.
        //
        // This temporary workaround should be removed after a server-side fix.
        // See https://github.com/secondlife/viewer/issues/3731 for more information.
        //
        LLViewerRegion* region = object->getRegion();
        if (region && region->simulatorFeaturesReceived())
        {
            LLSD simulatorFeatures;
            region->getSimulatorFeatures(simulatorFeatures);
            if (simulatorFeatures["LuaScriptsEnabled"].asBoolean())
            {
                if (std::string::size_type pos = desc.find("lsl2"); pos != std::string::npos)
                {
                    desc.replace(pos, 4, "SLua");
                }

                auto scriptCreationCallback = [object](const LLUUID& inv_item)
                    {
                        if (!inv_item.isNull())
                        {
                            LLViewerInventoryItem* item = gInventory.getItem(inv_item);
                            if (item)
                            {
                                const std::string hello_lua_script =
                                    "function state_entry()\n"
                                    "   ll.Say(0, \"Hello, Avatar!\")\n"
                                    "end\n"
                                    "\n"
                                    "function touch_start(total_number)\n"
                                    "   ll.Say(0, \"Touched.\")\n"
                                    "end\n"
                                    "\n"
                                    "-- Simulate the state_entry event\n"
                                    "state_entry()\n";

                                auto scriptUploadFinished = [object, item](LLUUID itemId, LLUUID newAssetId, LLUUID newItemId, LLSD response)
                                    {
                                        LLPointer<LLViewerInventoryItem> new_script = new LLViewerInventoryItem(item);
                                        object->saveScript(new_script, true, true);

                                        // Delete the temporary item from the user's inventory after rezzing it in the object's inventory
                                        ms_sleep(50);
                                        LLMessageSystem* msg = gMessageSystem;
                                        msg->newMessageFast(_PREHASH_RemoveInventoryItem);
                                        msg->nextBlockFast(_PREHASH_AgentData);
                                        msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
                                        msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
                                        msg->nextBlockFast(_PREHASH_InventoryData);
                                        msg->addUUIDFast(_PREHASH_ItemID, item->getUUID());
                                        gAgent.sendReliableMessage();

                                        gInventory.deleteObject(item->getUUID());
                                        gInventory.notifyObservers();
                                    };

                                std::string url = gAgent.getRegion()->getCapability("UpdateScriptAgent");
                                if (!url.empty())
                                {
                                    LLResourceUploadInfo::ptr_t uploadInfo(std::make_shared<LLScriptAssetUpload>(
                                        item->getUUID(),
                                        "luau",
                                        hello_lua_script,
                                        scriptUploadFinished,
                                        nullptr));

                                    LLViewerAssetUpload::CheckAdmission(
                                        LLViewerAssetUpload::EnqueueInventoryUpload(url, uploadInfo));
                                }
                            }
                        }
                    };
                LLPointer<LLBoostFuncInventoryCallback> cb = new LLBoostFuncInventoryCallback(scriptCreationCallback);

                LLMessageSystem* msg = gMessageSystem;
                msg->newMessageFast(_PREHASH_CreateInventoryItem);
                msg->nextBlock(_PREHASH_AgentData);
                msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
                msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
                msg->nextBlock(_PREHASH_InventoryBlock);
                msg->addU32Fast(_PREHASH_CallbackID, gInventoryCallbacks.registerCB(cb));
                msg->addUUIDFast(_PREHASH_FolderID, gInventory.getRootFolderID());
                msg->addUUIDFast(_PREHASH_TransactionID, LLTransactionID::tnull);
                msg->addU32Fast(_PREHASH_NextOwnerMask, PERM_MOVE | PERM_TRANSFER);
                msg->addS8Fast(_PREHASH_Type, LLAssetType::AT_LSL_TEXT);
                msg->addS8Fast(_PREHASH_InvType, LLInventoryType::IT_LSL);
                msg->addU8Fast(_PREHASH_WearableType, NO_INV_SUBTYPE);
                msg->addStringFast(_PREHASH_Name, "New Script");
                msg->addStringFast(_PREHASH_Description, desc);

                gAgent.sendReliableMessage();
                return;
            }
        }
        //
        // End hack
        // --------------------------------------------------------------------------------------------------

        LLPointer<LLViewerInventoryItem> new_item =
            new LLViewerInventoryItem(
                LLUUID::null,
                LLUUID::null,
                perm,
                LLUUID::null,
                LLAssetType::AT_LSL_TEXT,
                LLInventoryType::IT_LSL,
                "New Script",
                desc,
                LLSaleInfo::DEFAULT,
                LLInventoryItemFlags::II_FLAGS_NONE,
                time_corrected());
        object->saveScript(new_item, true, true);

        std::string name = new_item->getName();

        // *NOTE: In order to resolve SL-22177, we needed to create
        // the script first, and then you have to click it in
        // inventory to edit it.
        // *TODO: The script creation should round-trip back to the
        // viewer so the viewer can auto-open the script and start
        // editing ASAP.
    }
}

// static
void LLPanelContents::onClickPermissions(void *userdata)
{
    LLPanelContents* self = (LLPanelContents*)userdata;
    gFloaterView->getParentFloater(self)->addDependentFloater(LLFloaterReg::showInstance("bulk_perms"));
}
