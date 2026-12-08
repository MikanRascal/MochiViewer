// #703 The new interface's inventory windows on the window framework (ssnewuiwindow.h), several at
// once as the classic inventory allows. The folder tree over the real inventory model
// (LLInventoryRows: open folders, the Library, a flat search per view), the All / Recent / Worn
// views, with a per-window UUID selection and stable range anchor. Menu options and actions
// use isolated classic folder-view/bridge selections, including grouped rules and confirmations.
// The classic multi-cargo drag tool handles folders, avatars, IM and the world.
// The parity list: doc/newui-windows.md.
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "ssnewuifieldfocus.h" // leaving a field as a click elsewhere does
#include "ssnewuiwindowdocs.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuiwinparts.h"
#include "ssnewuiinventoryrules.h"
#include "ssnewuiinventoryview.h" // stage 2b: what the document binds, its one event
#include "ssnewui.h"

#include "llavataractions.h"
#include "llfolderview.h"
#include "llinventorybridge.h"
#include "llinventorypanel.h"
#include "llinventoryselection.h"
#include "llmenugl.h"
#include "ssnewuimenus.h"
#include "ssnewuimenustate.h"
#include "llviewermenu.h"
#include "llinventoryfilter.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llinventoryrows.h"
#include "lltooldraganddrop.h"
#include "llviewerinventory.h"
#include "llagent.h"
#include "llfocusmgr.h"
#include "lltrans.h"
#include "llvoavatarself.h"
#include "llwearabletype.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>

