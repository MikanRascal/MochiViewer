// #703 The shared header's press (the maintainer's review, round 5: "I can't grab the top bar to move windows
// in a lot of places"). Every panel's header is the kit's <whead/>; a panel may lay its own tools over it
// (Settings' search field and Changed filter). A press anywhere in the header band, from the window's top
// edge to the header's bottom across its whole width, moves the panel (or drags a docked one out), unless
// it lands on a control: the header's buttons, a docked tab, a field, a button, or anything else that takes
// a click. The framework (ssnewuiwindow.cpp) and the lab's hit probe use this one test.
#pragma once

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>

#include <string>

namespace sswinhead
{
// `e` (or what holds it, up to the header or the tool laid over it) takes a click of its own.
inline bool isControl(Rml::Element* e, Rml::Element* stop)
{
    for (; e && e != stop; e = e->GetParentNode())
    {
        const Rml::String& tag = e->GetTagName();
        if (tag == "input" || tag == "textarea" || tag == "select" || tag == "button")
            return true;
        const Rml::String& id = e->GetId();
        if (id == "wclose" || id == "wwhere" || id == "wfold" || id == "wgrip")
            return true;
        for (const char* c : { "wbtn", "wdtab", "btn", "field", "tab", "seg", "wedge", "chip", "switch" })
            if (e->IsClassSet(c))
                return true;
        if (e->HasAttribute("data-event-click") || e->HasAttribute("data-event-mousedown") || e->HasAttribute("onclick") ||
            e->HasAttribute("onmousedown"))
            return true;
    }
    return false;
}

// The press at (px, py), window pixels (RmlUi's), on `hover` in the window `doc`: a press on its header.
inline bool isHeaderPress(Rml::ElementDocument* doc, Rml::Element* hover, float px, float py)
{
    if (!doc || !hover || hover->GetOwnerDocument() != doc)
        return false;
    Rml::Element* head = doc->GetElementById("whead");
    if (!head || head->GetOffsetHeight() <= 0.f)
        return false;
    const float left = doc->GetAbsoluteLeft(), top = doc->GetAbsoluteTop();
    const float right = left + doc->GetOffsetWidth(), bottom = head->GetAbsoluteTop() + head->GetOffsetHeight();
    if (px < left || px >= right || py < top || py >= bottom)
        return false;
    // what lies in the band: the header's own parts, or a window's own tools in its row (<whead>tools</whead>: Settings' search), up to the
    // element that holds the header (the frame's own events are the content's, not the header's)
    Rml::Element* frame = head->GetParentNode();
    return !isControl(hover, frame ? frame : doc);
}
} // namespace sswinhead
