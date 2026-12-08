// RmlUi objects the viewer registers with RmlUi live for one RmlUi session: Rml::Initialise ..
// Rml::Shutdown. Never for the process.
//
// A DecoratorInstancer's constructor registers its properties against the current
// StyleSheetSpecification: each PropertyDefinition keeps raw pointers to that specification's
// parsers, and Rml::Shutdown deletes them. RmlUi is shut down and initialised again whenever the
// UI layer is rebuilt (a GPU device-loss recovery, #1547; the layer closed and wanted again), so a
// process-lifetime instancer (a function-local static) parses the next session's first
// "decorator: llimage(...)" through a freed parser: the SIGSEGV in PropertyDefinition::ParseValue
// two seconds after a successful recovery.
//
// registerSessionDecorator builds the instancer after the Rml::Initialise it is registered into
// and keeps it until that session's Rml::Shutdown (an RmlUi plugin owns it; RmlUi calls
// OnShutdown after its contexts are gone and before its stylesheets, which hold raw instancer
// pointers but never call them while being destroyed). Within one session a second registration
// of the same name keeps the first instancer: parsed stylesheets still point at it.
// scripts/check/checks/rmlui_session.py guards this (no static instancer, no direct registration).
#pragma once

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/Decorator.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Plugin.h>

#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace ssrmlui
{
class SessionDecorators final : public Rml::Plugin
{
public:
    // The current session's owner; null before the first registration of a session.
    static SessionDecorators*& current() noexcept
    {
        static SessionDecorators* session = nullptr;
        return session;
    }
    int  GetEventClasses() override { return EVT_BASIC; }
    void OnShutdown() override
    {
        // Unregistered by RmlUi just before this call; nothing of RmlUi refers to it after.
        if (current() == this)
            current() = nullptr;
        delete this;
    }
    Rml::DecoratorInstancer* find(const std::string& name) const noexcept
    {
        for (const auto& [n, instancer] : owned)
            if (n == name)
                return instancer.get();
        return nullptr;
    }
    std::vector<std::pair<std::string, std::unique_ptr<Rml::DecoratorInstancer>>> owned;
    // Custom element instancers (<slgraph>, <sllive>): same session lifetime, same reasons.
    std::vector<std::pair<std::string, std::unique_ptr<Rml::ElementInstancer>>> elements;
};

// Call after Rml::Initialise. False when out of memory (the decorator is then missing: elements
// using it draw without it).
template <class Instancer, class... Args>
bool registerSessionDecorator(const std::string& name, Args&&... args) noexcept
{
    try
    {
        SessionDecorators*& session = SessionDecorators::current();
        if (!session)
        {
            auto fresh = std::make_unique<SessionDecorators>();
            Rml::RegisterPlugin(fresh.get());
            session = fresh.release();
        }
        if (session->find(name))
            return true;
        session->owned.emplace_back(name, nullptr);
        session->owned.back().second = std::make_unique<Instancer>(std::forward<Args>(args)...);
        Rml::Factory::RegisterDecoratorInstancer(name, session->owned.back().second.get());
        return true;
    }
    catch (const std::bad_alloc&)
    {
        if (SessionDecorators* session = SessionDecorators::current(); session && !session->owned.empty() && !session->owned.back().second)
            session->owned.pop_back();
        return false;
    }
}
// The same for a custom element's instancer: built after Rml::Initialise, owned by the session
// plugin, released at that session's Rml::Shutdown. False when out of memory (the tag then
// instances as a plain element: nothing drawn, nothing broken).
template <class Instancer>
bool registerSessionElement(const std::string& name) noexcept
{
    try
    {
        SessionDecorators*& session = SessionDecorators::current();
        if (!session)
        {
            auto fresh = std::make_unique<SessionDecorators>();
            Rml::RegisterPlugin(fresh.get());
            session = fresh.release();
        }
        for (const auto& [n, instancer] : session->elements)
            if (n == name)
                return true;
        session->elements.emplace_back(name, std::make_unique<Instancer>());
        Rml::Factory::RegisterElementInstancer(name, session->elements.back().second.get());
        return true;
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
}
} // namespace ssrmlui
