// #703 Where a command surface (Ctrl+K) result opens while the new interface runs (round 3, the maintainer's
// report: results opened the classic windows' paths). The index (llcommandindex.cpp) lists the classic
// windows, their tabs and their setting-bound controls; a result with a new-interface surface opens that
// surface, as the top bar's buttons do:
//  - a routed window (ssnewuiwindowroute.h: Inventory, People, Chat and Contacts, Profile) its native panel,
//    a section of one the panel (People on that view);
//  - Snapshot camera mode (the bar's Snapshot button: SSCameraMode::toggleSnapshot, which shows the classic
//    window itself when the camera overlay is off);
//  - every Settings floater (ssnewuisettingsroutes.h) the native Settings: the window at its own place, a tab
//    at its rows, a control at its row ("row:<index>" into ssprefs::kPlacements), with the native path
//    ("Settings > Graphics > Display > Display and frame rate"); a control the native Settings does not list,
//    Settings searched for its label. The areas with their own view (Performance, About, Debug) open that
//    view (their rows show only when searched);
//  - anything else (Places, the map, Build, ...: not rebuilt, rule 11.4) its classic window.
// Standard headers only (scripts/check/test_newui_search_route.cpp).
#pragma once

#include "ssnewuiprefscatalog.h"
#include "ssnewuisettingsroutes.h"
#include "ssnewuiwindowroute.h"

#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace sssearch
{
enum class What
{
    Window,  // a window (LLCommandIndex::Kind::Window)
    Section, // a tab / panel / accordion inside one
    Setting  // a control bound to a setting
};
enum class Go
{
    Classic, // the classic floater, as before
    Native,  // `kind`'s native panel, `reveal` shown in it
    Settings, // the native Settings ("preferences"), `reveal` shown in it
    Camera   // camera mode (SSCameraMode::toggleSnapshot)
};
struct Target
{
    Go          go = Go::Classic;
    std::string kind;   // the native kind (Native, Settings)
    std::string reveal; // what the native window shows (SSNewUIWindow::reveal), "" its main view
    std::string path;   // the browse path the surface shows instead of the classic one ("" keep it)
};

inline const char* const kSep = " \xe2\x80\xba "; // " > "

// The areas whose own view stands where their rows would (ssnewuiprefs.cpp `dedicated`).
inline bool dedicatedArea(const char* area)
{
    return std::strcmp(area, "Performance") == 0 || std::strcmp(area, "About Slipstream") == 0 ||
           std::strcmp(area, "Debug settings") == 0;
}

// The native Settings' row for a classic control of `floater`: by its name, else by its setting; -1 none.
// Rows the native Settings never lists (hidden) are skipped.
inline int placementOf(const std::string& floater, const std::string& control, const std::string& setting)
{
    int bySetting = -1;
    for (size_t i = 0; i < std::size(ssprefs::kPlacements); ++i)
    {
        const ssprefs::Placement& p = ssprefs::kPlacements[i];
        if (p.hidden || floater != p.owner)
            continue;
        if (!control.empty() && control == p.name)
            return int(i);
        if (bySetting < 0 && !setting.empty() && setting == p.binding)
            bySetting = int(i);
    }
    return bySetting;
}

// The first native row of a classic tab of `floater` (its name, the chain's last), -1 none.
inline int tabRowOf(const std::string& floater, const std::string& tab)
{
    if (tab.empty())
        return -1;
    const std::string component = "/" + tab + "/";
    for (size_t i = 0; i < std::size(ssprefs::kPlacements); ++i)
    {
        const ssprefs::Placement& p = ssprefs::kPlacements[i];
        if (!p.hidden && floater == p.owner && ("/" + std::string(p.ancestors) + "/").find(component) != std::string::npos)
            return int(i);
    }
    return -1;
}

// `floater`: the classic floater the result opens; `chain` its tabs outermost first; `control` / `setting`
// the control's name and setting (What::Setting, or an accordion's name); `label` the result's (a search).
inline Target resolve(What what, const std::string& floater, const std::vector<std::string>& chain, const std::string& control,
                      const std::string& setting, const ssroute::State& s, const std::string& label = std::string())
{
    Target t;
    if (!s.newUi || s.abandoned)
        return t;
    if (what == What::Window && floater == "snapshot")
    {
        t.go = Go::Camera;
        return t;
    }
    if (const char* destination = ssprefs::settingsDestination(floater))
    {
        t.go     = Go::Settings;
        t.kind   = "preferences";
        t.reveal = destination;
        if (what == What::Window)
            return t;
        const int row = what == What::Setting ? placementOf(floater, control, setting)
                                              : tabRowOf(floater, chain.empty() ? std::string() : chain.back());
        if (row >= 0)
        {
            const ssprefs::Placement& p = ssprefs::kPlacements[row];
            if (dedicatedArea(p.area))
            {
                t.path = std::string("Settings") + kSep + p.area;
                return t;
            }
            t.reveal = "row:" + std::to_string(row);
            t.path   = std::string("Settings") + kSep + ssprefs::place(p, kSep);
            return t;
        }
        // Not listed natively: a Settings floater whose own place is a view keeps it; else Settings searched.
        if (*destination && std::strncmp(destination, "area:", 5) != 0)
            return t;
        if (what == What::Setting && !label.empty())
            t.reveal = "query:" + label;
        t.path = "Settings";
        return t;
    }
    const ssroute::Route r = ssroute::route(floater, s);
    if (!r.native())
        return t;
    t.go     = Go::Native;
    t.kind   = r.kind;
    t.reveal = r.arg;
    // People's views by their classic panel names (sspeople::viewFromArg).
    if (what != What::Window && t.kind == "people" && !chain.empty())
        t.reveal = chain.back();
    return t;
}
} // namespace sssearch
