/**
 * @file llpanelcontents.h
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

#ifndef LL_LLPANELCONTENTS_H
#define LL_LLPANELCONTENTS_H

#include "llfolderview.h"
#include "llinventory.h"
#include "llpanel.h"
#include "lluuid.h"
#include "llviewerobject.h"
#include "llvoinventorylistener.h"
#include "v3math.h"

class LLButton;
class LLFontGL;
class LLMenuButton;
class LLPanelObjectInventory;
class LLViewerObject;
class LLCheckBoxCtrl;
class LLSpinCtrl;

class LLPanelContents : public LLPanel
{
public:
    virtual bool postBuild();
    LLPanelContents();
    virtual ~LLPanelContents();

    void            refresh();
    void            clearContents();
    // Back to "All types"; the floater calls this when it closes
    void            resetTypeFilter();


    static void     onClickNewScript(void*);
    static void     onClickPermissions(void*);

    // Key suffix for "tentative" fields
    static const char* TENTATIVE_SUFFIX;

    // These aren't fields in LLMediaEntry, so we have to define them ourselves for checkbox control
    static const char* PERMS_OWNER_INTERACT_KEY;
    static const char* PERMS_OWNER_CONTROL_KEY;
    static const char* PERMS_GROUP_INTERACT_KEY;
    static const char* PERMS_GROUP_CONTROL_KEY;
    static const char* PERMS_ANYONE_INTERACT_KEY;
    static const char* PERMS_ANYONE_CONTROL_KEY;

protected:
    void getState(LLViewerObject *object);
    void onFilterEdit();

    // Saves or restores the folder open state when the list goes from unfiltered to
    // filtered or back; a type filter counts like filter text
    void updateFolderStateForFilter(bool will_be_filtered);

    // Type filter: one bit per entry of the type menu, 0 = all types
    void onTypeFilterClicked(const LLSD& param);
    bool isTypeFilterChecked(const LLSD& param) const;
    void setTypeSelection(U32 selection);
    void applyTypeSelection();
    void updateTypeFilterButton();

    bool mDirtyFilter { false };
    U32 mTypeSelection { 0 };
    LLMenuButton* mTypeFilterButton { nullptr };
    LLHandle<LLView> mTypeFilterMenuHandle;
    const LLFontGL* mTypeFilterButtonFont { nullptr };

public:
    class LLFilterEditor* mFilterEditor { nullptr };
    LLSaveFolderState mSavedFolderState;
    LLPanelObjectInventory* mPanelInventoryObject;
};

#endif // LL_LLPANELCONTENTS_H
