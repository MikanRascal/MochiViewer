// #703 Tests for where a Ctrl+K result opens while the new interface runs (indra/newview/ssnewuisearchroute.h):
// the windows and settings that have a new-interface surface open it, the rest stay classic.
#include "ssnewuisearchroute.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
int rowOf(const char* owner, const char* name)
{
    for (size_t i = 0; i < std::size(ssprefs::kPlacements); ++i)
        if (std::strcmp(ssprefs::kPlacements[i].owner, owner) == 0 && std::strcmp(ssprefs::kPlacements[i].name, name) == 0 &&
            !ssprefs::kPlacements[i].hidden)
            return int(i);
    return -1;
}
} // namespace

int main()
{
    using namespace sssearch;
    using V = std::vector<std::string>;
    ssroute::State off;
    ssroute::State on;
    on.newUi = true;
    ssroute::State abandoned = on;
    abandoned.abandoned = true;

    // The classic interface (or the new one abandoned): every result opens as before.
    for (const ssroute::State* s : { &off, &abandoned })
    {
        expect(resolve(What::Window, "inventory", {}, "", "", *s).go == Go::Classic, "classic: Inventory window classic");
        expect(resolve(What::Window, "snapshot", {}, "", "", *s).go == Go::Classic, "classic: Snapshot classic");
        expect(resolve(What::Setting, "preferences", V{ "display" }, "DrawDistance", "RenderFarClip", *s).go == Go::Classic,
               "classic: a Preferences setting opens classic Preferences");
    }

    // Windows with a native panel open it (through the registry, as the bar's buttons do).
    const Target inv = resolve(What::Window, "inventory", {}, "", "", on);
    expect(inv.go == Go::Native && inv.kind == "inventory", "Inventory -> native Inventory");
    expect(resolve(What::Window, "people", {}, "", "", on).kind == "people", "People -> native People");
    expect(resolve(What::Window, "im_container", {}, "", "", on).kind == "chat", "Conversations -> native Chat");
    expect(resolve(What::Window, "nearby_chat", {}, "", "", on).reveal == "nearby", "Nearby chat -> native Chat on Nearby");
    expect(resolve(What::Window, "imcontacts", {}, "", "", on).reveal == "contacts", "Contacts -> native Chat's Contacts");
    expect(resolve(What::Window, "profile", {}, "", "", on).kind == "profile", "Profile -> native Profile");
    expect(resolve(What::Window, "legacy_profile", {}, "", "", on).kind == "profile", "legacy Profile -> native Profile");

    // Snapshot is camera mode (the bar's Snapshot button: SSCameraMode::toggleSnapshot).
    expect(resolve(What::Window, "snapshot", {}, "", "", on).go == Go::Camera, "Snapshot -> camera mode");

    // Every Settings floater opens the native Settings at its own place.
    const Target prefs = resolve(What::Window, "preferences", {}, "", "", on);
    expect(prefs.go == Go::Settings && prefs.kind == "preferences" && prefs.reveal.empty(), "Preferences -> native Settings");
    expect(resolve(What::Window, "prefs_graphics_advanced", {}, "", "", on).reveal == "area:Graphics",
           "Advanced graphics -> Settings' Graphics & Display");
    expect(resolve(What::Window, "performance", {}, "", "", on).reveal == "perf:Overview", "Performance -> Settings' Performance");
    expect(resolve(What::Window, "settings_debug", {}, "", "", on).reveal == "area:Debug settings", "Debug settings -> Settings' Debug");

    // A classic setting -> the native Settings' row for that control, its path the native one.
    const int draw = rowOf("preferences", "DrawDistance");
    expect(draw >= 0, "fixture: the catalog has Draw distance");
    const Target dd = resolve(What::Setting, "preferences", V{ "display" }, "DrawDistance", "RenderFarClip", on);
    expect(dd.go == Go::Settings && dd.reveal == "row:" + std::to_string(draw), "Draw distance -> its native Settings row");
    expect(dd.path == "Settings \xe2\x80\xba Graphics \xe2\x80\xba Display \xe2\x80\xba Display and frame rate", "Draw distance: native path");
    // A control with no name in the classic file: found by its setting.
    const Target bySetting = resolve(What::Setting, "preferences", V{ "display" }, "", "RenderFarClip", on);
    expect(bySetting.reveal == dd.reveal, "a nameless control -> its setting's row");
    // A control the native Settings does not list: Settings searched for its label.
    const Target unknown = resolve(What::Setting, "preferences", V{ "display" }, "no_such_control", "NoSuchSetting", on, "Fancy thing");
    expect(unknown.go == Go::Settings && unknown.reveal == "query:Fancy thing" && unknown.path == "Settings",
           "an unlisted setting -> Settings searched for it");
    // A setting of a Settings area with its own view (Performance): that view, never classic.
    const Target perf = resolve(What::Setting, "performance", {}, "something", "Something", on);
    expect(perf.go == Go::Settings && perf.reveal == "perf:Overview", "a Performance control -> Settings' Performance view");

    // A Preferences tab -> the native Settings at that tab's rows.
    const Target tab = resolve(What::Section, "preferences", V{ "display" }, "", "", on);
    expect(tab.go == Go::Settings && tab.reveal.compare(0, 4, "row:") == 0, "Preferences > Graphics -> its native Settings rows");
    expect(tab.path.compare(0, 8, "Settings") == 0 && tab.path.size() > 8, "Preferences > Graphics: native path");

    // A routed window's section opens the native panel (People's views by their classic names).
    const Target friends = resolve(What::Section, "people", V{ "panel_people", "friends_panel" }, "", "", on);
    expect(friends.go == Go::Native && friends.kind == "people" && friends.reveal == "friends_panel", "People > Friends -> native People's Friends");
    expect(resolve(What::Section, "inventory", V{ "x" }, "", "", on).kind == "inventory", "an Inventory section -> native Inventory");

    // No new-interface surface: classic (rule 11.4).
    for (const char* f : { "places", "world_map", "camera", "build", "search", "fs_radar", "beacons", "outfit_gallery" })
        expect(resolve(What::Window, f, {}, "", "", on).go == Go::Classic, "a window not rebuilt stays classic");

    if (gFailures)
        return 1;
    std::printf("search route: native windows, camera mode, Settings rows and classic fallbacks pass\n");
    return 0;
}
