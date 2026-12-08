/**
 * @file ssnewuiicons.h
 * @brief The new interface's one icon set: which icon of the set a tool grid command draws.
 *
 * Standard library only, so the rules are tested on the host (scripts/check/test_newui_icons.cpp).
 *
 * The set is the line icons drawn in the design (24-unit grid, round caps and joins, rule 10.6): on the
 * boards and in the appendix "The icon set" of doc/design/mockups.html. They are skin textures named
 * NewUI_<Name>_Icon (phosphor/newui-<name>.svg, a PNG fallback), made by scripts/ui/newui_board_icons.py
 * from that page, which also keeps the table of what each is for. Every command of
 * app_settings/commands.xml has a row here (the newui-icons check holds that); a command added later
 * keeps its classic icon until it gets one.
 */
#pragma once

#include <cstring>

namespace ssicons
{
struct Entry
{
    const char* command; // the command's name in app_settings/commands.xml
    const char* texture; // the set's icon for it
};

// The tool grid and the pins. First the commands the boards draw (boards 1, 5; the pins' menus).
inline constexpr Entry kCommandIcons[] = {
    { "speak", "NewUI_Speak_Icon" },
    { "inventory", "NewUI_Inventory_Icon" },
    { "appearance", "NewUI_Appearance_Icon" },
    { "favorite_wearables", "NewUI_Outfits_Icon" },
    { "snapshot", "NewUI_Camera_Icon" },
    { "map", "NewUI_Map_Icon" },
    { "minimap", "NewUI_MiniMap_Icon" },
    { "area_search", "NewUI_AreaSearch_Icon" },
    { "gestures", "NewUI_Gestures_Icon" },
    { "places", "NewUI_Landmarks_Icon" },
    { "people", "NewUI_Contacts_Icon" },
    { "chat", "NewUI_Chat_Icon" },
    { "preferences", "NewUI_Settings_Icon" },
    { "search", "NewUI_Search_Icon" },
    { "quick_prefs", "NewUI_GraphicsPresets_Icon" },
    { "teleport_history", "NewUI_Recent_Icon" },
    { "build", "NewUI_Object_Icon" },
    // The same thing as an icon the boards draw: the command opens what that icon stands for.
    { "aboutland", "NewUI_Place_Icon" },        // About land: the place (the place chip's icon)
    { "move", "NewUI_Movement_Icon" },          // Walk / run / fly: Movement
    { "profile", "NewUI_Person_Icon" },         // your profile: a person
    { "regiontracker", "NewUI_Region_Icon" },   // regions and their state: a region
    { "snapshottodisk", "NewUI_Download_Icon" }, // a picture straight to disk: Save to disk
    // Drawn in the appendix for the commands no board shows.
    { "avatar", "NewUI_Avatar_Icon" },
    { "compass", "NewUI_Compass_Icon" },
    { "debug", "NewUI_Debug_Icon" },
    { "destinations", "NewUI_Destinations_Icon" },
    { "weather", "NewUI_Weather_Icon" },
    { "ao", "NewUI_Animation_Icon" },
    { "radar", "NewUI_Radar_Icon" },
    { "group_titles", "NewUI_Tag_Icon" },
    { "howto", "NewUI_Guidebook_Icon" },
    { "local_assets", "NewUI_File_Icon" },
    { "marketplace", "NewUI_Marketplace_Icon" },
    { "marketplacelistings", "NewUI_Shop_Icon" },
    { "personal_lighting", "NewUI_Lighting_Icon" },
    { "picks", "NewUI_Picks_Icon" },
    { "poser", "NewUI_Pose_Icon" },
    { "scripts", "NewUI_Scripts_Icon" },
    { "stats", "NewUI_Statistics_Icon" },
    { "view", "NewUI_View_Icon" },
    { "reporter", "NewUI_Report_Icon" },
    { "gridstatus", "NewUI_GridStatus_Icon" },
    { "myenvironments", "NewUI_Environments_Icon" },
    { "360capture", "NewUI_Capture360_Icon" },
    { "lightbox", "NewUI_PhotoStudio_Icon" },
    { "video_studio", "NewUI_VideoStudio_Icon" },
    { "scopes", "NewUI_Scopes_Icon" },
    { "recorder", "NewUI_Recorder_Icon" },
    { "performance", "NewUI_Performance_Icon" },
    { "webbrowser", "NewUI_Browser_Icon" },
    { "avatar_align", "NewUI_Alignment_Icon" },
    { "face_nearest_avatar", "NewUI_FaceNearest_Icon" },
};

// The set's icon for a command, or "" for a name the table does not have (its classic icon stays).
inline const char* forCommand(const char* name)
{
    if (!name)
        return "";
    for (const Entry& e : kCommandIcons)
        if (std::strcmp(e.command, name) == 0)
            return e.texture;
    return "";
}
} // namespace ssicons
