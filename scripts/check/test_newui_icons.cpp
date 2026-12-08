// #703 Tests for the new interface's one icon set (indra/newview/ssnewuiicons.h): which icon of the set
// each command of the tool grid draws. Every command has one (rule 10.6: no classic bitmap left).
#include "ssnewuiicons.h"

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
} // namespace

int main()
{
    using namespace ssicons;

    // The commands the boards give an icon (pins of boards 1 / 5, the side bar of board 5).
    expect(std::string(forCommand("speak")) == "NewUI_Speak_Icon", "speak: the microphone");
    expect(std::string(forCommand("inventory")) == "NewUI_Inventory_Icon", "inventory: the box");
    expect(std::string(forCommand("appearance")) == "NewUI_Appearance_Icon", "appearance: the shirt");
    expect(std::string(forCommand("favorite_wearables")) == "NewUI_Outfits_Icon", "outfits: the hanger");
    expect(std::string(forCommand("snapshot")) == "NewUI_Camera_Icon", "snapshot: the camera");
    expect(std::string(forCommand("map")) == "NewUI_Map_Icon", "map: the folded map");
    expect(std::string(forCommand("minimap")) == "NewUI_MiniMap_Icon", "mini-map: its own map");
    expect(std::string(forCommand("area_search")) == "NewUI_AreaSearch_Icon", "area search: the radar");
    expect(std::string(forCommand("gestures")) == "NewUI_Gestures_Icon", "gestures: the hand");
    expect(std::string(forCommand("places")) == "NewUI_Landmarks_Icon", "places: the flag of Landmarks");

    // The commands the boards do not show: drawn in the design's icon set appendix.
    expect(std::string(forCommand("scopes")) == "NewUI_Scopes_Icon", "scopes: the curve on its axes");
    expect(std::string(forCommand("stats")) == "NewUI_Statistics_Icon", "statistics: the bar chart");
    expect(std::string(forCommand("performance")) == "NewUI_Performance_Icon", "graphics speed: the gauge");
    expect(std::string(forCommand("reporter")) == "NewUI_Report_Icon", "report abuse: the alert");
    expect(std::string(forCommand("webbrowser")) == "NewUI_Browser_Icon", "web browser: the browser window");
    expect(std::string(forCommand("view")) == "NewUI_View_Icon", "camera controls: the eye");
    expect(std::string(forCommand("ao")) == "NewUI_Animation_Icon", "AO: the walking figure");
    expect(std::string(forCommand("lightbox")) == "NewUI_PhotoStudio_Icon", "Photo Studio: the aperture");
    expect(std::string(forCommand("360capture")) == "NewUI_Capture360_Icon", "360 snapshot: the orbit");
    expect(std::string(forCommand("avatar_align")) == "NewUI_Alignment_Icon", "avatar alignment: the figure between guides");

    // A command that is the same thing as an icon of the set shares it.
    expect(std::string(forCommand("aboutland")) == "NewUI_Place_Icon", "about land: the place");
    expect(std::string(forCommand("move")) == "NewUI_Movement_Icon", "walk / run / fly: Movement");
    expect(std::string(forCommand("profile")) == "NewUI_Person_Icon", "profile: the person");
    expect(std::string(forCommand("regiontracker")) == "NewUI_Region_Icon", "region tracker: the region");
    expect(std::string(forCommand("snapshottodisk")) == "NewUI_Download_Icon", "snapshot to disk: Save to disk");

    // A name that is no command (one added later, before it gets its icon): "" keeps its classic icon.
    expect(std::string(forCommand("no_such_command")).empty(), "unknown command: nothing");
    expect(std::string(forCommand("")).empty(), "empty name: nothing");
    expect(std::string(forCommand("Speak")).empty(), "names are exact, lower case as in commands.xml");

    // Every name the table gives is a texture of the set: NewUI_<Name>_Icon.
    for (const Entry& e : kCommandIcons)
    {
        const std::string n = e.texture;
        expect(n.rfind("NewUI_", 0) == 0 && n.size() > 11 && n.compare(n.size() - 5, 5, "_Icon") == 0,
               "every mapped texture is NewUI_<Name>_Icon");
        expect(e.command[0] != '\0', "every row names a command");
    }
    // No command twice.
    for (const Entry& a : kCommandIcons)
        for (const Entry& b : kCommandIcons)
            expect(&a == &b || std::strcmp(a.command, b.command) != 0, "a command has one icon");

    if (gFailures)
        return 1;
    std::printf("newui icons: ok\n");
    return 0;
}
