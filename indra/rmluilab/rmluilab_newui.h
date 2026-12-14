// #703 slrmluilab --newui: the new interface's documents (ssnewuidocs.h) over sample data, for
// review renders without the viewer (see rmluilab_newui.cpp).
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace Rml
{
class Context;
class ElementDocument;
}

struct LabScene
{
    std::string              name, world; // world: checker | light | dark
    std::vector<std::string> rmls;        // themed documents, shown together
    // After the documents load and before the first frame: sample state, placement.
    std::function<void(Rml::Context*, const std::vector<Rml::ElementDocument*>&)> prepare;
};

// The llimage() decorator's stand-in: "llimage(<name> [solid])" draws <icons>/<name>.png (solid,
// tinted by image-color) or <icons>/<name>.color.png (scale). Register after Rml::Initialise.
void labRegisterImageDecorator(const std::string& icons);
// The sample data models (bar, palette, tools, chat, people, inv) on `context`, and the scenes: every
// document of the new interface in both themes over light and dark worlds.
std::vector<LabScene> labNewUIScenes(Rml::Context* context);
// The status bar's scenes (rmluilab_newui_status.cpp): its models ("status", "smenu") bound on
// `context`, the bar in both themes, its warning states, its menus.
std::vector<LabScene> labNewUIStatusScenes(Rml::Context* context);

// The top bar placed as the viewer places it (ssnewui.cpp fitBar): its pills at `topDp`, the field
// through ssbar::fit, the status area on the line or under it. Returns the fit.
namespace ssbar { struct Fit; }
ssbar::Fit labPlaceTopBar(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, float topDp);
// The status area's board 1 sample (rmluilab_newui_status.cpp): calm readings, the default parts.
void labStatusBoard1();
// The scene's status parts with the first `hidden` folded, in the viewer's folding order (below 0: take
// the scene's parts as they are now as the unfolded set).
void labStatusFold(int hidden);
// The top bar's upload list open under the Upload pin (board 13), or closed: the classic Upload
// menu's rows (menu_viewer.xml through ssbar::uploadRows); `separatorAfter` >= 0 adds a classic
// separator after that item (the line's render).
void labTopBarUploadList(Rml::Context* context, const std::vector<Rml::ElementDocument*>& docs, bool open, int separatorAfter = -1);

// CPU fixture: exercise retained row/markup DOM on one bounded synthetic append.
void labAppendSyntheticChatMessage();
// #1668 Video Studio's overlay (newview/slvideostudiodoc.h) over sample data: one scene per tab with the
// transport bar, a recording, and the Track tab in the light theme (rmluilab_studio.cpp).
std::vector<LabScene> labVideoStudioScenes(Rml::Context* context);
