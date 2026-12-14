// #703 The login card's Menu (ssnewuiloginmenu.h): the login menu bar's items in the card's order (sslogin::menuTop:
// Preferences, Grids, Fullscreen | Help > | set up, report, updates, about | Exit, and Develop > while Ctrl+Alt+D has
// the debug menu shown). A pick commits the classic item, so every row runs the same handler as the classic login menu.
#include "llviewerprecompiledheaders.h"
#include "ssnewuiloginmenu.h"

#include "llkeyboard.h"
#include "llmenugl.h"
#include "ssnewuilogin.h"
#include "ssnewuimenustate.h"
#include "lltrans.h"
#include "llviewermenu.h"

#include <map>

namespace
{
using Item = SSNewUILoginCard::MenuItem;

std::vector<LLHandle<LLView>> sItems; // by MenuItem::id

std::string cleanLabel(std::string label)
{
    while (!label.empty() && (label.back() == '.' || label.back() == ' '))
        label.pop_back();
    return label;
}

// Every item of the login menus by its XUI name (menus nested in branches too).
void collect(LLMenuGL* menu, std::map<std::string, LLMenuItemGL*>& out, int depth)
{
    if (!menu || depth > 4)
        return;
    for (U32 i = 0, n = menu->getItemCount(); i < n; ++i)
        if (LLMenuItemGL* item = menu->getItem(S32(i)))
        {
            out.emplace(item->getName(), item);
            if (auto* branch = dynamic_cast<LLMenuItemBranchGL*>(item))
                collect(branch->getBranch(), out, depth + 1);
        }
}

// The item as a row (its label, keys, check and availability from its own callbacks); false when it is hidden.
bool row(LLMenuItemGL* item, Item& out)
{
    if (!item)
        return false;
    if (auto* call = dynamic_cast<LLMenuItemCallGL*>(item))
        call->buildDrawLabel(); // its visibility and enabled state from its own callbacks
    if (!item->getVisible() || !dynamic_cast<LLMenuItemCallGL*>(item))
        return false;
    out.label   = cleanLabel(item->getLabel());
    out.keys    = item->getAcceleratorKey() != KEY_NONE ? LLKeyboard::stringFromAccelerator(item->getAcceleratorMask(), item->getAcceleratorKey())
                                                        : std::string();
    out.enabled = ssnewuiMenuItemAvailable<LLMenuGL>(item);
    out.checked = dynamic_cast<LLMenuItemCheckGL*>(item) && item->getValue().asBoolean();
    out.id      = int(sItems.size());
    sItems.push_back(item->getHandle());
    return true;
}

void sep(std::vector<Item>& rows)
{
    if (rows.empty() || rows.back().sep)
        return;
    Item m;
    m.sep = true;
    rows.push_back(m);
}

void trim(std::vector<Item>& rows)
{
    while (!rows.empty() && rows.back().sep)
        rows.pop_back();
}

// A classic menu's visible items as rows; its submenus as a heading and their rows (one level of submenu in the card).
void addMenu(std::vector<Item>& rows, LLMenuGL* menu, int depth)
{
    if (!menu || depth > 4)
        return;
    for (U32 i = 0, n = menu->getItemCount(); i < n; ++i)
    {
        LLMenuItemGL* item = menu->getItem(S32(i));
        if (!item || !item->getVisible())
            continue;
        if (dynamic_cast<LLMenuItemSeparatorGL*>(item))
        {
            sep(rows);
            continue;
        }
        if (auto* branch = dynamic_cast<LLMenuItemBranchGL*>(item))
        {
            sep(rows);
            Item h;
            h.head  = true;
            h.label = cleanLabel(item->getLabel());
            rows.push_back(h);
            addMenu(rows, branch->getBranch(), depth + 1);
            sep(rows);
            continue;
        }
        Item m;
        if (row(item, m))
            rows.push_back(m);
    }
}
} // namespace

std::vector<SSNewUILoginCard::MenuItem> SSNewUILoginMenu::items()
{
    std::vector<Item> out;
    sItems.clear();
    if (!gLoginMenuBarView)
        return out;
    std::map<std::string, LLMenuItemGL*> byName;
    collect(gLoginMenuBarView, byName, 0);
    auto named = [&](const std::string& name) -> LLMenuItemGL*
    {
        auto it = byName.find(name);
        return it == byName.end() ? nullptr : it->second;
    };
    for (const sslogin::MenuSlot& slot : sslogin::menuTop())
    {
        if (slot.kind == sslogin::MenuSlot::Sep)
        {
            sep(out);
            continue;
        }
        if (slot.kind == sslogin::MenuSlot::Item)
        {
            Item m;
            if (row(named(slot.name), m))
            {
                if (std::string(slot.name) == "Grid Manager")
                    m.step = "grids"; // (the card's grid step, L6)
                out.push_back(m);
            }
            continue;
        }
        Item b;
        b.branch = true;
        if (slot.kind == sslogin::MenuSlot::Help)
        {
            LLMenuItemGL* help = named("Help");
            b.label            = help ? cleanLabel(help->getLabel()) : std::string("Help");
            for (const std::string& name : sslogin::menuHelp())
            {
                Item m;
                if (name == "-")
                    sep(b.sub);
                else if (row(named(name), m))
                    b.sub.push_back(m);
            }
        }
        else // Develop: the classic debug menu, while Ctrl+Alt+D shows it
        {
            auto* debug = dynamic_cast<LLMenuItemBranchGL*>(named(slot.name));
            if (!debug || !sslogin::developShown(debug->getVisible()))
                continue;
            b.label = LLTrans::getString("NewUILoginDevelop");
            addMenu(b.sub, debug->getBranch(), 0);
        }
        trim(b.sub);
        if (!b.sub.empty())
        {
            if (slot.kind == sslogin::MenuSlot::Develop)
                sep(out);
            out.push_back(b);
        }
    }
    trim(out);
    return out;
}

void SSNewUILoginMenu::pick(int id)
{
    if (id < 0 || id >= int(sItems.size()))
        return;
    auto* item = dynamic_cast<LLMenuItemGL*>(sItems[size_t(id)].get());
    if (!item)
        return;
    if (auto* call = dynamic_cast<LLMenuItemCallGL*>(item))
        call->buildDrawLabel();
    if (ssnewuiMenuItemAvailable<LLMenuGL>(item))
        item->onCommit();
}
