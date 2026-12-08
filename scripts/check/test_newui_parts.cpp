// #703 Tests for the window parts' rules (indra/newview/ssnewuiparts.h, decision 26): where a window's context menu
// opens, how many list rows fit, the Esc ladder (rule 2.7) and a window question's keys (the dialog audit's owner
// decisions of 2026-11-30: Enter never destructive, Esc the safe answer, after the 0.5 s guard).
#include "ssnewuiparts.h"

#include <cstdio>
#include <string>
#include <vector>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}
using ssdialog::Button;
int indexOf(const std::vector<Button>& b, const std::string& label)
{
    for (size_t i = 0; i < b.size(); ++i)
        if (b[i].label == label)
            return int(i);
    return -2;
}
} // namespace

int main()
{
    using namespace ssparts;
    float x = 0.f, y = 0.f;
    const float h5 = menuHeight(std::vector<MenuRow>(5));
    placeMenu(300.f, 10.f, kMenuWidthDp, 320.f, 400.f, menuHeight(std::vector<MenuRow>(3)), x, y);
    expect(x == 320.f - 190.f && y == 10.f, "place_menu_right_clamp");
    placeMenu(10.f, 380.f, kMenuWidthDp, 320.f, 400.f, h5, x, y);
    expect(x == 10.f && y == 380.f - h5, "place_menu_flip_up");
    placeMenu(10.f, 50.f, kMenuWidthDp, 320.f, 100.f, menuHeight(std::vector<MenuRow>(20)), x, y);
    expect(y == 0.f, "place_menu_taller_than_body");
    expect(menuHeight(std::vector<MenuRow>(3)) == float(2 * sskit::kMenuInsetDp + 2 + sskit::kRowDp * 3), "menu_height");
    {
        std::vector<MenuRow> r(3);
        r[1].sep = true;
        expect(menuHeight(r) == float(2 * sskit::kMenuInsetDp + 2 + sskit::kRowDp * 3) + kMenuSepDp, "menu_height_counts_separators");
    }

    expect(listRows(0.f, 22.f, 50) == 1, "list_rows_empty_viewport");
    expect(listRows(100.f, 22.f, 50) == 4, "list_rows_partial");
    expect(listRows(1000.f, 22.f, 5) == 5, "list_rows_capped");
    expect(listRows(100.f, 22.f, 0) == 1, "list_rows_no_rows");
    expect(listHeight(4, 22.f) == 88.f, "list_height");

    expect(escStep(true, false, true, true) == Esc::CloseMenu, "esc_ladder_menu_first");
    expect(escStep(false, false, true, true) == Esc::ClearField, "esc_ladder_clear");
    expect(escStep(false, false, true, false) == Esc::LeaveField, "esc_ladder_leave");
    expect(escStep(false, true, true, true) == Esc::Answer, "esc_ladder_dialog");
    expect(escStep(true, true, false, false) == Esc::Answer, "esc_ladder_dialog_over_menu");
    expect(escStep(false, false, false, false) == Esc::LetGo, "esc_ladder_window");
    // stage 2: a window's own popover (Chat's emoji picker, its suggestions) closes after a menu, before a field's text
    expect(escStep(false, false, true, true, true) == Esc::ClosePopover, "esc_ladder_popover_before_field");
    expect(escStep(true, false, true, true, true) == Esc::CloseMenu, "esc_ladder_menu_before_popover");
    expect(escStep(false, true, true, true, true) == Esc::Answer, "esc_ladder_dialog_before_popover");

    {
        std::vector<Button> b = { { "dont", "Don't Save" }, { "cancel", "Cancel", false, true }, { "save", "Save", true } };
        const ssdialog::Plan p = ssdialog::plan(b, false);
        expect(dialogKey(p, true, 0.2) == -1, "dialog_key_guard");
        expect(dialogKey(p, true, 0.6) == indexOf(b, "Save"), "dialog_key_enter");
        expect(dialogKey(p, false, 0.0) == indexOf(b, "Cancel"), "dialog_key_esc_no_guard");
    }
    {
        std::vector<Button> b = { { "delete", "Delete", true, false, true }, { "cancel", "Cancel", false, true } };
        const ssdialog::Plan p = ssdialog::plan(b, false);
        expect(dialogKey(p, true, 1.0) == -1, "dialog_key_destructive");
        expect(dialogKey(p, false, 1.0) == indexOf(b, "Cancel"), "dialog_key_destructive_esc");
    }

    // a window's questions (SSNewUIWindow::ask): one at a time, each answered exactly once; the window closing answers
    // every one still waiting with its safe answer (Review Focus 1), and an answer may ask again
    {
        std::vector<std::pair<int, int>> got; // (question, answer)
        auto q = [&got](int id) {
            Question x;
            x.title   = "Q" + std::to_string(id);
            x.buttons = { { "dont", "Don't Save" }, { "cancel", "Cancel", false, true }, { "save", "Save", true } };
            x.answer  = [&got, id](int i) { got.push_back({ id, i }); };
            return x;
        };
        QuestionQueue queue;
        expect(queue.empty() && !queue.answer(0), "queue_empty_answers_nothing");
        queue.push(q(1));
        queue.push(q(2));
        expect(!queue.empty() && queue.front().title == "Q1" && queue.plan().esc == 1, "queue_front_and_plan");
        expect(queue.answer(2) && got.size() == 1 && got[0] == std::make_pair(1, 2), "queue_answer_front_once");
        expect(queue.front().title == "Q2", "queue_next_shows");
        expect(!queue.answer(7) && got.size() == 1, "queue_answer_out_of_range_ignored");
        queue.push(q(3));
        queue.closeAll();
        expect(queue.empty() && got.size() == 3 && got[1] == std::make_pair(2, 1) && got[2] == std::make_pair(3, 1),
               "dialog_close_answers_cancel");
        queue.closeAll();
        expect(got.size() == 3, "dialog_close_twice_answers_nothing_more");
        // an answer that asks again: the new question waits behind nothing, and the old one is not answered twice
        QuestionQueue again;
        Question first = q(4);
        first.answer   = [&again, &got, &q](int i) { got.push_back({ 4, i }); again.push(q(5)); };
        again.push(std::move(first));
        expect(again.answer(1) && !again.empty() && again.front().title == "Q5" && got.back() == std::make_pair(4, 1),
               "queue_answer_may_ask_again");
    }

    // what the card shows: the answers as ssdialog::plan lays them out (the filled one last), each with its index
    {
        QuestionQueue queue;
        QuestionView  v;
        viewOf(queue, v);
        expect(!v.on && v.buttons.empty(), "view_empty");
        Question x;
        x.title   = "Save changes to Wave?";
        x.message = "Your changes are lost if you close the window without saving.";
        x.buttons = { { "save", "Save", true }, { "dont", "Don't Save" }, { "cancel", "Cancel", false, true } };
        queue.push(x);
        viewOf(queue, v);
        expect(v.on && v.title == x.title && v.message == x.message && v.buttons.size() == 3, "view_shows_front");
        expect(v.buttons.back().label == "Save" && v.buttons.back().primary && v.buttons.back().index == 0, "view_primary_last");
        int primaries = 0;
        for (const DlgButton& b : v.buttons)
            primaries += b.primary;
        expect(primaries == 1, "view_one_primary");
        Question d;
        d.buttons = { { "delete", "Delete", true, false, true }, { "cancel", "Cancel", false, true } };
        QuestionQueue dq;
        dq.push(d);
        viewOf(dq, v);
        bool badShown = false, anyPrimary = false;
        for (const DlgButton& b : v.buttons)
        {
            badShown |= b.label == "Delete" && b.bad;
            anyPrimary |= b.primary;
        }
        expect(badShown && !anyPrimary, "view_destructive_plain_bad");
    }
    // the card goes into a window's document as the model element's first child
    {
        std::string rml = "<rml><body><div data-model=\"gesture2\" class=\"wframe\"><whead/></div></body></rml>";
        expect(withWindowParts(rml, "gesture2") &&
                   rml == "<rml><body><div data-model=\"gesture2\" class=\"wframe\"><wdlg/><wmenu/><whead/></div></body></rml>",
               "parts_first_in_model");
        std::string none = "<rml><body><div class=\"x\"></div></body></rml>";
        expect(!withWindowParts(none, "gesture") && none.find("wdlg") == std::string::npos, "parts_no_model_element");
        std::string other = "<rml><body><div data-model=\"gesture\"></div></body></rml>";
        expect(!withWindowParts(other, "gesture2"), "parts_model_name_exact");
    }

    // a window's context menu: placed inside the window (placeMenu), its rows as given, the first row that can be
    // picked hot for the keys; Up / Down skip separators-only and greyed rows and stop at the ends
    {
        auto row = [](const char* label, const char* keys, bool sep, bool off, bool bad)
        {
            MenuRow r;
            r.label = label;
            r.keys  = keys;
            r.sep   = sep;
            r.off   = off;
            r.bad   = bad;
            return r;
        };
        std::vector<MenuRow> rows = { row("Profile", "", false, false, false), row("Message", "Enter", false, false, false),
                                      row("Offer teleport", "", false, true, false), row("Remove friend", "", true, false, true) };
        MenuView v;
        menuViewOf(rows, 300.f, 380.f, 340.f, 400.f, v);
        float x = 0.f, y = 0.f;
        placeMenu(300.f, 380.f, kMenuWidthDp, 340.f, 400.f, menuHeight(rows), x, y);
        expect(v.on && v.levels.size() == 1 && v.levels[0].x == x && v.levels[0].y == y && v.levels[0].rows.size() == 4, "menu_view_placed");
        const MenuLevel& l = v.levels[0];
        expect(l.rows[3].bad && l.rows[3].sep && l.rows[1].keys == "Enter" && l.rows[2].off, "menu_view_rows");
        expect(l.hot == -1, "menu_no_row_hot_until_keys"); // (opened by the pointer: nothing looks keyboard-focused)
        expect(menuStep(v, 1) == 0, "menu_down_first_row");
        expect(menuStep(v, 1) == 1 && menuStep(v, 1) == 3 && menuStep(v, 1) == 3, "menu_down_skips_off_stops_at_end");
        expect(menuStep(v, -1) == 1 && menuStep(v, -1) == 0 && menuStep(v, -1) == 0, "menu_up_stops_at_start");
        std::vector<MenuRow> greyed = { row("A", "", false, true, false) };
        menuViewOf(greyed, 0.f, 0.f, 340.f, 400.f, v);
        expect(v.levels[0].hot == -1 && menuStep(v, 1) == -1 && menuStep(v, -1) == -1, "menu_nothing_to_pick");
        menuViewOf({}, 0.f, 0.f, 340.f, 400.f, v);
        expect(!v.on && v.levels.empty(), "menu_empty_does_not_open");
        // flipped up near the bottom, it stops under the header (the body starts `top` dp down), never over it
        menuViewOf(rows, 100.f, 120.f, 340.f, 150.f, v, 32.f); // (above the press would pass the header)
        expect(v.levels[0].y == 32.f, "menu_stays_below_header");
        menuViewOf(rows, 100.f, 100.f, 340.f, 400.f, v, 32.f);
        expect(v.levels[0].y == 100.f, "menu_below_press_unchanged");

        // stage 2: a menu's own width, a height capped to the body, opened by the keys
        menuViewOf(rows, 250.f, 10.f, 300.f, 400.f, v, 0.f, 280.f);
        expect(v.levels[0].x == 20.f && v.levels[0].w == 280.f, "menu_width_given");
        std::vector<MenuRow> many(30, row("Row", "", false, false, false));
        menuViewOf(many, 10.f, 50.f, 340.f, 300.f, v, 32.f);
        expect(v.levels[0].h == menuCap(300.f - 32.f) && v.levels[0].y >= 32.f && v.levels[0].y + v.levels[0].h <= 300.f,
               "menu_capped_to_body");
        menuViewOf(greyed, 0.f, 0.f, 340.f, 400.f, v, 0.f, kMenuWidthDp, true);
        expect(v.levels[0].hot == -1, "menu_keys_nothing_pickable");
        menuViewOf(rows, 0.f, 0.f, 340.f, 400.f, v, 0.f, kMenuWidthDp, true);
        expect(v.levels[0].hot == 0, "menu_keys_open_hot_first");
        std::vector<MenuRow> offFirst = { row("A", "", false, true, false), row("B", "", false, false, false) };
        menuViewOf(offFirst, 0.f, 0.f, 340.f, 400.f, v, 0.f, kMenuWidthDp, true);
        expect(v.levels[0].hot == 1, "menu_keys_open_hot_first_pickable");
    }

    // stage 2: submenus (a branch row opens its rows beside it), Inventory's and Chat's classic menus
    {
        auto leaf = [](const char* label) { MenuRow r; r.label = label; return r; };
        MenuRow branch = leaf("New clothes");
        branch.sub = { leaf("Shirt"), leaf("Pants"), leaf("Shoes") };
        std::vector<MenuRow> rows = { leaf("Open"), branch, leaf("Rename") };
        MenuView v;
        menuViewOf(rows, 10.f, 40.f, 420.f, 400.f, v, 32.f);
        expect(v.levels[0].rows[1].branch && !v.levels[0].rows[0].branch, "sub_marks_branch");
        menuStep(v, 1);
        expect(!menuOpenSub(v, 420.f, 400.f, 32.f), "sub_not_on_a_leaf");
        menuStep(v, 1);
        expect(menuOpenSub(v, 420.f, 400.f, 32.f) && v.levels.size() == 2 && v.levels[0].open == 1, "sub_opens");
        const MenuLevel& p = v.levels[0];
        const MenuLevel& c = v.levels[1];
        expect(c.x == p.x + p.w - float(sskit::kMenuInsetDp) && c.y == p.y + rowTop(p, 1) - float(sskit::kMenuInsetDp + 1),
               "sub_opens_right");
        expect(c.hot == 0, "sub_by_keys_hot_first");
        expect(menuStep(v, 1) == 1 && v.levels[1].hot == 1 && v.levels[0].hot == 1, "step_moves_deepest_level");
        expect(escStep(true, false, false, false) == Esc::CloseMenu && menuCloseSub(v) && v.levels.size() == 1 && v.levels[0].open == -1,
               "close_sub_backs_one_level");
        expect(!menuCloseSub(v) && v.levels.size() == 1, "close_sub_none_left");

        // near the right edge: to the left of its parent
        menuViewOf(rows, 200.f, 40.f, 420.f, 400.f, v, 32.f);
        menuHover(v, 0, 1, 420.f, 400.f, 32.f);
        expect(v.levels.size() == 2 && v.levels[1].x == 200.f - 190.f + 6.f, "sub_flips_left");
        expect(v.levels[1].hot == -1, "sub_by_pointer_no_hot");
        menuHover(v, 0, 0, 420.f, 400.f, 32.f);
        expect(v.levels.size() == 1 && v.levels[0].hot == 0 && v.levels[0].open == -1, "hover_leaf_closes_deeper");

        // a branch on the last row of a tall menu: the submenu stays in the body
        std::vector<MenuRow> tall(10, leaf("Row"));
        tall.push_back(branch);
        menuViewOf(tall, 10.f, 32.f, 380.f, 400.f, v, 32.f);
        menuHover(v, 0, 10, 380.f, 400.f, 32.f);
        expect(v.levels.size() == 2 && v.levels[1].y + v.levels[1].h <= 400.f && v.levels[1].y >= 32.f, "sub_stays_in_body");

        // a window narrower than the menu and its submenu side by side (Inventory at 380 dp): the menu moves left so
        // the submenu opens beside it, neither covering the other
        menuViewOf(rows, 160.f, 40.f, 380.f, 400.f, v, 32.f);
        menuHover(v, 0, 1, 380.f, 400.f, 32.f);
        expect(v.levels.size() == 2 && v.levels[0].x == 380.f - 2.f * 190.f + 6.f && v.levels[1].x == v.levels[0].x + 190.f - 6.f &&
                   v.levels[1].x + v.levels[1].w <= 380.f,
               "sub_narrow_window_moves_parent");

        // a menu's room is the screen, not its window (the owner, 2026-11-30): a 380 x 400 dp window at 100, 50 on a
        // 1600 x 950 dp screen, in the window's own coordinates
        const MenuBounds screen{ -100.f, -50.f, 1500.f, 900.f };
        menuViewOf(rows, 300.f, 380.f, screen, v);
        expect(v.levels[0].x == 300.f && v.levels[0].y == 380.f, "menu_spills_past_window");
        menuViewOf(rows, 1450.f, 880.f, screen, v);
        expect(v.levels[0].x == 1500.f - 190.f && v.levels[0].y == 880.f - menuHeight(rows), "menu_kept_on_screen");
        std::vector<MenuRow> many(60, leaf("Row"));
        menuViewOf(many, 10.f, 10.f, screen, v);
        expect(v.levels[0].h == menuCap(950.f) && v.levels[0].y + v.levels[0].h <= 900.f && v.levels[0].y >= -50.f, "menu_capped_to_screen");
        menuViewOf(rows, 300.f, 40.f, screen, v);
        menuHover(v, 0, 1);
        expect(v.levels.size() == 2 && v.levels[1].x == 300.f + 190.f - 6.f && v.levels[0].x == 300.f, "sub_opens_past_window");
        menuViewOf(rows, 1300.f, 40.f, screen, v);
        expect(menuStep(v, 1) == 0 && menuStep(v, 1) == 1 && menuOpenSub(v) && v.levels[1].x == 1300.f - 190.f + 6.f,
               "sub_flips_at_screen_edge");

        // final review I2: Enter picks only a row the keys chose; one the pointer rests on is not picked by Enter
        menuViewOf(rows, 10.f, 40.f, screen, v);
        menuHover(v, 0, 0);
        expect(v.levels[0].hot == 0 && keyedHot(v) == -1, "enter_ignores_pointer_hot");
        expect(menuStep(v, 1) >= 0 && keyedHot(v) == v.levels[0].hot, "enter_takes_keys_hot");
        menuViewOf(rows, 10.f, 40.f, screen, v, kMenuWidthDp, true);
        expect(keyedHot(v) == 0, "enter_takes_keyboard_opened_first_row");
        menuStep(v, 1);
        menuOpenSub(v);
        expect(keyedHot(v) == v.levels[1].hot && v.levels[1].hot == 0, "enter_takes_keys_opened_sub_row");
        menuHover(v, 1, 2);
        expect(keyedHot(v) == -1, "enter_ignores_pointer_in_sub");

        // deferred M4: a menu's room is the windows' screen less the bars kept clear (a left pin bar, the bottom bar),
        // 4 dp in, in the window's own coordinates (a window at 100, 50)
        {
            sswin::Screen sc;
            sc.left = 0.f; sc.top = 40.f; sc.right = 1600.f; sc.bottom = 1000.f;
            std::vector<sswin::Clear> clear = { { { 0.f, 300.f, 48.f, 200.f }, sswin::Side::Left },
                                                { { 0.f, 950.f, 1600.f, 50.f }, sswin::Side::Bottom },
                                                { { 1560.f, 200.f, 40.f, 300.f }, sswin::Side::Right } };
            const MenuBounds r = roomOn(sc, clear, 100.f, 50.f);
            expect(r.left == 48.f + 4.f - 100.f && r.top == 40.f + 4.f - 50.f && r.right == 1560.f - 4.f - 100.f && r.bottom == 950.f - 4.f - 50.f,
                   "room_keeps_clear_of_bars");
        }
        // deferred M3: a submenu from a scrolled level opens level with its branch row as it shows
        {
            std::vector<MenuRow> tallRows(20, leaf("Row"));
            tallRows[12] = branch;
            menuViewOf(tallRows, 10.f, 10.f, MenuBounds{ 0.f, 0.f, 800.f, 300.f }, v);
            v.levels[0].scroll = 200.f;
            menuHover(v, 0, 12);
            expect(v.levels.size() == 2 && v.levels[1].y == v.levels[0].y + rowTop(v.levels[0], 12) - 200.f - 7.f, "sub_follows_parent_scroll");
        }

        closeMenuView(v);
        expect(!v.on && v.levels.empty(), "close_menu_drops_levels");
    }

    // a list whose lines are not all one height (a section line 28 dp, a row 22): one measure for every window
    {
        struct L
        {
            bool sec;
        };
        const std::vector<L> ls = { { true }, { false }, { false }, { true }, { false } }; // 28 22 22 28 22
        auto h = [](const L& l) { return l.sec ? 28.f : 22.f; };
        expect(fitFrom(ls, 0, 72.f, h) == 3 && fitFrom(ls, 0, 71.f, h) == 2, "fit_mixed_whole_lines");
        expect(fitFrom(ls, 0, 10.f, h) == 1, "fit_at_least_one");
        expect(fitFrom(ls, 4, 500.f, h) == 1 && fitFrom(ls, 9, 500.f, h) == 0, "fit_from_the_end");
        expect(lastFirst(ls, 50.f, h) == 3 && lastFirst(ls, 1000.f, h) == 0, "last_first_mixed");
        expect(revealFirst(ls, 0, 4, 72.f, h) == 2 && revealFirst(ls, 3, 1, 72.f, h) == 1, "reveal_first_mixed");
    }

    // the question's answers by keyboard (final review M8): Tab / arrows move a ring over them, wrapping; none at first
    {
        QuestionQueue queue;
        Question      x;
        x.buttons = { { "dont", "Don't Save" }, { "cancel", "Cancel", false, true }, { "save", "Save", true } };
        queue.push(x);
        QuestionView v;
        viewOf(queue, v);
        expect(v.hot == -1, "answer_ring_none_at_first");
        expect(answerStep(v, 1) == v.buttons[0].index, "answer_ring_first");
        expect(answerStep(v, 1) == v.buttons[1].index && answerStep(v, 1) == v.buttons[2].index, "answer_ring_next");
        expect(answerStep(v, 1) == v.buttons[0].index, "answer_ring_wraps");
        expect(answerStep(v, -1) == v.buttons[2].index, "answer_ring_back_wraps");
        viewOf(queue, v);
        expect(v.hot == -1 && answerStep(v, -1) == v.buttons[2].index, "answer_ring_back_from_none_last");
        QuestionView none;
        expect(answerStep(none, 1) == -1, "answer_ring_no_question");
    }

    // A menu level reserves the tick's room on every row when any row can carry a tick, so the labels line up (the
    // owner, 2026-12-01: a lone Block/Unblock sat indented in Chat's rail menu).
    {
        std::vector<MenuRow> plain(3), mixed(3);
        mixed[2].check = true;
        expect(!levelOf(plain, 0, kMenuWidthDp, 400.f).checks, "menu_level_no_ticks");
        expect(levelOf(mixed, 0, kMenuWidthDp, 400.f).checks, "menu_level_one_tick_reserves_all");
        std::vector<MenuRow> parent(1);
        parent[0].sub = mixed;
        expect(!levelOf(parent, 0, kMenuWidthDp, 400.f).checks, "menu_level_ticks_per_level");
    }
    // A classic menu's entry that destroys is in the bad colour, as the viewer's own menus have it (decision 7).
    {
        for (const char* n : { "block_unblock", "Block Unblock", "block", "remove_friend", "Remove Friend", "remove_friends" })
            expect(classicDestroys(n), std::string("classic_destroys_") + n);
        for (const char* n : { "unblock", "Report", "pay", "block_object_sounds", "" })
            expect(!classicDestroys(n), std::string("classic_keeps_") + n);
    }

    // A classic tick item that names both its states is an action, not an option (the design owner, 2026-12-01): it shows
    // the one it does now, without a tick; a real option keeps its tick.
    {
        MenuRow r;
        r.label = "Block/Unblock";
        r.check = true;
        expect(asAction(r) && r.label == "Block" && !r.check, "toggle_action_off_says_block");
        r.label = "Block/Unblock";
        r.check = r.on = true;
        expect(asAction(r) && r.label == "Unblock" && !r.check && !r.on, "toggle_action_on_says_unblock");
        r.label = "Show the status bar";
        r.check = true;
        expect(!asAction(r) && r.check && r.label == "Show the status bar", "option_keeps_tick");
        r.label = "Block/Unblock";
        r.check = false;
        expect(!asAction(r) && r.label == "Block/Unblock", "plain_row_unchanged");
        r.label = "Sit / Stand";
        r.check = true;
        r.on    = false;
        expect(asAction(r) && r.label == "Sit", "toggle_action_trims");
    }

    if (gFailures)
        std::printf("%d failure(s)\n", gFailures);
    return gFailures ? 1 : 0;
}
