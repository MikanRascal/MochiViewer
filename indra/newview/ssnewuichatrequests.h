// Presentation/dispatch only: protocol and confirmation stay in LLNotifications.
#pragma once
#include "ssnewuichatrequestmodel.h"
#include "llsd.h"
#include <algorithm>
#include <new>

namespace ssnewui
{
constexpr int kChatRequestFormLimit = 128;
constexpr size_t kChatRequestButtonLimit = 32;

// Notification is LLNotification in the viewer; the CPU fixture supplies the
// same narrow interface with real LLNotificationForm objects and inert responses.
template<class Notification>
ChatRequestView chatRequestView(Notification& notification, const std::string& okay)
{
    ChatRequestView view;
    view.message = notification.getMessage();
    const auto footer=notification.getFooter();
    if(!footer.empty()) view.message += "\n" + footer;
    const auto form = notification.getForm();
    if(!form) { view.status="No actions available"; return view; }
    const bool active = notification.isActive();
    const auto& response = notification.getResponse();
    if (notification.isRespondedTo()) view.status = "Answered";
    else if (notification.isCancelled()) view.status = "Cancelled";
    else if (!active) view.status = "Expired";
    const int count = std::min(form->getNumElements(), kChatRequestFormLimit);
    for (int index=0;index<count && view.buttons.size()<kChatRequestButtonLimit;++index)
    {
        const LLSD element = form->getElement(index);
        if (element["type"].asString()!="button" || element["name"].asString()=="!!llTextBox!!") continue;
        ChatRequestButton button{element["name"].asString(),element["text"].asString(),
            !active || (element.has("enabled") && !element["enabled"].asBoolean())};
        if ((notification.isRespondedTo() || active) && response[button.name].asBoolean())
            view.status = (notification.isRespondedTo() ? "Answered: " : "Last response: ") + button.label;
        view.buttons.push_back(std::move(button));
    }
    // Same empty-form OK as LLToastNotifyPanel, with no synthetic response key.
    if (view.buttons.empty()) view.buttons.push_back({"",okay,!active});
    return view;
}

template<class Notification>
bool respondChatRequest(Notification& notification, const std::string& name)
{
    if (!notification.isActive()) return false;
    try
    {
        const auto form=notification.getForm();
        if(!form) return false;
        bool found=false, hasButtons=false;
        const int count=std::min(form->getNumElements(),kChatRequestFormLimit);
        for(int index=0;index<count;++index)
        {
            const LLSD element=form->getElement(index);
            if(element["type"].asString()!="button" || element["name"].asString()=="!!llTextBox!!") continue;
            hasButtons=true;
            if(element["name"].asString()==name && (!element.has("enabled") || element["enabled"].asBoolean())) found=true;
        }
        if (!found && !(name.empty() && !hasButtons)) return false;
        LLSD response=notification.getResponseTemplate();
        if(!name.empty()) response[name]=true;
        // Do not force-response, accept inventory, pay, teleport or retry here.
        // This is exactly the classic toast button's response boundary.
        notification.respond(response);
        return true;
    }
    catch(const std::bad_alloc&) { return false; }
}
}
