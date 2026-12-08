// #703 Leaving a new-interface text field the way a click elsewhere does.
//
// RmlUi's Element::Blur hands the focus to the field's parent, and RmlUi marks the whole focus chain :focus.
// A field drawn as a box round a bare input (.field:focus { border-color: $accent }: the chat line, a search)
// therefore kept its accent outline after Esc: the caret and the keyboard had gone, the box still looked
// active. Leaving a field focuses its document instead, so nothing between the document and the field keeps
// :focus, as when a press lands elsewhere.
#pragma once

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>

namespace ssnewui
{
inline void leaveField(Rml::Element* field)
{
    if (!field)
        return;
    Rml::Context*         context = field->GetContext();
    Rml::ElementDocument* doc     = field->GetOwnerDocument();
    // (not the focused one: Blur only clears its parent's record of it)
    if (context && doc && doc != field && context->GetFocusElement() == field && doc->Focus())
        return;
    field->Blur();
}
} // namespace ssnewui
