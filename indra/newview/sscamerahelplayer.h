// Camera help is one foreground layer, independent of the bar it describes.
#pragma once
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <algorithm>
#include <string>

namespace sscamera
{
inline bool fitHelpLayer(Rml::ElementDocument* doc, float width, float height, float pixelsPerDp)
{
    if (!doc || !doc->GetContext() || width <= 0 || height <= 0 || pixelsPerDp <= 0) return false;
    bool changed = false;
    for (const char* id : {"tipwrap", "help"})
    {
        auto* e = doc->GetElementById(id);
        if (!e || !e->IsVisible(true)) continue;
        const auto size = std::to_string(width) + "/" + std::to_string(height);
        if (e->GetAttribute<Rml::String>("help-viewport", "") != size)
        {
            e->SetAttribute("help-viewport", size);
            e->SetProperty("max-width", std::to_string(std::max(1.f, width - 16.f)) + "dp");
            e->SetProperty("max-height", std::to_string(std::max(1.f, height - 16.f)) + "dp");
            changed = true;
        }
    }
    if (changed) doc->GetContext()->Update(); // measure wrapping before clamping
    for (const char* id : {"tipwrap", "help"})
    {
        auto* e = doc->GetElementById(id);
        if (!e || !e->IsVisible(true)) continue;
        const float x = e->GetAbsoluteLeft() / pixelsPerDp, y = e->GetAbsoluteTop() / pixelsPerDp;
        const float w = e->GetOffsetWidth() / pixelsPerDp, h = e->GetOffsetHeight() / pixelsPerDp;
        const float left = std::clamp(x, 8.f, std::max(8.f, width - w - 8.f));
        const float top = std::clamp(y, 8.f, std::max(8.f, height - h - 8.f));
        if (x != left || y != top)
        {
            e->SetProperty("margin-left", "0dp"); e->SetProperty("margin-top", "0dp");
            e->SetProperty("left", std::to_string(left) + "dp");
            e->SetProperty("top", std::to_string(top) + "dp");
            e->SetProperty("right", "auto"); e->SetProperty("bottom", "auto");
            changed = true;
        }
    }
    return changed;
}
}
