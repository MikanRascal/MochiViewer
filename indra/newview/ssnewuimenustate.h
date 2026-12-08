// A classic submenu is parented to the menu holder. Its logical parent is the branch item.
#pragma once

template<class Menu, class Item>
bool ssnewuiMenuItemAvailable(const Item* item)
{
    for (int depth = 0; item && depth < 64; ++depth)
    {
        if (!item->getVisible() || !item->getEnabled()) return false;
        const auto* menu = dynamic_cast<const Menu*>(item->getParent());
        if (!menu) return true;
        item = menu->getParentMenuItem();
        if (!item) return true; // the root menu may be hidden while it is projected
    }
    return false;
}
