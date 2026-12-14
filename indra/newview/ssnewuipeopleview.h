// #703 The People window's data model ("people", SSNewUIWindowDocs::kPeopleRml): what the document binds and the one
// event it sends (window framework stage 2b, design 5.3). RmlUi only, no viewer code: the controller
// (ssnewuipeople.cpp) fills it from the viewer, the lab (rmluilab_newui.cpp) from a sample, through the same bind(), so
// the document and both stay in step. The frame's variables (title, status, the menu, a question) are the framework's.
#pragma once

#include "ssnewuipartsbind.h"
#include "ssnewuiwinparts.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <vector>

namespace sspeople
{
// A row slot of the list: a person, a group, an object, or a range's line.
struct Row
{
    std::string name, sub, statusTip, id, initial;
    std::string avatar = "none", pictureSource; // (pictureSource: the controller's, not bound)
    bool        pictureReady = false, person = true;
    bool        friendFlag = false; // the friend colour; the icon too when SLFriendIcon is on (rule 6.5), in lists only
    bool        online = false, used = false, selected = false, group = false, offline = false;
    float       top    = 0.f;    // dp from the list's top
    bool        header = false;  // a range's line ("Within chat range", its count in `sub`)
    bool        showDot = false; // presence on the picture's corner (Friends, Recent)
    bool        more = false;    // Nearby: the row's own "more" (the radar extras)
    std::string nameTip;         // the name's own tooltip: the row's, or the name alone where it has none
    bool        speakMark = false, typeMark = false, noteMark = false; // decision 19: the marks after the name
    bool        marks = false;   // any mark or the age chip (their box after the name)
    std::string ageChip;         // decision 19: "2 days" for an account no older than the age alert's value
};

struct View
{
    std::vector<std::string> views; // the switcher's words (sspeople::viewName)
    int                      view = 0;
    std::string              filter, filterHint, emptyText;
    std::vector<Row>         rows;  // the row slots (a fixed pool; `used` marks the shown ones)
    SSNewUIScroll            scroll; // binds count, thumbTop, thumbH
};

// The document's one event: plev('name', ...). Its names: setView(view), scroll(wheel), press(slot, id),
// activate(slot, id), rowMore(slot, id), listDown(), groupAct(which).
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto r = m.RegisterStruct<Row>())
    {
        r.RegisterMember("name", &Row::name);
        r.RegisterMember("id", &Row::id);
        r.RegisterMember("initial", &Row::initial);
        r.RegisterMember("avatar", &Row::avatar);
        r.RegisterMember("pictureReady", &Row::pictureReady);
        r.RegisterMember("person", &Row::person);
        r.RegisterMember("sub", &Row::sub);
        r.RegisterMember("friendFlag", &Row::friendFlag);
        r.RegisterMember("statusTip", &Row::statusTip);
        r.RegisterMember("online", &Row::online);
        r.RegisterMember("offline", &Row::offline);
        r.RegisterMember("used", &Row::used);
        r.RegisterMember("selected", &Row::selected);
        r.RegisterMember("group", &Row::group);
        r.RegisterMember("header", &Row::header);
        r.RegisterMember("showDot", &Row::showDot);
        r.RegisterMember("more", &Row::more);
        r.RegisterMember("top", &Row::top);
        r.RegisterMember("nameTip", &Row::nameTip);
        r.RegisterMember("speakMark", &Row::speakMark);
        r.RegisterMember("typeMark", &Row::typeMark);
        r.RegisterMember("noteMark", &Row::noteMark);
        r.RegisterMember("ageChip", &Row::ageChip);
        r.RegisterMember("marks", &Row::marks);
    }
    m.RegisterArray<std::vector<Row>>();
    m.RegisterArray<std::vector<std::string>>();
    bool ok = true;
    ok &= bool(m.Bind("views", &v.views));
    ok &= bool(m.Bind("view", &v.view));
    ok &= bool(m.Bind("filter", &v.filter));
    ok &= bool(m.Bind("filterHint", &v.filterHint));
    ok &= bool(m.Bind("rows", &v.rows));
    ok &= bool(m.Bind("count", &v.scroll.count));
    ok &= bool(m.Bind("emptyText", &v.emptyText));
    ok &= bool(m.Bind("thumbTop", &v.scroll.thumbTop));
    ok &= bool(m.Bind("thumbH", &v.scroll.thumbH));
    ok &= ssparts::bindEvent(m, "plev", dispatch);
    return ok;
}
} // namespace sspeople
