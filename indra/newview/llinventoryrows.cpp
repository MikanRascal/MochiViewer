// #703 The inventory as a flat list of visible rows (see llinventoryrows.h).
#include "llviewerprecompiledheaders.h"
#include "llinventoryrows.h"

#include "llappearancemgr.h"
#include "llinventorybridge.h"
#include "llinventoryfilter.h"
#include "llinventoryfunctions.h"
#include "llinventoryicon.h"
#include "llviewerfoldertype.h"
#include "llinventorymodel.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"

#include <algorithm>
#include <cctype>
#include <new>

namespace
{
std::string fold(const std::string& s)
{
    std::string out = s;
    for (char& c : out)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// Items as LLInventorySort orders them: by name (equal names: newer first) or, with SO_DATE, newest first
// (equal dates: by name).
void sortItems(std::vector<LLViewerInventoryItem*>& v, U32 order)
{
    const bool by_date = order & LLInventoryFilter::SO_DATE;
    std::stable_sort(v.begin(), v.end(), [by_date](const LLViewerInventoryItem* a, const LLViewerInventoryItem* b)
    {
        if (by_date && a->getCreationDate() != b->getCreationDate())
            return a->getCreationDate() > b->getCreationDate();
        const int c = LLStringUtil::compareDict(a->getName(), b->getName());
        return c != 0 ? c < 0 : a->getCreationDate() > b->getCreationDate();
    });
}
// Folders as the classic folder view orders them: with "system folders to top" (SO_SYSTEM_FOLDERS_TO_TOP)
// system folders, then the RLV shared root, then Trash, then the rest; without it only the RLV root stays
// pinned and, sorting by date, Trash goes last. Then by name (folders carry no date of their own here).
void sortFolders(std::vector<LLViewerInventoryCategory*>& v, U32 order)
{
    const bool system_to_top = order & LLInventoryFilter::SO_SYSTEM_FOLDERS_TO_TOP;
    const bool by_date       = order & LLInventoryFilter::SO_DATE;
    auto rank = [system_to_top, by_date](const LLViewerInventoryCategory* c)
    {
        const EInventorySortGroup g = inventory_folder_sort_group(c->getUUID(), c->getPreferredType());
        if (system_to_top)
            return int(g);
        if (g == SG_RLV_FOLDER)
            return 0;
        return by_date && g == SG_TRASH_FOLDER ? 2 : 1;
    };
    std::stable_sort(v.begin(), v.end(), [&](const LLViewerInventoryCategory* a, const LLViewerInventoryCategory* b)
    {
        const int ra = rank(a), rb = rank(b);
        if (ra != rb)
            return ra < rb;
        return LLStringUtil::compareDict(a->getName(), b->getName()) < 0;
    });
}
} // namespace

LLInventoryRows::LLInventoryRows()
{
    gInventory.addObserver(this);
}

LLInventoryRows::~LLInventoryRows()
{
    if (gInventory.containsObserver(this))
        gInventory.removeObserver(this);
}

void LLInventoryRows::toggleFolder(const LLUUID& id)
{
    if (filtered())
    {
        if (!mFilterClosed.erase(id))
            mFilterClosed.insert(id);
        mDirty = true;
        return;
    }
    if (!mOpen.erase(id))
    {
        mOpen.insert(id);
        gInventory.fetchDescendentsOf(id); // opening a folder loads it, as in the classic tree
    }
    mDirty = true;
}

void LLInventoryRows::setMode(Mode mode)
{
    if (mode == mMode)
        return;
    mMode  = mode;
    mFilterClosed.clear();
    mDirty = true;
}

void LLInventoryRows::setFilter(const std::string& filter)
{
    if (filter == mFilter)
        return;
    mFilter = filter;
    mFilterClosed.clear();
    mDirty  = true;
}

void LLInventoryRows::addFolderRow(const LLUUID& id, int depth)
{
    LLViewerInventoryCategory* cat = gInventory.getCategory(id);
    if (!cat)
        return;
    Row r;
    r.id     = id;
    r.name   = cat->getName();
    r.depth  = depth;
    r.folder = true;
    r.open   = mOpen.count(r.id) != 0;
    r.icon   = LLViewerFolderType::lookupIconName(cat->getPreferredType(), r.open);
    mRows.push_back(std::move(r));
    if (mRows.back().open)
        addFolder(id, depth + 1);
}

void LLInventoryRows::addFolder(const LLUUID& id, int depth)
{
    LLInventoryModel::cat_array_t*  cats  = nullptr;
    LLInventoryModel::item_array_t* items = nullptr;
    gInventory.getDirectDescendentsOf(id, cats, items);
    std::vector<LLViewerInventoryCategory*> folders;
    std::vector<LLViewerInventoryItem*>     things;
    if (cats)
        for (const auto& c : *cats)
            folders.push_back(c.get());
    if (items)
        for (const auto& i : *items)
            things.push_back(i.get());
    sortFolders(folders, sortOrder());
    sortItems(things, sortOrder());
    for (LLViewerInventoryCategory* cat : folders)
    {
        if (mRows.size() >= kMaxRows)
            return;
        addFolderRow(cat->getUUID(), depth);
    }
    for (LLViewerInventoryItem* item : things)
    {
        if (mRows.size() >= kMaxRows)
            return;
        Row r;
        r.id    = item->getUUID();
        r.name  = item->getName();
        r.icon  = LLInventoryIcon::getIconName(item->getType(), item->getInventoryType(), item->getFlags());
        r.depth = depth;
        r.worn  = get_is_item_worn(item);
        mRows.push_back(std::move(r));
    }
}

namespace
{
// The classic Worn tab's types (llpanelmaininventory.cpp): wearables, attachments and objects. An active
// gesture counts as worn for get_is_item_worn, but the tab never lists it; nor a link (the outfit's).
bool wornKind(const LLViewerInventoryItem* item)
{
    const LLInventoryType::EType t = item->getInventoryType();
    return !item->getIsLinkType() && (t == LLInventoryType::IT_WEARABLE || t == LLInventoryType::IT_ATTACHMENT || t == LLInventoryType::IT_OBJECT)
           && get_is_item_worn(item);
}
} // namespace

U32 LLInventoryRows::sortOrder() const
{
    // the classic Recent tab has its own sort order (by date by default); every other view the inventory's
    return gSavedSettings.getU32(mMode == Mode::Recent ? "RecentItemsSortOrder" : "InventorySortOrder");
}

bool LLInventoryRows::addFiltered(const LLUUID& id, const std::string& folded, int depth, std::vector<Row>& out)
{
    if (depth > 64 || out.size() >= kMaxRows)
        return false;
    // The Trash and the current outfit's links are not shown in a filtered tree (as the classic filters).
    const LLUUID& trash = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
    const LLUUID& cof   = gInventory.findCategoryUUIDForType(LLFolderType::FT_CURRENT_OUTFIT);
    if (mMode != Mode::All && (id == trash || id == cof))
        return false;
    // Recent: since the last logoff (the classic Recent tab's default).
    static LLCachedControl<U32> last_logoff(gSavedPerAccountSettings, "LastLogoff", 0);
    const time_t since = time_t(U32(last_logoff));
    LLInventoryModel::cat_array_t*  cats  = nullptr;
    LLInventoryModel::item_array_t* items = nullptr;
    gInventory.getDirectDescendentsOf(id, cats, items);
    std::vector<LLViewerInventoryCategory*> folders;
    std::vector<LLViewerInventoryItem*>     things;
    if (cats)
        for (const auto& c : *cats)
            folders.push_back(c.get());
    if (items)
        for (const auto& i : *items)
        {
            LLViewerInventoryItem* item = i.get();
            if (!folded.empty() && fold(item->getName()).find(folded) == std::string::npos)
                continue;
            if (mMode == Mode::Worn && !wornKind(item))
                continue;
            if (mMode == Mode::Recent && time_t(item->getCreationDate()) <= since)
                continue;
            things.push_back(item);
        }
    const U32 order = sortOrder();
    sortFolders(folders, order);
    sortItems(things, order);
    // what this folder holds that matches, somewhere below (folders first, as the tree)
    std::vector<Row> inner;
    for (LLViewerInventoryCategory* cat : folders)
    {
        std::vector<Row> sub;
        const bool below = addFiltered(cat->getUUID(), folded, depth + 1, sub);
        // a folder whose own name matches a search shows too (closed when nothing inside matches)
        const bool named = mMode == Mode::All && !folded.empty() && fold(cat->getName()).find(folded) != std::string::npos;
        if (!below && !named)
            continue;
        Row r;
        r.id     = cat->getUUID();
        r.name   = cat->getName();
        r.depth  = depth;
        r.folder = true;
        r.open   = below && mFilterClosed.count(r.id) == 0;
        r.icon   = LLViewerFolderType::lookupIconName(cat->getPreferredType(), r.open);
        inner.push_back(std::move(r));
        if (inner.back().open)
            inner.insert(inner.end(), std::make_move_iterator(sub.begin()), std::make_move_iterator(sub.end()));
    }
    for (LLViewerInventoryItem* item : things)
    {
        Row r;
        r.id    = item->getUUID();
        r.name  = item->getName();
        r.icon  = LLInventoryIcon::getIconName(item->getType(), item->getInventoryType(), item->getFlags());
        r.depth = depth;
        r.worn  = get_is_item_worn(item);
        inner.push_back(std::move(r));
    }
    if (inner.empty())
        return false;
    out.insert(out.end(), std::make_move_iterator(inner.begin()), std::make_move_iterator(inner.end()));
    return true;
}

void LLInventoryRows::setRoot(const LLUUID& id)
{
    mRoot = id;
    mDirty = true;
}

void LLInventoryRows::reveal(const LLUUID& id)
{
    auto* object = gInventory.getObject(id);
    // Corrupt parent cycles cannot turn a UI request into an unbounded walk.
    for (unsigned depth = 0; object && depth < 256; ++depth)
    {
        const LLUUID parent = object->getParentUUID();
        if (parent.isNull() || parent == mRoot) break;
        mOpen.insert(parent);
        object = gInventory.getObject(parent);
    }
    mDirty = true;
}

bool LLInventoryRows::refresh()
{
    if (!mDirty)
        return false;
    mDirty = false;
    try
    {
        mRows.clear();
        const LLUUID root = mRoot.notNull() ? mRoot : gInventory.getRootFolderID();
        if (root.isNull())
            return true;
        if (!filtered())
        {
            // My Inventory's contents, then the Library as a folder of its own (closed at first).
            addFolder(root, 0);
            const LLUUID& library = gInventory.getLibraryRootFolderID();
            if (mRoot.isNull() && library.notNull() && mRows.size() < kMaxRows)
                addFolderRow(library, 0);
        }
        else
        {
            // search / Recent / Worn: the classic filtered tree (a search looks in the Library too)
            std::vector<Row> rows;
            addFiltered(root, fold(mFilter), 0, rows);
            const LLUUID& library = gInventory.getLibraryRootFolderID();
            if (mMode == Mode::All && mRoot.isNull() && library.notNull() && rows.size() < kMaxRows)
            {
                std::vector<Row> lib;
                if (addFiltered(library, fold(mFilter), 1, lib))
                {
                    Row r;
                    r.id     = library;
                    r.name   = gInventory.getCategory(library) ? gInventory.getCategory(library)->getName() : std::string("Library");
                    r.folder = true;
                    r.open   = mFilterClosed.count(library) == 0;
                    r.icon   = LLViewerFolderType::lookupIconName(LLFolderType::FT_ROOT_INVENTORY, r.open);
                    rows.push_back(std::move(r));
                    if (rows.back().open)
                        rows.insert(rows.end(), std::make_move_iterator(lib.begin()), std::make_move_iterator(lib.end()));
                }
            }
            mRows = std::move(rows);
        }
    }
    catch (const std::bad_alloc&)
    {
        mRows.clear(); // retried on the next change
        mDirty = true;
    }
    return true;
}

void LLInventoryRows::activate(const LLUUID& id)
{
    if (gInventory.getCategory(id))
        return; // folders open in place (toggleFolder)
    if (get_can_item_be_worn(id))
    {
        LLAppearanceMgr::instance().wearItemOnAvatar(id, true, false);
        return;
    }
    LLInvFVBridgeAction::doAction(id, &gInventory); // notecards, textures, scripts, landmarks ...
}
