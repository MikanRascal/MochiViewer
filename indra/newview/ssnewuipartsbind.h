// #703 The window parts' bindings (decision 26): the RmlUi side of ssnewuiparts.h, shared by the window framework
// (ssnewuiwindow.cpp) and the lab (rmluilab_newui.cpp), so both draw a question with the same variables.
#pragma once

#include "ssnewuiparts.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Variant.h>

#include <functional>
#include <map>
#include <set>
#include <string>

namespace ssparts
{
// The question's card variables in a window's model: "wdlgOn", "wdlgTitle", "wdlgMsg", "wdlgButtons" (label, primary,
// bad, index), and the event "wdlg(index)" that answers it.
inline void bindQuestion(Rml::DataModelConstructor& m, QuestionView& v, std::function<void(int)> answer)
{
    if (auto b = m.RegisterStruct<DlgButton>())
    {
        b.RegisterMember("label", &DlgButton::label);
        b.RegisterMember("primary", &DlgButton::primary);
        b.RegisterMember("bad", &DlgButton::bad);
        b.RegisterMember("index", &DlgButton::index);
    }
    m.RegisterArray<std::vector<DlgButton>>();
    m.Bind("wdlgOn", &v.on);
    m.Bind("wdlgTitle", &v.title);
    m.Bind("wdlgMsg", &v.message);
    m.Bind("wdlgButtons", &v.buttons);
    m.Bind("wdlgHot", &v.hot);
    m.BindEventCallback("wdlg", [answer](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        { if (!a.empty() && answer) answer(a[0].Get<int>()); });
}
// A window's context menu in its model: "wmenuOn", "wmenuLevels" (each: rows, x, y, w, h, hot, open, depth, checks; a row: label,
// keys, sep, check, on, off, bad, icon, note, branch), the event "wmenu(depth, row)" that picks a row and "wmenuhover(depth,
// row)" for the pointer over one (a branch opens its submenu).
inline void bindMenu(Rml::DataModelConstructor& m, MenuView& v, std::function<void(int, int)> pick,
                     std::function<void(int, int)> hover = {})
{
    if (auto r = m.RegisterStruct<MenuRow>())
    {
        r.RegisterMember("label", &MenuRow::label);
        r.RegisterMember("keys", &MenuRow::keys);
        r.RegisterMember("sep", &MenuRow::sep);
        r.RegisterMember("check", &MenuRow::check);
        r.RegisterMember("on", &MenuRow::on);
        r.RegisterMember("off", &MenuRow::off);
        r.RegisterMember("bad", &MenuRow::bad);
        r.RegisterMember("icon", &MenuRow::icon);
        r.RegisterMember("note", &MenuRow::note);
        r.RegisterMember("branch", &MenuRow::branch);
    }
    m.RegisterArray<std::vector<MenuRow>>();
    if (auto l = m.RegisterStruct<MenuLevel>())
    {
        l.RegisterMember("rows", &MenuLevel::rows);
        l.RegisterMember("x", &MenuLevel::x);
        l.RegisterMember("y", &MenuLevel::y);
        l.RegisterMember("w", &MenuLevel::w);
        l.RegisterMember("h", &MenuLevel::h);
        l.RegisterMember("hot", &MenuLevel::hot);
        l.RegisterMember("open", &MenuLevel::open);
        l.RegisterMember("depth", &MenuLevel::depth);
        l.RegisterMember("checks", &MenuLevel::checks);
    }
    m.RegisterArray<std::vector<MenuLevel>>();
    m.Bind("wmenuOn", &v.on);
    m.Bind("wmenuLevels", &v.levels);
    m.BindEventCallback("wmenu", [pick](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        { if (a.size() >= 2 && pick) pick(a[0].Get<int>(), a[1].Get<int>()); });
    m.BindEventCallback("wmenuhover", [hover](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                        { if (a.size() >= 2 && hover) hover(a[0].Get<int>(), a[1].Get<int>()); });
}
// A window's one document event (design 5.3, "one way to write a window"): the document calls ev('name', a, b, ...)
// for every event, and dispatch gets the name, what follows it, and the event (its button, where it was).
struct EvArgs
{
    const Rml::VariantList& a; // (the whole list: [0] is the name)
    size_t      size() const { return a.empty() ? 0 : a.size() - 1; }
    bool        empty() const { return size() == 0; }
    const Rml::Variant& operator[](size_t i) const { return a[i + 1]; } // (i < size())
    int         num(size_t i, int fallback = -1) const { return i + 1 < a.size() ? a[i + 1].Get<int>() : fallback; }
    float       real(size_t i, float fallback = 0.f) const { return i + 1 < a.size() ? a[i + 1].Get<float>() : fallback; }
    std::string str(size_t i) const { return i + 1 < a.size() ? a[i + 1].Get<Rml::String>() : std::string(); }
};
using Dispatch = std::function<void(const std::string& name, const EvArgs& args, Rml::Event& event)>;
// A window's event table: each name its document sends, the handler (event, the arguments after the name). The
// controller fills it once (on, onLeft), its bind() hands dispatcher() to its view's bind(). A guard, when set, runs
// before every handler (a closed window answers nothing). A name with no handler is said once in the log: a mistyped
// or stale name in the document (the newui-views check catches it before that).
class Events
{
public:
    using Handler = std::function<void(Rml::Event& event, const EvArgs& args)>;
    void on(const std::string& name, Handler handler) { mHandlers[name] = { std::move(handler), false }; }
    // ... run only for the left button (a press or click with another one does nothing)
    void onLeft(const std::string& name, Handler handler) { mHandlers[name] = { std::move(handler), true }; }
    void guard(std::function<bool(Rml::Event&)> guard) { mGuard = std::move(guard); }
    bool handles(const std::string& name) const { return mHandlers.count(name) != 0; }
    bool empty() const { return mHandlers.empty(); }
    void dispatch(const std::string& name, const EvArgs& args, Rml::Event& event) const
    {
        const auto it = mHandlers.find(name);
        if (it == mHandlers.end())
        {
            if (mUnknown.insert(name).second)
                Rml::Log::Message(Rml::Log::LT_WARNING, "A window's document sent '%s', which nothing handles", name.c_str());
            return;
        }
        if ((mGuard && !mGuard(event)) || (it->second.left && event.GetParameter<int>("button", 0) != 0))
            return;
        it->second.run(event, args);
    }
    Dispatch dispatcher() const
    {
        return [this](const std::string& name, const EvArgs& args, Rml::Event& event) { dispatch(name, args, event); };
    }

private:
    struct Entry
    {
        Handler run;
        bool    left = false;
    };
    std::map<std::string, Entry>         mHandlers;
    std::function<bool(Rml::Event&)>     mGuard;
    mutable std::set<std::string>        mUnknown;
};

inline bool bindEvent(Rml::DataModelConstructor& m, const char* event, Dispatch dispatch)
{
    return bool(m.BindEventCallback(event,
                                    [dispatch](Rml::DataModelHandle, Rml::Event& e, const Rml::VariantList& a)
                                    {
                                        if (a.empty() || !dispatch)
                                            return;
                                        dispatch(a[0].Get<Rml::String>(), EvArgs{ a }, e);
                                    }));
}
} // namespace ssparts
