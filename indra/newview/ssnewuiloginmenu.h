// #703 The login card's Menu: the login menu bar's items (menu_login.xml, gLoginMenuBarView) as the card's kit menu
// shows them, and a pick that runs the item's own handler. The card's Bridge (menu / menuPick) uses these.
#pragma once

#include "ssnewuilogincard.h"

#include <vector>

namespace SSNewUILoginMenu
{
// The Menu's rows in the card's order (sslogin::menuTop; Help and Develop as branches with their rows). Remembers the
// items for pick().
std::vector<SSNewUILoginCard::MenuItem> items();
// Runs the row `id` (MenuItem::id) of the last items() (its own onCommit), if it still exists and is available.
void pick(int id);
}
