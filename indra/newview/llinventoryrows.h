// #703 The inventory as a flat list of visible rows, UI-independent: a folder tree (open folders
// expanded, folders first, sorted as the classic inventory's InventorySortOrder; My Inventory, then the
// Library). A search, Recent and Worn are the classic filtered tree: the folders that hold a match, opened,
// with the matches in them (a folder whose name matches shows too). Any view
// virtualises over it (the new interface materialises only the rows on screen from a fixed pool).
// Rebuilt only when the inventory or the open folders / filter / view change; bounded (kMaxRows).
#pragma once

#include "llinventoryobserver.h"
#include "lluuid.h"
#include <set>
#include <string>
#include <vector>

class LLInventoryRows : public LLInventoryObserver
{
public:
    struct Row
    {
        LLUUID      id;
        std::string name;
        std::string icon;  // skin image name (LLInventoryIcon)
        int         depth  = 0;
        bool        folder = false, open = false, worn = false;
    };
    // All: the tree; Recent: items made or received since the last logoff (the classic Recent tab, sorted
    // by RecentItemsSortOrder); Worn: what is worn and attached (wearables, attachments, objects: the
    // classic Worn tab's types; no active gestures, no links). A filter narrows any of them.
    enum class Mode
    {
        All,
        Recent,
        Worn
    };
    static constexpr size_t kMaxRows = 20000;

    LLInventoryRows();
    ~LLInventoryRows() override;
    void changed(U32 mask) override { mDirty = true; }

    // Rebuilds when needed; true when the rows changed.
    bool refresh();
    const std::vector<Row>& rows() const { return mRows; }

    void setRoot(const LLUUID& id);
    void reveal(const LLUUID& id);
    void toggleFolder(const LLUUID& id);
    // The open folders of the whole tree (kept when the window closes, given back when one opens).
    const std::set<LLUUID>& openFolders() const { return mOpen; }
    void setOpenFolders(const std::set<LLUUID>& open) { mOpen = open; mDirty = true; }
    // Rebuild on the next refresh (the sort order changed).
    void markDirty() { mDirty = true; }
    bool isOpen(const LLUUID& id) const { return filtered() ? mFilterClosed.count(id) == 0 : mOpen.count(id) != 0; }
    void setFilter(const std::string& filter);
    const std::string& filter() const { return mFilter; }
    void setMode(Mode mode);
    Mode mode() const { return mMode; }
    // Opens / wears / rezzes it as the inventory does on a double click.
    static void activate(const LLUUID& id);

private:
    void addFolder(const LLUUID& id, int depth);
    void addFolderRow(const LLUUID& id, int depth);
    // The filtered tree (search / Recent / Worn): `id`'s rows when something under it matches.
    bool addFiltered(const LLUUID& id, const std::string& folded, int depth, std::vector<Row>& out);
    bool filtered() const { return mMode != Mode::All || !mFilter.empty(); }
    U32  sortOrder() const;

    std::vector<Row> mRows;
    std::set<LLUUID> mOpen;
    std::set<LLUUID> mFilterClosed; // a filtered tree opens every folder (as classic's); these were folded
    LLUUID mRoot;
    std::string      mFilter;
    Mode             mMode  = Mode::All;
    bool             mDirty = true;
};
