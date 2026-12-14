// #703 The Inventory window's data model ("inv", SSNewUIWindowDocs::kInventoryRml): what the document binds and the
// one event it sends (window framework stage 2b, design 5.3). RmlUi only, no viewer code: the controller
// (ssnewuiinventory.cpp) fills it from the viewer, the lab (rmluilab_newui.cpp) from a sample, through the same bind(),
// so the document and both stay in step. The frame's variables (title, status, the menu, a question) are the
// framework's; the window's rules are ssnewuiinventoryrules.h.
#pragma once

#include "ssnewuipartsbind.h"
#include "ssnewuiwinparts.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <vector>

namespace ssinv
{
// The tabs, in order (decision 3.1).
inline const char* const kViewNames[] = { "All", "Recent", "Worn" };

// A row slot of the list: an item or a folder, at its depth.
struct Row
{
    std::string label, deco = "none", twist; // a decorator is never empty ("decorator: ;" before a row is filled)
    std::string link, worn_, wornTip;        // "link" / "broken link"; "worn" / "active"; "Worn on Chest"
    bool        noCopy = false, noModify = false, noTransfer = false; // our own item's limits, as icons
    int         indent = 0;
    bool        used = false, selected = false, focused = false, anchor = false, worn = false;
    bool        editing = false; // its name is the inline rename field's now
};

struct View
{
    std::vector<std::string> views; // the tabs' words
    int                      view = 0;
    std::string              filter, status, emptyText = "Loading...";
    std::vector<Row>         rows;   // the row slots (a fixed pool; `used` marks the shown ones)
    SSNewUIScroll            scroll; // binds count, thumbTop, thumbH
    bool                     hasSel = false;     // the more button needs a selection (rule 2.10)
    float                    rowDp = 22.f;       // a row's height (the kit's dense row)
    bool                     renaming = false;   // the inline rename field shows
    int                      renameTop = 0, renameIndent = 0; // its row's slot, the row's indent in dp
};

// The document's one event: inev('name', ...). Its names: setView(view), newWindow(), scroll(wheel), press(slot),
// activate(slot), twist(slot), renameBlur(), more().
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto r = m.RegisterStruct<Row>())
    {
        r.RegisterMember("label", &Row::label);
        r.RegisterMember("deco", &Row::deco);
        r.RegisterMember("twist", &Row::twist);
        r.RegisterMember("indent", &Row::indent);
        r.RegisterMember("used", &Row::used);
        r.RegisterMember("selected", &Row::selected);
        r.RegisterMember("focused", &Row::focused);
        r.RegisterMember("anchor", &Row::anchor);
        r.RegisterMember("worn", &Row::worn);
        r.RegisterMember("link", &Row::link);
        r.RegisterMember("wornWord", &Row::worn_);
        r.RegisterMember("wornTip", &Row::wornTip);
        r.RegisterMember("noCopy", &Row::noCopy);
        r.RegisterMember("noModify", &Row::noModify);
        r.RegisterMember("noTransfer", &Row::noTransfer);
        r.RegisterMember("editing", &Row::editing);
    }
    m.RegisterArray<std::vector<Row>>();
    m.RegisterArray<std::vector<std::string>>();
    bool ok = true;
    ok &= bool(m.Bind("views", &v.views));
    ok &= bool(m.Bind("view", &v.view));
    ok &= bool(m.Bind("filter", &v.filter));
    ok &= bool(m.Bind("rows", &v.rows));
    ok &= bool(m.Bind("count", &v.scroll.count));
    ok &= bool(m.Bind("status", &v.status));
    ok &= bool(m.Bind("emptyText", &v.emptyText));
    ok &= bool(m.Bind("thumbTop", &v.scroll.thumbTop));
    ok &= bool(m.Bind("thumbH", &v.scroll.thumbH));
    ok &= bool(m.Bind("hasSel", &v.hasSel));
    ok &= bool(m.Bind("renaming", &v.renaming));
    ok &= bool(m.Bind("rowDp", &v.rowDp));
    ok &= bool(m.Bind("renameTop", &v.renameTop));
    ok &= bool(m.Bind("renameIndent", &v.renameIndent));
    ok &= ssparts::bindEvent(m, "inev", dispatch);
    return ok;
}
} // namespace ssinv
