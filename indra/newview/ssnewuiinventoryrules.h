// #703 The native Inventory panel's pure rules (decision 3.1, board 6), std-only so a host test
// covers them (scripts/check/test_newui_inventory.cpp): the actions a selection is offered in the
// row's menu (the panel's face has no buttons, so the menu holds every one), Delete only for what
// may be removed, the word on a worn row, the line-set icon for each classic inventory icon; the item
// menu built from the classic menu: which entries show or grey, and where they go; the inline rename's commit.
#pragma once

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace ssinv
{
// What the selection can do (filled from the inventory model by the controller).
struct Sel
{
    bool sel = false, folder = false, wearable = false, worn = false, removable = false, library = false;
};

struct Entry
{
    const char* label;
    const char* id;
    bool        on;
};

// Delete runs only for a selection that is removable: the library, RLVa's folder locks and worn
// links are not (the Delete key goes through the same check).
inline bool deleteAllowed(const Sel& s) { return s.sel && s.removable; }

// The row menu. With nothing under the pointer, New window alone (it must stay reachable).
inline std::vector<Entry> menu(const Sel& s, bool folderOpen)
{
    std::vector<Entry> m;
    if (s.sel && s.folder)
    {
        m.push_back({ folderOpen ? "Close folder" : "Open folder", "toggle", true });
        m.push_back({ "Replace outfit", "replace", true });
        m.push_back({ "Add to outfit", "add", true });
        m.push_back({ "Take off items", "takeoff", s.worn });
        m.push_back({ "New folder", "newfolder", !s.library });
    }
    else if (s.sel)
    {
        m.push_back({ "Open", "open", true });
        if (s.wearable)
        {
            m.push_back({ "Wear", "replace", !s.worn });
            m.push_back({ "Add", "add", !s.worn });
            m.push_back({ s.worn ? "Take off / Detach" : "Take off", "takeoff", s.worn });
        }
        m.push_back({ "Properties", "properties", true });
    }
    m.push_back({ "New window", "newwindow", true });
    if (s.sel)
        m.push_back({ "Delete", "delete", deleteAllowed(s) });
    return m;
}

// A worn item ends its row with this word, muted, in every view.
inline const char* wornWord() { return "worn"; }

// The row's text: the flat views (Recent, Worn, a search) name the folder an item is in.
inline std::string rowLabel(const std::string& name, const std::string& where, bool flat)
{
    return flat && !where.empty() ? name + "  -  " + where : name;
}

// The line set's icon for a classic inventory icon name (llinventoryicon.cpp, folder types).
inline const char* iconName(const std::string& classic)
{
    auto has = [&](const char* s) { return classic.find(s) != std::string::npos; };
    if (classic.empty())
        return "NewUI_File_Icon";
    if (has("Folder") || has("Lost") || has("Sys") || has("Trash"))
        return "NewUI_Folder_Icon";
    for (const char* w : { "Clothing", "Shirt", "Pants", "Shoe", "Socks", "Jacket", "Gloves", "Undershirt", "Underpants", "Skirt", "Alpha",
                           "Tattoo", "Universal", "Physics", "Skin", "Hair", "Eye", "BodyShape" })
        if (has(w))
            return "NewUI_Appearance_Icon";
    if (has("Animation"))
        return "NewUI_Animation_Icon";
    if (has("Gesture"))
        return "NewUI_Gestures_Icon";
    if (has("Landmark"))
        return "NewUI_Landmarks_Icon";
    if (has("CallingCard"))
        return "NewUI_Person_Icon";
    if (has("Script"))
        return "NewUI_Scripts_Icon";
    if (has("Object") || has("Mesh") || has("Link"))
        return "NewUI_Object_Icon";
    return "NewUI_File_Icon";
}

// ---- the item menu (the classic inventory menu for the selection, re-ordered) ----
// Which entries apply is the classic rules' own answer: each selected item's bridge lists the entries its
// type offers (llinventorybridge.cpp buildContextMenu: `items`) and greys the ones it cannot run now
// (`disabled_items`); classic merges a multi-selection as: shown when any selected type lists it, greyed
// unless every one does (Wear, Add and Detach stay runnable from the ones that list them). After that a
// selection-wide check (the whole selection can be worn: LLFolderViewGroupedItemBridge) greys Wear, Add,
// Attach To and Attach To HUD, and in classic also shows them: a script got four greyed rows that never
// apply to it. Here that check may grey an entry, never bring one back.
enum class Show
{
    Hidden, // no selected type's rules list it
    Greyed, // it applies, but cannot run now (nothing copied to paste, no-modify, a full attachment set)
    Shown
};
// `listed`: shown once every selected type's rules ran (before the selection-wide check);
// `enabled`: runnable after every rule, that check included.
inline Show entryShow(bool listed, bool enabled) { return !listed ? Show::Hidden : enabled ? Show::Shown : Show::Greyed; }

// The menu's order (rule 8.4: by likelihood, harm last) by the classic entries' names (menu_inventory.xml):
// what the selection is for, then Properties (its permissions are set often: never under More), a line,
// editing, a line, More (every other shown entry, in the classic order), a line, what destroys.
inline const std::vector<std::string>& likelyEntries()
{
    static const std::vector<std::string> names = {
        "Wearable And Object Wear", "Wearable Add", "Attach To", "Attach To HUD", "Take Off", "Detach From Yourself", "Wearable Edit",
        "Replace Outfit", "Add To Outfit", "Remove From Outfit",
        "Open", "Open Original", "Sound Open", "Animation Open", "Landmark Open", "About Landmark", "show_on_map", "Animation Play",
        "Animation Audition", "Sound Play", "PlayGesture", "Activate", "Deactivate", "Settings Apply Local", "Settings Apply Parcel",
        "Send Instant Message", "Offer Teleport...", "Request Teleport...", "Conference Chat",
        "Restore Item", "Find Original", "Show in Main Panel", "open_in_new_window", "Properties" };
    return names;
}
inline const std::vector<std::string>& editEntries()
{
    static const std::vector<std::string> names = { "Rename", "Cut", "Copy", "Paste", "Paste As Link", "New Folder", "create_new" };
    return names;
}
inline const std::vector<std::string>& destroyEntries()
{
    static const std::vector<std::string> names = { "Delete", "Purge Item", "Empty Trash", "Empty Lost And Found" };
    return names;
}

// A row of the item menu: a classic entry by name, or the More branch (`isMore`, its entries in `more`).
struct MenuSlot
{
    std::string              name;
    bool                     isMore = false, lineAbove = false, bad = false;
    std::vector<std::string> more;
};
// `shown`: the classic menu's top-level entries left showing (by entryShow), in its order, separators left
// out. A line goes only between groups that have rows (never first, never two together); no empty More.
inline std::vector<MenuSlot> itemMenu(const std::vector<std::string>& shown)
{
    auto has = [&shown](const std::string& name) { return std::find(shown.begin(), shown.end(), name) != shown.end(); };
    std::vector<MenuSlot> rows;
    std::vector<std::string> placed;
    auto group = [&](const std::vector<std::string>& names, bool bad)
    {
        bool first = true;
        for (const std::string& name : names)
            if (has(name) && std::find(placed.begin(), placed.end(), name) == placed.end())
            {
                MenuSlot row;
                row.name      = name;
                row.bad       = bad;
                row.lineAbove = first && !rows.empty();
                first         = false;
                placed.push_back(name);
                rows.push_back(std::move(row));
            }
    };
    group(likelyEntries(), false);
    group(editEntries(), false);
    const auto& destroy = destroyEntries();
    MenuSlot more;
    more.isMore    = true;
    more.name      = "More";
    more.lineAbove = !rows.empty();
    for (const std::string& name : shown)
        if (std::find(placed.begin(), placed.end(), name) == placed.end() && std::find(destroy.begin(), destroy.end(), name) == destroy.end() &&
            std::find(more.more.begin(), more.more.end(), name) == more.more.end())
            more.more.push_back(name);
    if (!more.more.empty())
        rows.push_back(std::move(more));
    group(destroy, true);
    return rows;
}

// ---- the inline rename ----
// What a commit renames the item to: the typed name without the spaces around it (as the classic rename
// dialog trims); "" when that is empty or the name it had (nothing to rename). The classic bridge still
// checks the rest (no-modify, length, characters).
inline std::string renamedTo(const std::string& from, const std::string& typed)
{
    const char* space = " \t\r\n\v\f";
    const size_t first = typed.find_first_not_of(space);
    if (first == std::string::npos)
        return std::string();
    const std::string name = typed.substr(first, typed.find_last_not_of(space) - first + 1);
    return name == from ? std::string() : name;
}
} // namespace ssinv
