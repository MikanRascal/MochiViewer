#pragma once
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Input.h>
#include <algorithm>
#include <vector>
#include <utility>
namespace sssettings
{
// Native form controls emit change even for SetValue/checked attribute updates.
// Mirroring the backend must never run the edit callbacks again.
struct CallbackGate
{
    bool updating = false;
    struct Update
    {
        CallbackGate& gate;
        bool previous;
        explicit Update(CallbackGate& owner) : gate(owner), previous(owner.updating) { gate.updating = true; }
        ~Update() { gate.updating = previous; }
    };
    template<class Callback> auto accept(Callback callback)
    {
        return [this, callback = std::move(callback)](auto handle, auto& event, const auto& arguments)
        {
            if (!updating) callback(handle, event, arguments);
        };
    }
};
// RmlUi's textarea has selection but no read-only mode in this dependency version.
// Capture before its input widget: allow selection/copy, suppress mutations.
class ReadonlyText final : public Rml::EventListener
{
public:
    ~ReadonlyText() override
    {
        // Window controllers can die before RmlUi destroys a closed document.
        // Detach raw event registrations while their elements are still alive.
        const auto documents = attached;
        for (const auto& entry : documents)
            if (entry.element)
            {
                entry.element->RemoveEventListener("keydown", this, true);
                entry.element->RemoveEventListener("textinput", this, true);
            }
    }
    void OnAttach(Rml::Element* element) override
    {
        for (auto& entry : attached)
            if (entry.element == element)
            {
                ++entry.count;
                return;
            }
        attached.push_back({element->GetObserverPtr(), 1});
    }
    void OnDetach(Rml::Element* element) override
    {
        for (auto it = attached.begin(); it != attached.end(); ++it)
            if (it->element == element)
            {
                if (--it->count == 0)
                    attached.erase(it);
                return;
            }
    }
    void ProcessEvent(Rml::Event& event) override
    {
        auto* target = event.GetTargetElement();
        if (!target || !target->HasAttribute("readonly"))
            return;
        bool stop = event.GetId() == Rml::EventId::Textinput;
        if (event.GetId() == Rml::EventId::Keydown)
        {
            const auto key = Rml::Input::KeyIdentifier(event.GetParameter<int>("key_identifier", 0));
            const bool ctrl = event.GetParameter<int>("ctrl_key", 0) || event.GetParameter<int>("meta_key", 0);
            stop = key == Rml::Input::KI_BACK || key == Rml::Input::KI_DELETE || key == Rml::Input::KI_RETURN
                || key == Rml::Input::KI_NUMPADENTER || (ctrl && (key == Rml::Input::KI_X || key == Rml::Input::KI_V || key == Rml::Input::KI_Z || key == Rml::Input::KI_Y))
                || (key == Rml::Input::KI_INSERT && event.GetParameter<int>("shift_key", 0));
        }
        if (stop)
            event.StopImmediatePropagation();
    }
private:
    struct Attachment { Rml::ObserverPtr<Rml::Element> element; size_t count; };
    std::vector<Attachment> attached;
};
}
