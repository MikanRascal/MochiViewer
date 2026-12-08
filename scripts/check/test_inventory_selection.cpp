// Standalone CPU fixture: same selection state machine the inventory window uses.
#include "llinventoryselection.h"
#include <cassert>
#include <iostream>
#include <string>

using Selection = LLInventorySelection<std::string>;
static void expect(const Selection& s, std::initializer_list<std::string> ids)
{
    assert(s.ids() == Selection::Set(ids));
}
int main()
{
    const std::vector<std::string> rows = {"root", "protected", "folder", "alpha", "beta", "gamma", "library"};
    Selection s, second;
    s.select(rows, 3); expect(s, {"alpha"}); assert(s.anchor() == "alpha");
    s.select(rows, 5, true); expect(s, {"alpha", "gamma"}); assert(s.anchor() == "gamma");
    s.select(rows, 5, true); expect(s, {"alpha"}); assert(s.focus() == "gamma");
    s.select(rows, 2, false, true); expect(s, {"folder", "alpha", "beta", "gamma"});
    assert(s.anchor() == "gamma" && s.focus() == "folder");
    s.select(rows, 4, false, true); expect(s, {"beta", "gamma"}); // contraction
    s.select(rows, 1, true, true); expect(s, {"protected", "folder", "alpha", "beta", "gamma"});
    s.select(rows, 3); s.navigate(rows, 4, false, true); expect(s, {"alpha", "beta"});
    s.navigate(rows, 5, true, true); expect(s, {"alpha", "beta", "gamma"});
    s.navigate(rows, 1, true, false); expect(s, {"alpha", "beta", "gamma"});
    assert(s.focus() == "protected" && s.anchor() == "alpha");
    s.selectAll(rows); assert(s.ids().size() == rows.size()); expect(second, {});
    second.select(rows, 6); expect(second, {"library"});
    const std::vector<std::string> reordered = {"library", "gamma", "alpha", "root", "folder", "beta", "protected"};
    s.reconcile(reordered); assert(s.ids().size() == rows.size()); assert(s.focusIndex(reordered) == 6);
    s.select(reordered, 1); s.select(reordered, 4, false, true); expect(s, {"gamma", "alpha", "root", "folder"});
    s.reconcile({"library", "alpha", "beta"}); expect(s, {"alpha"});
    assert(s.anchor() == "alpha" && s.focus() == "alpha");
    s.select({"library", "alpha", "beta"}, 2, false, true); expect(s, {"alpha", "beta"});
    s.reconcile({}); expect(s, {}); assert(s.anchor().empty() && s.focus().empty());
    s.select(rows, -1); s.select(rows, 100); expect(s, {});
    s.select(rows, 4, false, true); expect(s, {"beta"});
    s.selectAll({}); expect(s, {});
    // The fixed render pool can be recycled without changing the UUID set.
    std::vector<std::string> large;
    for (int i = 0; i < 500; ++i) large.push_back("id-" + std::to_string(i));
    s.select(large, 7); s.select(large, 420, false, true);
    assert(s.ids().size() == 414 && s.contains("id-420") && s.anchor() == "id-7");
    s.reconcile(large); assert(s.ids().size() == 414);
    std::cout << "Inventory UUID selection fixtures PASS\n";
}
