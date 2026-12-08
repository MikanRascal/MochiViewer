// One replacement decision for all Settings entry points. Internal legacy IDs stay aliases.
#pragma once
#include <string_view>
namespace ssprefs {
inline const char* settingsDestination(std::string_view name)
{
    if (name == "preferences" || name == "settings") return "";
    if (name == "prefs_graphics_advanced") return "area:Graphics";
    if (name == "prefs_view_advanced") return "group:Camera and movement|Camera offset";   // its tab, Camera position
    if (name == "prefs_proxy") return "group:Network and updates|Proxy";
    if (name == "performance") return "perf:Overview";
    if (name == "stats") return "perf:Frame pacing";
    if (name == "scene_load_stats") return "perf:Streaming / loading";
    if (name == "lagmeter") return "perf:Lag diagnostics";
    if (name == "about" || name == "sl_about") return "area:About Slipstream";
    if (name == "settings_debug") return "area:Debug settings";
    if (name == "report_bug") return "group:Report a problem|Report a problem";
    if (name == "sl_telemetry") return "group:Report a problem|Usage statistics";
    return nullptr;
}
}