namespace
{
// What the last inventory window closed left (this session): its view, open folders, selected item and the row
// at its top, so the next one opens where it was, not folded up at the top.
struct Left
{
    bool             set = false;
    int              view = 0;
    std::set<LLUUID> open;
    LLUUID           selected, top;
};
Left gLeft;

constexpr int   kPool    = 60;
constexpr float kRowDp   = 22.f;
constexpr int   kIndent  = 14;
constexpr S32   kDragMin = 5; // UI units the pointer moves before a press becomes a drag


// The item menu: the classic menu for the selection (its entries, enable rules and commits), ordered by
// ssinv::itemMenu (ssnewuiinventoryrules.h); an entry the classic rules do not list for any selected type stays
// out, one they grey stays greyed.

// The classic selection-wide wear check (the whole selection can be added), allowed to grey Wear, Add,
// Attach To and Attach To HUD but not to show them where no selected type's rules list them: classic showed
// all four greyed for a script, a notecard, a texture (ssinv::entryShow).
class GreyOnlyGroupedBridge final : public LLFolderViewGroupedItemBridge
{
public:
    void groupFilterContextMenu(folder_view_item_deque& selected_items, LLMenuGL& menu) override
    {
        std::vector<std::pair<LLView*, bool>> listed;
        note(menu, listed);
        LLFolderViewGroupedItemBridge::groupFilterContextMenu(selected_items, menu);
        for (const auto& [entry, was] : listed)
            if (ssinv::entryShow(was, entry->getEnabled()) == ssinv::Show::Hidden)
                entry->setVisible(false);
    }

private:
    // what the classic check can reach: the menu's entries and its "More" branch's (disable_context_entries_if_present)
    static void note(LLMenuGL& menu, std::vector<std::pair<LLView*, bool>>& listed, int depth = 0)
    {
        for (U32 i = 0; i < menu.getItemCount(); ++i)
            if (LLMenuItemGL* item = menu.getItem(S32(i)))
            {
                listed.emplace_back(item, item->getVisible());
                auto* branch = dynamic_cast<LLMenuItemBranchGL*>(item);
                if (branch && depth < 2 && branch->getName() == "More" && branch->getBranch())
                    note(*branch->getBranch(), listed, depth + 1);
            }
    }
};

using ssinv::Row;

// The window's inline rename, as a command root reaches it (Rename, F2, a new item): weak, so a root a
// confirmation or a creation keeps alive after its window closed renames nothing.
using RenameSink = std::function<void(const LLUUID&)>;

// A command owns its own classic root, selected bridges and ancestors. It is never attached
// to a floater or made the active inventory panel. No second inventory tree is materialised:
// only the selected paths (or one drop destination) exist. The inventory observer intentionally
// stays uninitialised so refresh/completion cannot retarget a pending confirmation's selection.
class InventorySelectionBridge final : public LLInventoryPanel,
                                       public std::enable_shared_from_this<InventorySelectionBridge>
{
public:
    static std::shared_ptr<InventorySelectionBridge> create(const uuid_vec_t& ids, const LLUUID& anchor,
                                                            const std::weak_ptr<RenameSink>& rename = {})
    {
        Params p;
        p.name = "newui_inventory_selection";
        p.sort_order_setting = INHERIT_SORT_ORDER;
        p.preinitialize_views = false;
        p.open_first_folder = false;
        auto result = std::shared_ptr<InventorySelectionBridge>(new InventorySelectionBridge(p));
        result->initFromParams(p);
        result->mBuildChildrenViews = false;
        result->mAnchor = anchor;
        result->mRename = rename;
        static_cast<LLInvFVBridge*>(result->getRootFolder()->getViewModelItem())->setOperationOwner(result);
        for (const LLUUID& id : ids)
            if (LLFolderViewItem* item = result->ensure(id))
                result->getRootFolder()->changeSelection(item, true);
        return result;
    }

    LLMenuGL* menu(bool remember = false) { return getRootFolder()->buildContextMenuForSelection(remember); }

    // Submenus live under the menu holder, not under their branch view. Walk the logical
    // branch tree to honor whole-selection filters applied to an ancestor (Attach To/HUD).
    static LLMenuItemGL* entry(LLMenuGL* menu, const std::string& name)
    {
        if (!menu) return nullptr;
        for (U32 i = 0; i < menu->getItemCount(); ++i)
        {
            LLMenuItemGL* item = menu->getItem(S32(i));
            if (!item || !item->getVisible()) continue;
            if (item->getName() == name) return item;
            auto* branch = dynamic_cast<LLMenuItemBranchGL*>(item);
            if (branch && branch->getEnabled())
                if (auto* found = entry(branch->getBranch(), name)) return found;
        }
        return nullptr;
    }

    bool canCreateAtAnchor(const std::string& entry_name)
    {
        // Ctrl-toggle may leave an unselected range anchor. Its destination must independently
        // pass the same classic menu entry as the selected rows that opened the menu.
        auto destination = InventorySelectionBridge::create({mAnchor}, mAnchor);
        auto* item = entry(destination->menu(), entry_name);
        return item && ssnewuiMenuItemAvailable<LLMenuGL>(item);
    }

    bool invoke(const std::string& name)
    {
        LLMenuGL* options = menu(true);
        LLMenuItemGL* item = entry(options, name);
        if (!item || !ssnewuiMenuItemAvailable<LLMenuGL>(item)) return false;
        // Same callback as the actual classic menu, including bulk actions and bridge rules.
        item->onCommit();
        return true;
    }

    void doToSelected(const LLSD& data) override
    {
        // Base panel purge includes its UUID-snapshot confirmation; the generic action does not.
        if (data.asString() == "purge") { LLInventoryPanel::doToSelected(data); return; }
        auto snapshot = std::make_shared<LLInventoryAction::SelectionSnapshot>();
        snapshot->owner = shared_from_this();
        snapshot->rename = [this] { renameSelected(); };
        LLInventoryAction::doToSelected(&gInventory, getRootFolder(), data.asString(), true, snapshot);
    }

    bool startSelectionDrag() { return getRootFolder()->startDrag(); }

    // An inline rename's commit: the classic bridge renames (its own rules: no-modify, the name's length and
    // characters), on a root of its own (the window's selection may have moved on).
    static void renameTo(const LLUUID& id, const std::string& name)
    {
        auto root = create({ id }, id);
        LLFolderViewItem* view = root->getItemByID(id);
        auto* bridge = view ? dynamic_cast<LLInvFVBridge*>(view->getViewModelItem()) : nullptr;
        if (bridge && bridge->getInventoryObject() && bridge->isItemRenameable())
            bridge->renameItem(name);
    }
    void openSelected() { for (LLFolderViewItem* item : getRootFolder()->getSelectedItems()) if (item) item->openItem(); } // as a double click on it

    bool dropOn(const LLUUID& id, MASK mask, bool drop, EDragAndDropType type, void* cargo, std::string& tooltip)
    {
        LLFolderViewItem* item = ensure(id);
        auto* bridge = item ? dynamic_cast<LLInvFVBridge*>(item->getViewModelItem()) : nullptr;
        return bridge && bridge->dragOrDrop(mask, drop, type, cargo, tooltip);
    }

private:
    explicit InventorySelectionBridge(const Params& p) : LLInventoryPanel(p)
    {
        mGroupedItemBridge = new GreyOnlyGroupedBridge; // (before initFromParams builds the root with it)
        // The base callbacks that query another panel/floater need explicit ownership here.
        mCommitCallbackRegistrar.replace("Inventory.DoToSelected", [this](LLUICtrl*, const LLSD& data) { doToSelected(data); });
        mCommitCallbackRegistrar.replace("Inventory.Share", [this](LLUICtrl*, const LLSD&)
        {
            uuid_set_t ids;
            for (LLFolderViewItem* item : getRootFolder()->getSelectedItems())
                ids.insert(static_cast<LLInvFVBridge*>(item->getViewModelItem())->getUUID());
            LLAvatarActions::shareWithAvatars(ids, nullptr); // picker callbacks capture the UUID set
        });
        mCommitCallbackRegistrar.replace("Inventory.FileUploadLocation", [this](LLUICtrl*, const LLSD& data)
        {
            const LLUUID destination = selectedFolder();
            if (destination.notNull()) LLInventoryAction::fileUploadLocation(destination, data.asString());
        });
        mCommitCallbackRegistrar.replace("Inventory.OpenNewFolderWindow", [this](LLUICtrl*, const LLSD&)
        {
            const LLUUID destination = selectedFolder();
            if (destination.notNull()) openSingleViewInventory(destination);
        });
        mCommitCallbackRegistrar.replace("Inventory.DoCreate", [this](LLUICtrl* control, const LLSD& data)
        {
            if (!control || !canCreateAtAnchor(control->getName())) return;
            const LLUUID parent = anchorFolder();
            if (parent.isNull()) return;
            const auto owner = shared_from_this();
            menu_create_inventory_item(nullptr, parent, data, LLUUID::null, [owner](const LLUUID& id)
            {
                owner->getRootFolder()->clearSelection();
                if (auto* item = owner->ensure(id)) owner->getRootFolder()->changeSelection(item, true);
                owner->renameSelected();
            });
        });
    }

    LLUUID selectedFolder()
    {
        // These classic callbacks normally use the last folder bridge that built the menu.
        // Resolve it from this snapshot so another window's menu cannot replace that target.
        LLUUID destination;
        for (auto* item : getRootFolder()->getSelectedItems())
        {
            const LLUUID id = static_cast<LLInvFVBridge*>(item->getViewModelItem())->getUUID();
            if (gInventory.getCategory(id)) destination = id;
        }
        return destination;
    }

    LLUUID anchorFolder() const
    {
        const LLInventoryObject* object = gInventory.getObject(mAnchor);
        return !object ? LLUUID::null : gInventory.getCategory(mAnchor) ? mAnchor : object->getParentUUID();
    }

    LLFolderViewItem* ensure(const LLUUID& id, int depth = 0)
    {
        if (id.isNull() || depth > 128) return nullptr;
        if (auto* found = getItemByID(id)) return found;
        const LLInventoryObject* object = gInventory.getObject(id);
        if (!object) return nullptr;
        auto* parent = dynamic_cast<LLFolderViewFolder*>(ensure(object->getParentUUID(), depth + 1));
        if (!parent) parent = getRootFolder();
        const auto* item = dynamic_cast<const LLViewerInventoryItem*>(object);
        const bool folder = !item;
        auto* bridge = LLInvFVBridge::createBridge(object->getType(), object->getActualType(),
            item ? item->getInventoryType() : LLInventoryType::IT_CATEGORY, this, getFolderViewModel(),
            getRootFolder(), id, item ? item->getFlags() : 0);
        if (!bridge) return nullptr;
        bridge->setOperationOwner(shared_from_this());
        LLFolderViewItem* view = folder ? createFolderViewFolder(bridge, true) : createFolderViewItem(bridge);
        view->addToFolder(parent);
        addItemID(id, view);
        return view;
    }

    // Rename (the menu, F2) and a new item: the window's row edits the name in place, as the classic renamer.
    void renameSelected()
    {
        const auto selected = getRootFolder()->getSelectedItems();
        if (selected.size() != 1) return;
        auto* bridge = dynamic_cast<LLInvFVBridge*>(selected.front()->getViewModelItem());
        if (!bridge || !bridge->getInventoryObject() || !bridge->isItemRenameable()) return;
        if (auto sink = mRename.lock()) (*sink)(bridge->getUUID());
    }

    LLUUID mAnchor;
    std::weak_ptr<RenameSink> mRename;
};

class InventoryWindow final : public SSNewUIWindow
{
public:
    InventoryWindow()
    {
        mV.views.assign(std::begin(ssinv::kViewNames), std::end(ssinv::kViewNames));
        mV.rows.resize(kPool);
        mTree = std::make_unique<LLInventoryRows>();
        mRenameSink = std::make_shared<RenameSink>([this](const LLUUID& id) { beginRename(id); });
        // as the last one was left: its view, open folders, selected item and top row
        if (gLeft.set)
        {
            if (gLeft.view != 0)
            {
                mV.view = std::clamp(gLeft.view, 0, 2);
                mTree->setMode(mV.view == 1 ? LLInventoryRows::Mode::Recent : LLInventoryRows::Mode::Worn);
            }
            mTree->setOpenFolders(gLeft.open);
            mPendingReveal   = gLeft.selected;
            mRevealSelection = gLeft.selected.notNull();
            mRestoreTop      = gLeft.top;
        }
        // what is not loaded yet loads now, as the classic inventory does when it opens (a box's contents
        // just copied, an unopened folder: Recent and All show them, and their bridges know them)
        if (gInventory.isInventoryUsable())
            LLInventoryModelBackgroundFetch::instance().start();
    }
    const char* rml() const override { return SSNewUIWindowDocs::kInventoryRml; }
    const char* model() const override { return "inv"; }

