// Settings' rows bound in its document (stage 3, decision 26): the rows a page drew (ssprefs::RowSlots, in the
// order drawn) as the model's "rows", each read by its control as rows[slot]. Members are bound as their kinds
// move from markup to the document (ssprefs::boundKind). Shared by the viewer (ssnewuiprefs.cpp) and the lab.
#pragma once
#include "ssnewuiprefsview.h"
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Event.h>
#include <vector>

namespace ssprefs
{
inline void bindRows(Rml::DataModelConstructor& m, std::vector<Row>& rows)
{
    if (auto choice = m.RegisterStruct<RowChoice>())   // Segmented's segments
    {
        choice.RegisterMember("label", &RowChoice::label);
        choice.RegisterMember("token", &RowChoice::token);
        choice.RegisterMember("selected", &RowChoice::selected);
        choice.RegisterMember("enabled", &RowChoice::enabled);
    }
    m.RegisterArray<std::vector<RowChoice>>();
    if (auto row = m.RegisterStruct<Row>())
    {
        row.RegisterMember("on", &Row::on);         // Switch
        row.RegisterMember("usable", &Row::usable); // every bound control: greyed while not
        row.RegisterMember("label", &Row::label);         // the frame: its words (markup: data-rml)
        row.RegisterMember("notes", &Row::notes);         // ... its second line (markup)
        row.RegisterMember("notesWarn", &Row::notesWarn); // ... held back: the warning colour
        row.RegisterMember("match", &Row::match);         // ... drawn as a match
        row.RegisterMember("reset", &Row::reset);         // ... changed from its default: the mark and the reset
        row.RegisterMember("resetTo", &Row::resetTo);     // ... the default in words (the reset's tip)
        row.RegisterMember("text", &Row::text);     // Swatch's colour
        row.RegisterMember("minimum", &Row::minimum); // ZeroOff's slider
        row.RegisterMember("maximum", &Row::maximum);
        row.RegisterMember("step", &Row::step);
        row.RegisterMember("value", &Row::value);
        row.RegisterMember("caption", &Row::caption); // a slider's or stepper's words
        row.RegisterMember("choices", &Row::choices); // Segmented's
        row.RegisterMember("lessOk", &Row::lessOk);   // Stepper's minus and plus
        row.RegisterMember("moreOk", &Row::moreOk);
    }
    m.RegisterArray<std::vector<Row>>();
    m.Bind("rows", &rows);
}
// Whether a change event is the user's. A range input fires one whenever its value moves, and a bound one's
// attributes arrive one at a time: its min clamps the value it had before its value comes, and that clamped value
// is reported as a change (RmlUi's WidgetSlider). The user's own drag or keys happen with the focus in the input
// (a press focuses what it lands on: the slider's bar or track, inside it), so a range input's change counts only
// while the focus is the input or inside it.
inline bool userChange(Rml::Event& event)
{
    Rml::Element* target = event.GetTargetElement();
    if (!target || target->GetAttribute<Rml::String>("type", "") != "range")
        return true;
    Rml::Context* context = target->GetContext();
    for (Rml::Element* focus = context ? context->GetFocusElement() : nullptr; focus; focus = focus->GetParentNode())
        if (focus == target)
            return true;
    return false;
}
} // namespace ssprefs
