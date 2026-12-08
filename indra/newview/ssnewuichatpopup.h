// Shared live/offscreen presentation for cached avatar cards. No requests here.
#pragma once
#include "ssnewuikitstyle.h"
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/ElementText.h>
#include <algorithm>

namespace ssnewui
{
// Resolve the clicked descendant, not the message sender or the first link
// elsewhere in a row. The event's current target bounds the ancestor walk.
inline std::string chatLinkAt(Rml::Element* target, Rml::Element* boundary)
{
    for (auto* element=target; element; element=element->GetParentNode())
    {
        const auto url=element->GetAttribute<Rml::String>("chat-url", "");
        if (!url.empty()) return url;
        if (element==boundary) break;
    }
    return {};
}

// Header actions may wrap as the rail expands. Keep the contacts popup below
// those controls, rather than assuming every IM header is one line high.
inline bool positionConversationPicker(Rml::ElementDocument* doc)
{
    if (!doc || !doc->GetContext()) return false;
    auto* picker=doc->GetElementById("conversationPicker");
    auto* header=doc->GetElementById("chead");
    auto* body=doc->GetElementById("cbody");
    if (!picker || !picker->IsVisible(true) || !header || !body) return false;
    const float density=doc->GetContext()->GetDensityIndependentPixelRatio();
    const float origin=body->GetAbsoluteOffset(Rml::BoxArea::Padding).y;
    const float top=std::max(60.f,(header->GetAbsoluteTop()+header->GetOffsetHeight()-origin)/density+8.f);
    const auto value=std::to_string(top)+"dp";
    if (picker->GetAttribute<Rml::String>("layout-top","")==value) return false;
    picker->SetProperty("top",value); picker->SetAttribute("layout-top",value);
    return true;
}

// RmlUi form buttons do not inherit the text-sized intrinsic width of div.btn.
// Size from the actual UI font after bindings update, retaining whole buttons
// when the action row wraps. Repeated calls leave unchanged buttons untouched.
inline bool sizeConversationRequestButtons(Rml::ElementDocument* doc)
{
    if(!doc || !doc->GetContext()) return false;
    const float density=doc->GetContext()->GetDensityIndependentPixelRatio();
    bool changed=false;
    Rml::ElementList groups; doc->GetElementsByClassName(groups,"request-actions");
    for(auto* group:groups) if(group->IsVisible(true))
        for(int index=0;index<group->GetNumChildren();++index)
        {
            auto* button=group->GetChild(index);
            if(!button->IsVisible(true) || button->GetTagName()!="input" || button->GetAttribute<Rml::String>("type","")!="button") continue;
            std::string label=button->GetAttribute<Rml::String>("value","");
            const std::string key=label+"@"+std::to_string(density);
            if(button->GetAttribute<Rml::String>("sized-label","")==key) continue;
            const float width=std::max(64.f,float(Rml::ElementUtilities::GetStringWidth(button,label))/density+20.f);
            button->SetProperty("width",std::to_string(width)+"dp");
            button->SetAttribute("sized-label",key); changed=true;
        }
    return changed;
}

inline bool inlineAvatarCardAllowed(bool postedByPerson) { return postedByPerson; }

inline std::string avatarHoverLink(Rml::ElementDocument* doc)
{
    if (!doc || !doc->GetContext()) return {};
    std::string url;
    Rml::Element* message = nullptr;
    for (auto* element = doc->GetContext()->GetHoverElement(); element && element->GetOwnerDocument() == doc; element = element->GetParentNode())
    {
        url = element->GetAttribute<Rml::String>("chat-url", "");
        if (url.empty()) continue;
        for (auto* parent = element; parent && parent != doc; parent = parent->GetParentNode())
            if (parent->IsClassSet("msg")) { message = parent; break; }
        break;
    }
    if (message)
    {
        Rml::ElementList cards;
        message->GetElementsByClassName(cards, "chatcard");
        for (auto* card : cards) if (card->IsVisible(true) && card->GetAttribute<Rml::String>("card-avatar-url", "") == url) return {};
    }
    return url;
}

inline Rml::Element* avatarHoverCard(Rml::ElementDocument* doc, const std::string& title,
    const std::string& text, const std::string& picture, float aspect)
{
    auto* popup = doc->GetElementById("avatarHoverCard");
    if (!popup)
    {
        auto owned = doc->CreateElement("div");
        owned->SetId("avatarHoverCard"); owned->SetClass("chatcard", true);
        popup = doc->AppendChild(std::move(owned));
    }
    std::string markup;
    if (!picture.empty()) markup = "<div class=\"photo\" style=\"decorator: llphoto('" +
        SSNewUIKit::escapeText(picture) + "' " + std::to_string(aspect) + ");\"></div>";
    markup += "<div class=\"summary\"><div class=\"strong\">" + SSNewUIKit::escapeText(title) +
        "</div><div class=\"caption\">" + SSNewUIKit::escapeText(text) + "</div></div>";
    // Cached metadata polls must not rebuild an unchanged popup.
    if (popup->GetAttribute<Rml::String>("card-markup", "") != markup)
    { popup->SetInnerRML(markup); popup->SetAttribute("card-markup", markup); }
    popup->SetProperty("display", title.empty() ? "none" : "flex");
    return popup;
}

inline void positionAvatarHoverCard(Rml::ElementDocument* doc, Rml::Element* popup, float pointerX, float pointerY)
{
    const auto* context = doc->GetContext();
    const float density = context->GetDensityIndependentPixelRatio();
    const auto size = context->GetDimensions();
    const float x = std::clamp(pointerX + 12.f*density, 0.f, std::max(0.f, float(size.x)-popup->GetOffsetWidth()));
    const float y = std::clamp(pointerY + 16.f*density, 0.f, std::max(0.f, float(size.y)-popup->GetOffsetHeight()));
    const auto origin = doc->GetAbsoluteOffset(Rml::BoxArea::Padding);
    popup->SetProperty("left", std::to_string((x-origin.x)/density) + "dp");
    popup->SetProperty("top", std::to_string((y-origin.y)/density) + "dp");
}
}
