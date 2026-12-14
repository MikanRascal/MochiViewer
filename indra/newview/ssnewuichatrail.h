// Shared by the live window and software interaction fixtures. Geometry changes
// animate reserved rail width and reflow the pane without rebuilding its data model.
#pragma once
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <cmath>

namespace ssnewui
{
inline bool updateConversationRail(Rml::Element* rail, Rml::Context* context, double now, int& previousBeat, bool animate = true, bool expanded = false)
{
    if (!rail || !context) return false;
    bool changed = false;
    // Only the persisted button choice controls width. Pointer/focus never expand it.
    if (auto* toggle = rail->GetOwnerDocument()->GetElementById("railToggle"))
    {
        toggle->SetAttribute("title", expanded ? "Hide names" : "Show names");
        toggle->SetAttribute("aria-label", expanded ? "Hide names" : "Show names");
        toggle->SetAttribute("aria-expanded", expanded ? "true" : "false");
    }
    if (rail->IsClassSet("expanded") != expanded)
    {
        rail->SetClass("expanded", expanded);
        if (auto* gutter = rail->GetOwnerDocument()->GetElementById("railGutter")) gutter->SetClass("expanded", expanded);
        rail->SetAttribute("slide-until", now + .22);
        changed = true;
    }
    // The live capture is demand-driven. Publish the RCSS transition frames,
    // not just its endpoints, even when nobody is typing.
    changed |= now < rail->GetAttribute<double>("slide-until", 0);
    if (!animate) return changed;
    // Three inexpensive background-opacity steps/second, no per-frame binding
    // rebuild; modulo before integer conversion also works with epoch clocks.
    const int beat = std::isfinite(now) && now >= 0 ? int(std::fmod(now, 1.0) * 3.0) : 0;
    if (beat != previousBeat || !rail->IsClassSet("beat" + std::to_string(beat)))
    {
        if (previousBeat >= 0) rail->SetClass("beat" + std::to_string(previousBeat), false);
        rail->SetClass("beat" + std::to_string(beat), true);
        previousBeat = beat;
        changed = true;
    }
    return changed;
}
}