    bool bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssinv::bind(m, mV, mEvents.dispatcher());
    }

    // ---- the document's one event (an event table, ssparts::Events), inev('name', ...) ----
    void addEvents()
    {
        mEvents.on("renameBlur", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            // the rename field lost the caret (a press on another row, the world, the bar): its name is kept
            if (mRenameStage == kRenameTyping)
                endRename(true);
        });
        mEvents.on("setView", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (a.size())
                setView(a.num(0));
        });
        mEvents.on("scroll", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (!a.size())
                return;
            if (mRenameStage)
                endRename(true); // (as a press elsewhere: the row is left)
            mV.scroll.first += a.real(0) > 0 ? 3 : -3;
            fill();
        });
        mEvents.on("press", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (a.size())
                pressRow(e, a.num(0));
        });
        mEvents.on("twist", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (!a.size())
                return;
            const int   i    = mV.scroll.first + a.num(0);
            const auto& rows = mTree->rows();
            if (i >= 0 && i < int(rows.size()) && rows[size_t(i)].folder)
            {
                mTree->toggleFolder(rows[size_t(i)].id);
                e.StopPropagation();
            }
        });
        mEvents.on("activate", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (!a.size())
                return;
            const int   i    = mV.scroll.first + a.num(0);
            const auto& rows = mTree->rows();
            if (i < 0 || i >= int(rows.size()))
                return;
            if (rows[size_t(i)].folder)
                mTree->toggleFolder(rows[size_t(i)].id);
            else
                activateItem(rows[size_t(i)].id); // the classic double click (wears, opens, plays)
        });
        mEvents.on("more", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            if (menuOpen())
            {
                closeMenu(); // (.wmenukeep: the button toggles its menu)
                return;
            }
            openMenu(&e);
        });
        mEvents.on("newWindow", [](Rml::Event&, const ssparts::EvArgs&)
        {
            SSNewUIWindows::instance().open("inventory", std::string(), true);
        });
        mEvents.on("sortMenu", [this](Rml::Event& e, const ssparts::EvArgs&) { openSortMenu(e.GetCurrentElement()); });
    }

    // A press on the row in slot `slot`: the right button opens the selection's menu (selecting the row first when it is
    // outside it), the left one selects (Ctrl adds, Shift ranges).
    void pressRow(Rml::Event& e, int slot)
    {
        const int  at      = mV.scroll.first + slot;
        const bool control = e.GetParameter<int>("ctrl_key", 0) != 0;
        const bool shift   = e.GetParameter<int>("shift_key", 0) != 0;
        if (at < 0 || at >= int(mOrder.size()))
            return;
        const LLUUID id = mOrder[size_t(at)];
        focusList();
        if (buttonOf(e) == 1)
        {
            // A right click within the set opens that set's menu.
            if (!mSelection.contains(id))
                select(at);
            openMenu(&e);
        }
        else if (buttonOf(e) == 0)
        {
            closeMenu();
            // Preserve an existing multi-selection until a plain press is
            // known to be a click. Drag capture can end the press early.
            if (!control && !shift && mSelection.contains(id))
                mPendingClick = id;
            else
                select(at, control, shift);
        }
    }

    const char* openField() const override { return "filter"; }

    void reveal(const std::string& target) override
    {
        if (target.rfind("filter:", 0) == 0) // the command surface's "Search my inventory for ..."
        {
            mV.filter = target.substr(7, 200);
            dirty("filter");
            return;
        }
        if (target.rfind("folder:", 0) != 0 || target.size() != 80) return;
        const LLUUID root(target.substr(7, 36));
        const LLUUID item(target.substr(44, 36));
        if (root.notNull() && !gInventory.getCategory(root)) return;
        // the item is shown where it lives: the whole tree (All), no search narrowing it away
        setView(0);
        if (!mV.filter.empty())
        {
            mV.filter.clear();
            dirty("filter");
        }
        mTree->setRoot(root);
        mTree->reveal(item);
        mSelection = LLInventorySelection<LLUUID>();
        mPendingReveal = item;
        mRevealSelection = true;
        mNext = 0;
    }

    bool sync(F64 now) override
    {
        const int slots = visibleRows("list", kRowDp, kPool);
        bool      again = slots != mV.scroll.fit;
        if (mV.filter != mLastFilter)
        {
            const bool cleared = mV.filter.empty() && !mLastFilter.empty();
            mLastFilter = mV.filter;
            mTree->setFilter(mV.filter);
            mV.scroll.first = 0;
            mResetScroll = true;
            closeMenu();
            // the search cleared with an item picked in it: the tree opens to it and shows it
            const int at = selectedIndex();
            if (cleared && at >= 0 && at < int(mOrder.size()))
            {
                const LLUUID picked = mOrder[size_t(at)];
                mTree->reveal(picked);
                mPendingReveal   = picked;
                mRevealSelection = true;
                mResetScroll     = false;
            }
        }
        const LLUUID top = !mResetScroll && mV.scroll.first >= 0 && mV.scroll.first < int(mOrder.size()) ? mOrder[size_t(mV.scroll.first)] : LLUUID::null;
        // Rebuilt on inventory / folder / filter changes only (the model's observer), at most 4x a
        // second while it changes (a big inventory loading).
        if (now >= mNext && mTree->refresh())
        {
            mNext = now + 0.25;
            rebuildOrder();
            // Keep the same top UUID on model reorder/insert, without forcing focus onscreen.
            const int top_index = LLInventorySelection<LLUUID>::index(mOrder, mRestoreTop.notNull() ? mRestoreTop : top);
            if (top_index >= 0)
            {
                mV.scroll.first = top_index;
                mRestoreTop.setNull();
            }
            mResetScroll = false;
            again = true;
        }
        if (again)
        {
            mV.scroll.fit = slots;
            if (mRevealSelection)
            {
                mV.scroll.reveal(selectedIndex());
                mRevealSelection = false;
            }
            fill();
        }
        renameStep(now);
        return false;
    }

    bool onKey(KEY key, MASK mask) override
    {
        if (mask & ~(MASK_CONTROL | MASK_SHIFT)) return false;
        mPendingClick.setNull();
        const bool control = (mask & MASK_CONTROL) != 0;
        const bool shift = (mask & MASK_SHIFT) != 0;
        if (control && !shift)
        {
            if (key == 'A')
            {
                closeMenu();
                mSelection.selectAll(mOrder);
                selectionChanged();
                return true;
            }
            const char* action = key == 'X' ? "Cut" : key == 'C' ? "Copy" : key == 'V' ? "Paste" : nullptr;
            if (action) { run(action); return true; }
        }
        if (control && shift && key == 'N') { newFolder(); return true; }
        if (shift && !control && key == KEY_F10) { openMenu(nullptr); return true; } // the item menu by the keys (decision 26)
        const auto& rows = mTree->rows();
        const int sel = selectedIndex();
        int target = -1;
        switch (key)
        {
            case KEY_UP: target = std::max(0, sel - 1); break;
            case KEY_DOWN: target = std::min(int(rows.size()) - 1, sel + 1); break;
            case KEY_PAGE_UP: target = std::max(0, sel - mV.scroll.fit); break;
            case KEY_PAGE_DOWN: target = std::min(int(rows.size()) - 1, sel + mV.scroll.fit); break;
            case KEY_HOME: target = 0; break;
            case KEY_END: target = int(rows.size()) - 1; break;
            case KEY_LEFT:
            case KEY_RIGHT:
                if (control || shift) return false;
                if (sel >= 0 && rows[size_t(sel)].folder && rows[size_t(sel)].open == (key == KEY_LEFT))
                    mTree->toggleFolder(rows[size_t(sel)].id);
                return sel >= 0;
            case KEY_RETURN:
                if (control || shift) return false;
                if (sel >= 0 && mSelection.ids().size() == 1 && rows[size_t(sel)].folder)
                    mTree->toggleFolder(rows[size_t(sel)].id);
                else if (sel >= 0 && mSelection.ids().size() == 1)
                    activateItem(rows[size_t(sel)].id); // as the classic double click
                else run("Open");
                return !mSelection.ids().empty();
            case KEY_DELETE:
                if (control || shift) return false;
                run("Delete");
                return !mSelection.ids().empty();
            case KEY_F2:
                if (control || shift) return false;
                run("Rename");
                return !mSelection.ids().empty();
            default: return false;
        }
        closeMenu();
        mSelection.navigate(mOrder, target, control, shift);
        if (target >= 0) mV.scroll.reveal(target);
        selectionChanged();
        return true;
    }
    bool onFieldKey(Rml::Element* field, KEY key, MASK mask) override
    {
        if (renaming(field))
            return renameKey(key, mask);
        if (key == KEY_DOWN || key == KEY_UP)
            return onKey(key, mask);
        return false;
    }

    // ---- the scroll bar: its thumb drags, a press on its track jumps there ----
    bool onScrollBar(Rml::Element* hover) const
    {
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
            if (e->IsClassSet("vbar"))
                return true;
        return false;
    }
    // The track's length in UI units (the framework's drag deltas are UI units), and the row a press at
    // `pointerY` (pixels from the document's top) puts at the top of the list.
    float trackUi() const
    {
        Rml::Element* bar = doc ? doc->GetElementById("vbar") : nullptr;
        const float   density = SSNewUIWindows::instance().density();
        return bar && density > 0.f ? bar->GetOffsetHeight() / density : 0.f;
    }
    void jumpTo(float pointerY)
    {
        Rml::Element* bar = doc ? doc->GetElementById("vbar") : nullptr;
        if (!bar || mV.scroll.count <= mV.scroll.fit) return;
        const float h = bar->GetOffsetHeight();
        if (h <= 0.f) return;
        const float thumb = h * mV.scroll.thumbH / 100.f;
        const float t     = std::clamp((pointerY - bar->GetAbsoluteTop() - thumb / 2.f) / std::max(1.f, h - thumb), 0.f, 1.f);
        mV.scroll.first = int(std::lround(t * float(mV.scroll.count - mV.scroll.fit)));
        fill();
    }

    // A press on the bar: on the thumb it follows the pointer from here; on the track it jumps there, then
    // follows. False: not the bar's.
    bool thumbPress(Rml::Element* hover)
    {
        if (!onScrollBar(hover))
            return false;
        mThumbDrag   = true;
        bool onThumb = false;
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
            if (e->IsClassSet("vthumb")) onThumb = true;
        if (!onThumb)
        {
            // the pointer in the RmlUi target (UI units from the bottom, times the UI scale)
            S32 x = 0, y = 0;
            LLUI::getInstance()->getMousePositionScreen(&x, &y);
            const S32 rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
            jumpTo(float(rootH - y) * SSNewUIWindows::instance().density());
        }
        mThumbFirst = mV.scroll.first;
        closeMenu();
        return true;
    }
    // The held thumb moves with the pointer (dy: UI units, up): the track's free length is the whole list.
    bool thumbMove(S32 dy)
    {
        if (!mThumbDrag)
            return false;
        const float track = trackUi() * (1.f - mV.scroll.thumbH / 100.f);
        if (track > 0.f && mV.scroll.count > mV.scroll.fit)
        {
            const int rows  = int(std::lround(-float(dy) / track * float(mV.scroll.count - mV.scroll.fit)));
            const int first = std::clamp(mThumbFirst + rows, 0, mV.scroll.count - mV.scroll.fit);
            if (first != mV.scroll.first) { mV.scroll.first = first; fill(); }
        }
        return true;
    }
    bool thumbEnd()
    {
        const bool held = mThumbDrag;
        mThumbDrag      = false;
        return held;
    }

    // ---- dragging an item out (onto the world, an avatar, a classic window) ----
    bool wantsDrag(Rml::Element* hover) override
    {
        mPendingClick.setNull();
        if (thumbPress(hover))
            return true; // the scroll bar's, not a row's
        mDragRow = rowAt(hover);
        mDragStarted = false;
        mDragID = mDragRow >= 0 && mDragRow < int(mOrder.size()) ? mOrder[size_t(mDragRow)] : LLUUID::null;
        return mDragID.notNull();
    }
    void dragMove(S32 dx, S32 dy) override
    {
        if (thumbMove(dy))
            return;
        if (mDragStarted || mDragRow < 0 || std::abs(dx) + std::abs(dy) < kDragMin)
            return;
        if (!mSelection.contains(mDragID)) return;
        mPendingClick.setNull();
        // Mark before beginMultiDrag takes capture: capture loss calls dragEnd synchronously.
        mDragStarted = true;
        mDragBridge = makeBridge();
        mDragBridge->startSelectionDrag(); // LLFolderViewModelInventory -> bridge startDrag/source
    }
    void dragEnd() override
    {
        if (thumbEnd())
            return;
        if (!mDragStarted && mPendingClick.notNull())
        {
            const int at = LLInventorySelection<LLUUID>::index(mOrder, mPendingClick);
            if (at >= 0) select(at);
        }
        mPendingClick.setNull();
        mDragRow = -1;
        mDragID.setNull();
        mDragStarted = false;
    }

    void inventoryDropAt(Rml::Element* hover, MASK mask, bool drop, EDragAndDropType type,
                         void* cargo, EAcceptance* accept, std::string& tooltip) override
    {
        *accept = ACCEPT_NO;
        const int at = rowAt(hover);
        if (at < 0 || at >= int(mOrder.size()) || !mTree->rows()[size_t(at)].folder) return;
        const LLUUID id = mOrder[size_t(at)];
        if (!mDropBridge || mDropID != id)
        {
            mDropBridge = InventorySelectionBridge::create({}, id);
            mDropID = id;
        }
        if (mDropBridge->dropOn(id, mask, drop, type, cargo, tooltip)) *accept = ACCEPT_YES_MULTI;
        if (drop) mNext = 0;
    }

    void onClosed() override
    {
        // left for the next window (see gLeft)
        gLeft.set      = true;
        gLeft.view     = mV.view;
        gLeft.open     = mTree->openFolders();
        const int at   = selectedIndex();
        gLeft.selected = at >= 0 && at < int(mOrder.size()) ? mOrder[size_t(at)] : LLUUID::null;
        gLeft.top      = mV.scroll.first >= 0 && mV.scroll.first < int(mOrder.size()) ? mOrder[size_t(mV.scroll.first)] : LLUUID::null;
        closeMenu();
        mRenameStage = 0; // (closing: nothing renamed)
        mRenameID.setNull();
    }


    bool onTest(const LLSD& args) override
    {
        if (args.has("view"))
            setView(args["view"].asInteger());
        if (args.has("filter"))
        {
            mV.filter = args["filter"].asString();
            dirty("filter");
            mLastFilter = mV.filter;
            mTree->setFilter(mV.filter);
            mV.scroll.first = 0;
        }
        mTree->refresh();
        rebuildOrder();
        if (args.has("toggle"))
        {
            const auto& rows = mTree->rows();
            const size_t i   = size_t(std::max(0, args["toggle"].asInteger()));
            if (i < rows.size() && rows[i].folder)
                mTree->toggleFolder(rows[i].id);
            mTree->refresh();
            rebuildOrder();
        }
        if (args.has("select"))
            select(args["select"].asInteger(), args["control"].asBoolean(), args["shift"].asBoolean());
        if (args["selectAll"].asBoolean()) { mSelection.selectAll(mOrder); selectionChanged(); }
        if (args.has("key")) onKey(KEY(args["key"].asInteger()), MASK(args["mask"].asInteger()));
        if (args["menu"].asBoolean())
            openMenu(nullptr);
        fill();
        return true;
    }

