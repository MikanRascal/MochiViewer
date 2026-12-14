// Shared native dropdown keyboard path; popup geometry/scrolling remains RmlUi's.
#pragma once
#include "llkeyboard.h"
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
namespace ssnewui
{
inline bool dropdownKey(Rml::Context* context, KEY key, MASK mask)
{
    if (!context || mask & (MASK_CONTROL | MASK_SHIFT))
        return false;
    Rml::ElementFormControlSelect* select = nullptr;
    for (Rml::Element* e = context->GetFocusElement(); e; e = e->GetParentNode())
        if ((select = dynamic_cast<Rml::ElementFormControlSelect*>(e)))
            break;
    if (!select || select->IsDisabled())
        return false;
    if (key == KEY_ESCAPE)
    {
        if (!select->IsSelectBoxVisible())
            return false;
        select->CancelSelectBox();
        return true;
    }
    if (key == KEY_RETURN || key == ' ' || (key == KEY_DOWN && (mask & MASK_ALT)))
    {
        if (select->IsSelectBoxVisible())
            select->HideSelectBox();
        else
            select->ShowSelectBox();
        return true;
    }
    int next = select->GetSelection();
    if (key == KEY_UP)
        --next;
    else if (key == KEY_DOWN)
        ++next;
    else if (key == KEY_HOME)
        next = 0;
    else if (key == KEY_END)
        next = select->GetNumOptions() - 1;
    else
        return false;
    const int direction = key == KEY_UP || key == KEY_END ? -1 : 1;
    while (next >= 0 && next < select->GetNumOptions())
    {
        if (auto* option = select->GetOption(next); option && !option->HasAttribute("disabled"))
        {
            select->SetSelection(next);
            break;
        }
        next += direction;
    }
    return true;
}
}
