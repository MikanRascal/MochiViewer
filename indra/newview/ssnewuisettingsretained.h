// Retained DOM writes for Settings pages refreshed several times a second (Performance,
// Advanced / Debug, About, the pinned monitors). Shared by the native controller and the
// standalone render / cost fixture.
//
// COST (owner HITCH report 2026-11-25: vk_uiSyncSettings ~10 ms on every 4 Hz refresh of the
// Performance page): every write used to look its element up with GetElementById -- a walk of
// the whole document -- BEFORE checking whether the value had changed, several hundred times a
// refresh (graph segments, spike marks, memory rows, pass-tree rows). Here a lookup happens once
// per id (kept as an observer pointer, so a removed element is looked up again, never used),
// and the unchanged-value check runs first, without touching the document.
#pragma once
#include "ssnewuiprefsmodel.h"
#include "ssnewuigraphelement.h"
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <string>
#include <unordered_map>
namespace sssettings
{
struct RetainedDom
{
    Rml::ElementDocument* document = nullptr;
    // Fixture comparison only: the previous behaviour (lookup per write, before the check).
    bool legacy = false;
    size_t lookups = 0, writes = 0;   // counters for the cost fixture
    struct Node
    {
        Rml::ObserverPtr<Rml::Element> element;
        std::unordered_map<std::string, std::string> values;   // last written, per property ("#text")
    };
    std::unordered_map<std::string, Node> nodes;
    std::unordered_map<std::string, std::string> legacyValues;
    void reset(Rml::ElementDocument* doc)
    {
        document = doc;
        nodes.clear();
        legacyValues.clear();
    }
    Rml::Element* element(const std::string& id)
    {
        if (!document)
            return nullptr;
        if (legacy)
        {
            ++lookups;
            return document->GetElementById(id);
        }
        auto& node = nodes[id];
        if (!node.element)
        {
            ++lookups;
            Rml::Element* found = document->GetElementById(id);
            if (!found)
                return nullptr;
            node.element = found->GetObserverPtr();
            node.values.clear();   // a new element: nothing written to it yet
        }
        return node.element.get();
    }
    // True when the value was written (it differed from the last one written to this element).
    bool property(const std::string& id, const std::string& key, const std::string& value)
    {
        if (legacy)
        {
            auto* e = element(id);
            if (!e)
                return false;
            auto& last = legacyValues[id + ":" + key];
            if (last == value)
                return false;
            last = value;
            e->SetProperty(key, value);
            ++writes;
            return true;
        }
        if (auto found = nodes.find(id); found != nodes.end() && found->second.element)
            if (auto v = found->second.values.find(key); v != found->second.values.end() && v->second == value)
                return false;
        auto* e = element(id);
        if (!e)
            return false;
        nodes[id].values[key] = value;
        e->SetProperty(key, value);
        ++writes;
        return true;
    }
    bool text(const std::string& id, const std::string& value)
    {
        if (legacy)
        {
            auto* e = element(id);
            auto& last = legacyValues[id + ":text"];
            if (!e || last == value)
                return false;
            last = value;
            write(e, value);
            return true;
        }
        if (auto found = nodes.find(id); found != nodes.end() && found->second.element)
            if (auto v = found->second.values.find("#text"); v != found->second.values.end() && v->second == value)
                return false;
        auto* e = element(id);
        if (!e)
            return false;
        nodes[id].values["#text"] = value;
        write(e, value);
        return true;
    }
    // A live text's inset (no layout); padding-left on anything else.
    bool indent(const std::string& id, float dp)
    {
        if (auto* live = dynamic_cast<LiveTextElement*>(element(id)))
            return live->setIndent(dp);
        return property(id, "padding-left", std::to_string(int(dp)) + "dp");
    }
    bool display(const std::string& id, bool on, const std::string& mode = "block")
    {
        return property(id, "display", on ? mode : "none");
    }
private:
    void write(Rml::Element* e, const std::string& value)
    {
        ++writes;
        if (auto* live = dynamic_cast<LiveTextElement*>(e))
        {
            live->setText(value);   // its own glyph mesh: no document layout
            return;
        }
        if (auto* node = dynamic_cast<Rml::ElementText*>(e->GetFirstChild()))
            node->SetText(value);
        else
            e->SetInnerRML(ssprefs::escape(value.empty() ? " " : value));   // once, for an initially empty label
    }
};
} // namespace sssettings