private:
    // The sort button: the classic inventory's sort choices (by name or date, folders by name, system folders on
    // top), on the view's own order (Recent keeps its own, as the classic Recent tab).
    void openSortMenu(Rml::Element* button)
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        if (!button || !c || c->GetDensityIndependentPixelRatio() <= 0.f)
            return;
        closeMenu();
        const char* key   = mV.view == 1 ? "RecentItemsSortOrder" : "InventorySortOrder";
        const U32   order = gSavedSettings.getU32(key);
        const auto  row   = [](const char* label, bool on) { ssparts::MenuRow r; r.label = label; r.check = true; r.on = on; return r; };
        std::vector<ssparts::MenuRow> rows = { row("By name", !(order & LLInventoryFilter::SO_DATE)),
                                               row("By date", (order & LLInventoryFilter::SO_DATE) != 0),
                                               row("Folders always by name", (order & LLInventoryFilter::SO_FOLDERS_BY_NAME) != 0),
                                               row("System folders on top", (order & LLInventoryFilter::SO_SYSTEM_FOLDERS_TO_TOP) != 0) };
        rows[2].sep = true;
        const float d = c->GetDensityIndependentPixelRatio();
        const float x = (button->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / d;
        const float y = (button->GetAbsoluteTop() + button->GetOffsetHeight() - doc->GetAbsoluteTop()) / d + 4.f;
        showMenu(std::move(rows), x, y, [this, key](int pick)
                 {
                     U32 o = gSavedSettings.getU32(key);
                     if (pick == 0) o &= ~U32(LLInventoryFilter::SO_DATE);
                     else if (pick == 1) o |= LLInventoryFilter::SO_DATE;
                     else if (pick == 2) o ^= LLInventoryFilter::SO_FOLDERS_BY_NAME;
                     else if (pick == 3) o ^= LLInventoryFilter::SO_SYSTEM_FOLDERS_TO_TOP;
                     else return;
                     gSavedSettings.setU32(key, o);
                     mTree->markDirty();
                     mNext = 0;
                 });
    }

    void setView(int v)
    {
        v = std::clamp(v, 0, 2);
        if (v == mV.view)
            return;
        mV.view = v;
        mResetScroll = true;
        mTree->setMode(v == 0 ? LLInventoryRows::Mode::All : v == 1 ? LLInventoryRows::Mode::Recent : LLInventoryRows::Mode::Worn);
        mV.scroll.first = 0;
        closeMenu();
        dirty("view");
        mNext = 0;
    }

    void focusList()
    {
        if (!doc || !doc->GetContext()) return;
        auto* field = doc->GetContext()->GetFocusElement();
        if (field && (field->GetTagName() == "input" || field->GetTagName() == "textarea")) ssnewui::leaveField(field);
    }

    int rowAt(Rml::Element* hover) const
    {
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
            if (e->IsClassSet("vrow"))
            {
                int slot = 0;
                for (auto* previous = e->GetPreviousSibling(); previous; previous = previous->GetPreviousSibling())
                    if (previous->IsClassSet("vrow")) ++slot;
                return mV.scroll.first + slot;
            }
        return -1;
    }

    int selectedIndex() const { return mSelection.focusIndex(mOrder); }
    // a double click / Enter on one item: its own action, as the classic double click (wear, open, play)
    void activateItem(const LLUUID&)
    {
        // the classic double click on the selection: its bridges' openItem (wear, attach, open, play)
        if (mSelection.ids().empty()) return;
        makeBridge()->openSelected();
        mNext = 0;
    }

    void rebuildOrder()
    {
        mOrder.clear();
        for (const auto& row : mTree->rows()) mOrder.push_back(row.id);
        mSelection.reconcile(mOrder);
        if (mPendingReveal.notNull())
        {
            const int at = LLInventorySelection<LLUUID>::index(mOrder, mPendingReveal);
            if (at >= 0) { mSelection.select(mOrder, at); mPendingReveal.setNull(); }
        }
    }

    void select(int at, bool control = false, bool shift = false)
    {
        mSelection.select(mOrder, at, control, shift);
        mV.scroll.reveal(at);
        selectionChanged();
    }

    void selectionChanged()
    {
        fill();
    }

    // What the classic row's suffix says: a link (as a word), or what we may not do with our own item (as the
    // icon set's No copy / No modify / No transfer, each saying its words on pointing); a calling card says none.
    static void permMarks(const LLViewerInventoryItem* item, Row& r)
    {
        if (LLAssetType::lookupIsLinkType(item->getType())) { r.link = "broken link"; return; }
        if (item->getIsLinkType()) { r.link = "link"; return; }
        const LLPermissions& p = item->getPermissions();
        if (item->getType() == LLAssetType::AT_CALLINGCARD || p.getOwner() != gAgent.getID()) return;
        r.noCopy     = !p.allowCopyBy(gAgent.getID());
        r.noModify   = !p.allowModifyBy(gAgent.getID());
        r.noTransfer = !p.allowOperationBy(PERM_TRANSFER, gAgent.getID());
    }

    // The worn mark says "worn" ("active" for a gesture); on pointing, where: an attachment's point, a
    // wearable's slot.
    static void wornMarks(const LLViewerInventoryItem* item, Row& r)
    {
        r.worn_ = "worn";
        if (item->getType() == LLAssetType::AT_GESTURE) { r.worn_ = "active"; r.wornTip = "Active gesture"; return; }
        if (item->getType() == LLAssetType::AT_OBJECT)
        {
            std::string point;
            r.wornTip = isAgentAvatarValid() && gAgentAvatarp->getAttachedPointName(item->getLinkedUUID(), point) && !point.empty()
                        ? "Worn on " + LLTrans::getString(point) : std::string("Worn");
            return;
        }
        r.wornTip = item->isWearableType() ? "Worn as " + LLWearableType::getInstance()->getTypeLabel(item->getWearableType())
                                           : std::string("Worn");
    }

    std::shared_ptr<InventorySelectionBridge> makeBridge() const
    {
        uuid_vec_t ordered;
        for (const LLUUID& id : mOrder) if (mSelection.contains(id)) ordered.push_back(id);
        return InventorySelectionBridge::create(ordered, mSelection.anchor(), mRenameSink);
    }

    void fill()
    {
        const auto& rows = mTree->rows();
        if (mV.scroll.update(int(rows.size()), mV.scroll.fit))
        {
            dirty("thumbTop");
            dirty("thumbH");
        }
        // every view is a tree now (a search, Recent and Worn as the classic filtered tree)
        const bool flat = mTree->mode() != LLInventoryRows::Mode::All || !mV.filter.empty();
        for (int i = 0; i < kPool; ++i)
        {
            Row&       r   = mV.rows[size_t(i)];
            const int  idx = mV.scroll.first + i;
            const bool use = i < mV.scroll.fit && idx < mV.scroll.count;
            r              = Row();
            r.used         = use;
            r.deco         = "none"; // never an empty llimage() (the instancer refuses it)
            if (!use)
                continue;
            const LLInventoryRows::Row& src = rows[size_t(idx)];
            r.label    = src.name;
            r.deco     = src.icon.empty() ? std::string("none") : "llimage(" + src.icon + ")";
            r.indent   = src.depth * kIndent;
            r.twist    = src.folder ? (src.open ? "open" : "closed") : "";
            r.selected = mSelection.contains(src.id);
            r.focused  = src.id == mSelection.focus();
            r.anchor   = src.id == mSelection.anchor();
            r.worn     = src.worn;
            r.editing  = mRenameStage >= kRenameShown && src.id == mRenameID;
            if (const LLViewerInventoryItem* item = src.folder ? nullptr : gInventory.getItem(src.id))
            {
                permMarks(item, r);
                if (r.worn) wornMarks(item, r);
            }
        }
        dirty("rows");
        dirty("count");
        placeRenamer();
        std::string status;
        if (gInventory.isInventoryUsable() && !LLInventoryModelBackgroundFetch::instance().isEverythingFetched())
            status = "Fetching items...  ";
        if (flat)
            status += llformat("%d found", mV.scroll.count);
        else
            status += llformat("%d rows", mV.scroll.count);
        status += llformat("  ·  %d selected", int(mSelection.ids().size()));
        if (const bool has = !mSelection.ids().empty(); has != mV.hasSel)
        {
            mV.hasSel = has;
            dirty("hasSel");
        }
        if (status != mV.status)
        {
            mV.status = status;
            dirty("status");
        }
        const std::string empty = !mV.filter.empty() ? "No matches." : mV.view == 1 ? "Nothing new since you last logged off." : mV.view == 2 ? "Nothing worn." : "Loading...";
        if (empty != mV.emptyText)
        {
            mV.emptyText = empty;
            dirty("emptyText");
        }
    }

    void openMenu(const Rml::Event* event)
    {
        closeMenu();
        if (mSelection.ids().empty() || !doc) return;
        mMenuBridge = makeBridge();
        LLMenuGL* options = mMenuBridge->menu(true);
        if (!options) return;
        std::vector<SSNewUIMenus::Action> rows = itemMenu(options, mMenuBridge);
        if (rows.empty()) return;
        // the window's menu (decision 26): at the pointer, or from the keys at the selected row, its first row hot
        const float d  = doc->GetContext()->GetDensityIndependentPixelRatio();
        const bool keys = event == nullptr;
        float x = 24.f, y = 110.f;
        if (!keys && d > 0.f)
        {
            x = (event->GetParameter<float>("mouse_x", 0.f) - doc->GetAbsoluteLeft()) / d;
            y = (event->GetParameter<float>("mouse_y", 0.f) - doc->GetAbsoluteTop()) / d;
        }
        else if (Rml::Element* list = doc->GetElementById("list"); list && d > 0.f)
        {
            mV.scroll.reveal(selectedIndex()); // (the selected row in view first: the menu opens beside it)
            fill();
            const int at = std::max(0, selectedIndex() - mV.scroll.first);
            y = (list->GetAbsoluteTop() - doc->GetAbsoluteTop()) / d + float(at + 1) * kRowDp;
        }
        showMenu(SSNewUIMenus::rowsOf(std::move(rows)), x, y, {}, ssparts::kMenuWidthDp, keys);
    }

    // A classic entry as a row: it runs the classic item itself (its own enable rule and commit), the
    // bridge that built it kept alive with it; a branch (Attach To ...) as its submenu.
    static SSNewUIMenus::Action rowOf(LLMenuItemGL* item, const std::shared_ptr<InventorySelectionBridge>& owner, int depth = 0)
    {
        SSNewUIMenus::Action a;
        a.label = item->getLabel();
        a.off   = !ssnewuiMenuItemAvailable<LLMenuGL>(item);
        if (auto* branch = dynamic_cast<LLMenuItemBranchGL*>(item); branch && depth < 2)
        {
            if (LLMenuGL* menu = branch->getBranch())
                for (U32 i = 0; i < menu->getItemCount(); ++i)
                    if (LLMenuItemGL* sub = menu->getItem(S32(i)); sub && sub->getVisible() && !dynamic_cast<LLMenuItemSeparatorGL*>(sub))
                        a.sub.push_back(rowOf(sub, owner, depth + 1));
            if (a.sub.empty())
                a.off = true;
            return a;
        }
        const LLHandle<LLView> handle = item->getHandle();
        a.run = [handle, owner]()
        {
            if (auto* it = dynamic_cast<LLMenuItemGL*>(handle.get()); it && ssnewuiMenuItemAvailable<LLMenuGL>(it))
                it->onCommit(); // the classic entry's own action, as a click on it
        };
        return a;
    }

    // The classic menu for the selection, ordered (ssinv::itemMenu, rule 8.4): what it is for and Properties,
    // editing, More, then what destroys.
    static std::vector<SSNewUIMenus::Action> itemMenu(LLMenuGL* options, const std::shared_ptr<InventorySelectionBridge>& owner)
    {
        std::vector<std::string> shown;
        std::map<std::string, LLMenuItemGL*> byName;
        for (U32 i = 0; i < options->getItemCount(); ++i)
        {
            LLMenuItemGL* item = options->getItem(S32(i));
            if (!item || !item->getVisible() || dynamic_cast<LLMenuItemSeparatorGL*>(item)) continue;
            if (byName.emplace(item->getName(), item).second) shown.push_back(item->getName());
        }
        std::vector<SSNewUIMenus::Action> rows;
        for (const ssinv::MenuSlot& slot : ssinv::itemMenu(shown))
        {
            SSNewUIMenus::Action a;
            if (slot.isMore)
            {
                a.label = "More";
                for (const std::string& name : slot.more) a.sub.push_back(rowOf(byName[name], owner));
            }
            else
                a = rowOf(byName[slot.name], owner);
            a.lineAbove = slot.lineAbove;
            a.bad       = slot.bad;
            rows.push_back(std::move(a));
        }
        return rows;
    }


    void newFolder()
    {
        if (mSelection.anchor().isNull()) return;
        auto anchor = InventorySelectionBridge::create({mSelection.anchor()}, mSelection.anchor(), mRenameSink);
        anchor->invoke("New Folder"); // permission/visibility from the anchor's classic menu
        mNext = 0;
    }

    // ---- the inline rename (the classic renamer): the row's name becomes a field, the whole name selected;
    // Enter or a press anywhere else keeps what was typed, Esc keeps the old name; an empty or unchanged name
    // renames nothing (ssinv::renamedTo). The classic Rename entry (and F2 through it) decides whether the item
    // may be renamed: greyed for a no-modify item, a multi-selection, the Library. ----
    enum { kRenameNone = 0, kRenameWaiting, kRenameShown, kRenameTyping };

    void beginRename(const LLUUID& id)
    {
        if (mRenameStage) endRename(true);
        const LLInventoryObject* object = gInventory.getObject(id);
        if (!object) return;
        mRenameID    = id;
        mRenameFrom  = object->getName();
        mRenameStage = kRenameWaiting;
        mRenameUntil = 0.0;
        mRenameLost  = false;
        mTree->reveal(id); // a new item in a closed folder: its folders open
        mNext = 0;
    }

    bool renaming(Rml::Element* field) const { return mRenameStage && field && field->GetId() == "rename"; }

    bool renameKey(KEY key, MASK mask)
    {
        if (key == KEY_RETURN && mask == MASK_NONE) { endRename(true); return true; }
        if (key == KEY_ESCAPE && mask == MASK_NONE) { endRename(false); return true; }
        return false; // the field's editing keys
    }

    Rml::ElementFormControlInput* renameField() const
    {
        return doc ? dynamic_cast<Rml::ElementFormControlInput*>(doc->GetElementById("rename")) : nullptr;
    }

    // Each frame while renaming: the row selected and in view, then the field shown, then the caret in it.
    void renameStep(F64 now)
    {
        if (!mRenameStage) return;
        if (mRenameUntil == 0.0) mRenameUntil = now + 5.0; // a new item may take a moment to arrive
        if (mRenameStage == kRenameWaiting)
        {
            const int at = LLInventorySelection<LLUUID>::index(mOrder, mRenameID);
            if (at >= 0)
            {
                if (mSelection.ids().size() != 1 || !mSelection.contains(mRenameID)) mSelection.select(mOrder, at);
                mV.scroll.reveal(at);
                mRenameStage = kRenameShown;
                fill();
            }
            else if (now > mRenameUntil) endRename(false);
            return;
        }
        if (mRenameStage == kRenameShown)
        {
            Rml::ElementFormControlInput* field = renameField();
            if (field && mV.renaming && field->IsVisible(true))
                field->SetValue(mRenameFrom);
            if (field && mV.renaming && field->IsVisible(true) && SSNewUI::instance().takeKeyboard(field)) // (focuses it)
            {
                field->Select(); // (only once focused)
                mRenameStage = kRenameTyping;
                changed      = true;
            }
            else if (now > mRenameUntil) endRename(false); // (a modal dialog up meanwhile: no rename)
            return;
        }
        if (mRenameLost) endRename(true); // its row left the view (a refresh, a search)
    }

    void endRename(bool keep)
    {
        if (!mRenameStage) return;
        const bool        typing = mRenameStage == kRenameTyping;
        const LLUUID      id     = mRenameID;
        const std::string from   = mRenameFrom;
        Rml::ElementFormControlInput* field = renameField();
        const std::string typed  = field ? std::string(field->GetValue()) : std::string();
        mRenameStage = kRenameNone; // (before the blur below calls back)
        mRenameID.setNull();
        mRenameLost = false;
        if (field && doc->GetContext() && doc->GetContext()->GetFocusElement() == field)
        {
            ssnewui::leaveField(field); // Enter / Esc: the keys are the list's again (F2, the arrows)
            gFocusMgr.setKeyboardFocus(nullptr);
        }
        fill();
        changed = true;
        const std::string name = keep && typing ? ssinv::renamedTo(from, typed) : std::string();
        if (!name.empty())
        {
            InventorySelectionBridge::renameTo(id, name);
            mNext = 0;
        }
    }

    // The field over the renamed row: where the row is, its indent; out of view while typing, it is done.
    void placeRenamer()
    {
        bool shown = false;
        int  top = 0, indent = 0;
        if (mRenameStage >= kRenameShown)
        {
            const auto& rows = mTree->rows();
            const int   at   = LLInventorySelection<LLUUID>::index(mOrder, mRenameID);
            const int   slot = at - mV.scroll.first;
            if (at >= 0 && at < int(rows.size()) && slot >= 0 && slot < mV.scroll.fit)
            {
                shown  = true;
                top    = slot;
                indent = rows[size_t(at)].depth * kIndent;
            }
            else if (mRenameStage == kRenameTyping)
                mRenameLost = true;
        }
        if (shown != mV.renaming) { mV.renaming = shown; dirty("renaming"); }
        if (top != mV.renameTop) { mV.renameTop = top; dirty("renameTop"); }
        if (indent != mV.renameIndent) { mV.renameIndent = indent; dirty("renameIndent"); }
    }

    void run(const std::string& name)
    {
        if (mSelection.ids().empty()) return;
        // A fresh command root fixes both action-time enable rules and asynchronous selection.
        auto command = makeBridge();
        command->invoke(name);
        mNext = 0;
    }

    ssinv::View                      mV; // what the document binds (ssnewuiinventoryview.h)

    ssparts::Events mEvents; // its document's events (addEvents)
    std::string                      mLastFilter;
    std::unique_ptr<LLInventoryRows> mTree;
    LLInventorySelection<LLUUID>     mSelection;
    uuid_vec_t                       mOrder;
    LLUUID                           mPendingClick, mPendingReveal, mDragID, mDropID;
    std::shared_ptr<InventorySelectionBridge> mMenuBridge, mDragBridge, mDropBridge;
    bool                             mResetScroll = false;
    bool                             mRevealSelection = false;
    LLUUID                           mRestoreTop;           // the row the last window had at its top (once)
    bool                             mThumbDrag = false;    // the scroll bar's thumb is held
    int                              mThumbFirst = 0;       // the first row when it was taken
    F64                              mNext = 0;
    int                              mDragRow = -1;
    bool                             mDragStarted = false;
    std::shared_ptr<RenameSink>      mRenameSink;            // the command roots' way to the inline rename
    LLUUID                           mRenameID;              // the item renamed in place
    std::string                      mRenameFrom;            // its name when it started
    int                              mRenameStage = 0;       // kRename*
    F64                              mRenameUntil = 0.0;     // waiting for its row / field until then
    bool                             mRenameLost = false;    // its row left the view while typing
};
} // namespace

bool ssNewUIShowInInventory(const LLUUID& item)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (item.isNull() || !windows.routes("inventory") || !gInventory.getObject(item))
        return false;
    if (SSNewUIWindow* w = windows.open("inventory"))
        w->reveal("folder:" + LLUUID::null.asString() + ":" + item.asString());
    return true; // (refused as the classic one would be: nothing opens)
}

void ssNewUIRegisterInventory(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind             = "inventory";
    k.title            = "Inventory";
    k.place            = { -12.f, 56.f, 360.f, 560.f }; // top right, under the bar
    k.minW             = 280.f;
    k.minH             = 260.f;
    k.multi            = true;
    k.restoreInstances = true;
    k.make             = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<InventoryWindow>(); };
    windows.registerKind(k);
}
