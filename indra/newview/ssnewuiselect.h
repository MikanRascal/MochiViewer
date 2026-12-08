// #703 The kit's select (a dropdown), sized to what it shows (the owner's test of 2026-11-29: "Prefer
// disk (lowest RAM)" showed as "Prefer disk (lowest RA", in a list no wider than its field).
//   - closed, a select whose width is not set is as wide as its current value (its min-width and
//     max-width still bound it: a row gives it what it has room for);
//   - open, its list is at least as wide as its longest option, at most the window's width, and opens
//     leftward when it would run past the window's right edge. RmlUi already opens it upward when there
//     is no room below and lets it float over the window's clipping (clip: none in the kit).
// The sizes are measured once per change (a new value, the list opened), never per frame. RmlUi only:
// the viewer (ssrmluihost.cpp) and the software lab register it.
#pragma once

#include "ssrmluisession.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Property.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>

namespace ssnewui
{
namespace selectfit
{
// The kit's select (ssnewuikitstyle.cpp): 7 dp padding each side and a 1 dp border round the value, the
// arrow's reserve right of it (selectvalue's transparent right border); an option's 9 dp padding each
// side, the list's 3 dp padding and 1 dp border, and room for its 10 dp scroll bar.
inline constexpr float kFieldExtraDp = 7.f * 2 + 1.f * 2;
inline constexpr float kListExtraDp  = 9.f * 2 + 3.f * 2 + 1.f * 2 + 10.f;
inline constexpr float kWindowInsetDp = 8.f; // the list keeps this far inside the window

// Text of an element's RML without its tags or entities' markup (option labels are plain text).
inline std::string plainText(const std::string& rml)
{
    std::string out;
    bool        tag = false;
    for (char c : rml)
    {
        if (c == '<') tag = true;
        else if (c == '>') tag = false;
        else if (!tag) out += c;
    }
    for (const auto& [from, to] : { std::pair<const char*, const char*>{ "&amp;", "&" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&#39;", "'" } })
        for (size_t at = out.find(from); at != std::string::npos; at = out.find(from, at + 1))
            out.replace(at, std::strlen(from), to);
    return out;
}
} // namespace selectfit

class FittedSelect : public Rml::ElementFormControlSelect
{
public:
    using Rml::ElementFormControlSelect::ElementFormControlSelect;

protected:
    // Closed: the current value's width (RmlUi asks while laying the select out, as for an image).
    bool GetIntrinsicDimensions(Rml::Vector2f& dimensions, float& ratio) override
    {
        const bool known = Rml::ElementFormControlSelect::GetIntrinsicDimensions(dimensions, ratio);
        const float dp   = Rml::ElementUtilities::GetDensityIndependentPixelRatio(this);
        float       text = 0.f;
        if (Rml::Element* value = valueElement())
            text = float(Rml::ElementUtilities::GetStringWidth(this, selectfit::plainText(value->GetInnerRML())));
        if (text > 0.f)
            dimensions.x = std::ceil(text + (selectfit::kFieldExtraDp + arrowReserve()) * dp);
        return known;
    }
    void OnUpdate() override
    {
        Rml::ElementFormControlSelect::OnUpdate();
        // a new value: lay the field out again at its width
        const int selection = GetSelection();
        if (selection != mLaidSelection)
        {
            mLaidSelection = selection;
            DirtyLayout();
        }
    }
    void OnRender() override
    {
        if (IsSelectBoxVisible())
        {
            if (!mFitted)
            {
                mFitted = true;
                fitList();
            }
        }
        else
            mFitted = false;
        Rml::ElementFormControlSelect::OnRender();
    }

private:
    Rml::Element* child(const char* tag)
    {
        for (int i = 0, n = GetNumChildren(true); i < n; ++i)
            if (Rml::Element* c = GetChild(i); c && c->GetTagName() == tag)
                return c;
        return nullptr;
    }
    Rml::Element* valueElement() { return child("selectvalue"); }
    // the arrow's reserve: selectvalue's right border, as the kit sets it
    float arrowReserve()
    {
        const float dp = Rml::ElementUtilities::GetDensityIndependentPixelRatio(this);
        if (Rml::Element* value = valueElement())
            return value->GetComputedValues().border_right_width() / (dp > 0.f ? dp : 1.f);
        return 0.f;
    }
    // Open: the list at least as wide as its longest option, inside the window.
    void fitList()
    {
        Rml::Element* box = child("selectbox");
        if (!box)
            return;
        const float dp    = Rml::ElementUtilities::GetDensityIndependentPixelRatio(this);
        float       widest = 0.f;
        for (int i = 0, n = box->GetNumChildren(); i < n; ++i)
            if (Rml::Element* option = box->GetChild(i))
                widest = std::max(widest, float(Rml::ElementUtilities::GetStringWidth(option, selectfit::plainText(option->GetInnerRML()))));
        const float field = GetOffsetWidth();
        float       width = std::max(field, std::ceil(widest + selectfit::kListExtraDp * dp));
        float       left = 0.f, right = 0.f;
        if (Rml::ElementDocument* window = GetOwnerDocument())
        {
            const float inset = selectfit::kWindowInsetDp * dp;
            left              = window->GetAbsoluteLeft() + inset;
            right             = window->GetAbsoluteLeft() + window->GetOffsetWidth() - inset;
            width             = std::min(width, std::max(field, right - left));
        }
        // leftward when it would run past the window's right edge (never past its left)
        const float at     = GetAbsoluteLeft();
        float       offset = 0.f;
        if (right > left && at + width > right)
            offset = std::max(right - width, left) - at;
        box->SetProperty(Rml::PropertyId::Width, Rml::Property(width, Rml::Unit::PX));
        box->SetProperty(Rml::PropertyId::MarginLeft, Rml::Property(offset, Rml::Unit::PX));
        if (Rml::ElementDocument* document = GetOwnerDocument())
            document->UpdateDocument();
    }
    int  mLaidSelection = -2;
    bool mFitted        = false;
};

// Registers the kit's select for this RmlUi session (call after Rml::Initialise, before documents load).
inline bool registerFittedSelect() noexcept
{
    return ssrmlui::registerSessionElement<Rml::ElementInstancerGeneric<FittedSelect>>("select");
}
} // namespace ssnewui
