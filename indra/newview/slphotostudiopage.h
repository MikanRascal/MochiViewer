/**
 * @file slphotostudiopage.h
 * @brief Photo Studio's native window (#1669): what one panel shows, as rows of widgets, and what the
 *        pointer and the keyboard did to them. Standard headers only: the view (slphotostudioview.cpp)
 *        presents these rows on the new interface kit and has no Photo Studio logic of its own; the pages
 *        (the section pages from slphotostudiocatalog.h, the Effects page, the Scopes page) fill them and
 *        act on what was done.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef SL_PHOTOSTUDIOPAGE_H
#define SL_PHOTOSTUDIOPAGE_H

#include <cstdint>
#include <string>
#include <vector>

namespace slps
{
// What a widget is. The values are the document's (slphotostudiodoc.h tests w.kind == n): never renumber.
enum WKind : int
{
    W_TEXT    = 0,  // a caption or a note (`label`); `lit` lights it (Find), `strong` is a sub-heading
    W_SLIDER  = 1,  // `label` (its own column, `labelW` dp; none when 0), the track at `fraction`, `value` as text
    W_SPINNER = 2,  // `label` (optional), `value` with step arrows
    W_CHECK   = 3,  // `label`, `on`
    W_COMBO   = 4,  // `value` (the chosen item's label), `items` (labels) and `chosen` for its list
    W_BUTTON  = 5,  // `label`; `icon` (a kit icon name) for a glyph button; `on` for a pressed look
    W_SWATCH  = 6,  // `colour` ("#rrggbb"); a press opens its R G B editor
    W_WHEEL   = 7,  // a colour wheel: `label`, the plot, `fraction` (master 0..1, none when `noMaster`),
                    // `fields` (R G B as text); `value` is the master as text
    W_PLOT    = 8,  // a live drawing (a curve, a scope): its mesh comes from Page::plot; the pointer goes to it
    W_MENU    = 9,  // a button with a list (`label`, `items`)
    W_FIELD   = 10, // a text field: `value` is its text, `label` its placeholder
};

// What a row is.
enum RKind : int
{
    R_LINE = 0,  // widgets left to right
    R_HEAD = 1,  // a section's header: `title`, `open` (its rows follow while open)
    R_ITEM = 2,  // a list row (the Effects page's techniques): widgets, `selected`; a press on it selects
};

struct Widget
{
    int kind = W_TEXT;
    std::string label, value, tip, icon, colour;
    std::vector<std::string> items;  // a combo's or a menu's item labels
    std::vector<std::string> fields; // a wheel's R G B
    int chosen = -1;                 // a combo's chosen item
    float fraction = 0.f;            // a slider's position, a wheel's master, 0..1
    float width = 0.f;               // dp; 0 with `fill`: takes what the row leaves
    float labelW = 0.f;              // a slider's / spinner's own label column, dp
    float height = 0.f;              // dp; 0: the row's
    bool fill = false;
    bool on = false, enabled = true, lit = false, strong = false, wrap = false, editable = false;
    bool noMaster = false;           // a wheel without a master slider
    bool operator==(const Widget& o) const
    {
        return kind == o.kind && label == o.label && value == o.value && tip == o.tip && icon == o.icon && colour == o.colour &&
               items == o.items && fields == o.fields && chosen == o.chosen && fraction == o.fraction && width == o.width &&
               labelW == o.labelW && height == o.height && fill == o.fill && on == o.on && enabled == o.enabled && lit == o.lit &&
               strong == o.strong && wrap == o.wrap && editable == o.editable && noMaster == o.noMaster;
    }
};

struct Row
{
    int kind = R_LINE;
    std::string title;      // a header's
    bool open = true;       // a header's
    bool selected = false;  // a list row's
    float height = 0.f;     // dp; 0: one line
    bool grow = false;      // takes a share of the room the pane has left (a scope's plot): `height` is its least
    std::vector<Widget> w;
    bool operator==(const Row& o) const
    {
        return kind == o.kind && title == o.title && open == o.open && selected == o.selected && height == o.height && grow == o.grow && w == o.w;
    }
};

// What was done to a widget (`row`, `widget` index into the page's last rows; `part` names the part of a
// composite: see Part).
enum Act : int
{
    A_PRESS = 0,    // a button, a check box, a header, a list row (widget -1), a swatch's reset
    A_FRACTION = 1, // a slider (or a wheel's master, part P_MASTER; a swatch's channel, part P_R..P_B) set to `fraction`;
                    // `dragging` while the button is held
    A_STEP = 2,     // a spinner's arrows, the wheel over a slider: `step` +1 / -1
    A_CHOOSE = 3,   // a combo's or a menu's item `index`
    A_TEXT = 4,     // a value typed into a slider, a spinner, a wheel's field (part P_R..P_B) or a text field: `text`;
                    // `submit` when Enter was pressed (a field: Find's next match)
    A_POINTER = 5,  // over a plot (or a wheel's face, part P_FACE): `x`, `y` 0..1 from its top left, `phase`
    A_RESET = 6,    // a wheel's reset
};
enum Part : int
{
    P_NONE = 0,
    P_FACE = 1,
    P_MASTER = 2,
    P_R = 3,
    P_G = 4,
    P_B = 5,
    P_MENU = 6, // A_CHOOSE from the page's context menu (Page::contextMenu)
};
enum Phase : int
{
    PH_DOWN = 0,   // the left button went down
    PH_MOVE = 1,   // ... and the pointer moved while it is held
    PH_UP = 2,     // ... and it was let go
    PH_DOUBLE = 3, // a double click
    PH_RIGHT = 4,  // the right button went down
    PH_HOVER = 5,  // the pointer moved with no button held
};
struct Action
{
    int act = A_PRESS;
    int row = -1, widget = -1, part = P_NONE;
    float fraction = 0.f;
    int step = 0, index = -1;
    std::string text;
    bool dragging = false, submit = false;
    float x = 0.f, y = 0.f;   // A_POINTER: 0..1 of the plot, from its top left
    float wDp = 0.f, hDp = 0.f; // ... the plot's size in dp
    int phase = PH_DOWN;
};

// A plot's drawing: triangles in dp from the plot's top left, colours 0..255, not premultiplied.
struct Vertex
{
    float x = 0.f, y = 0.f;
    std::uint8_t r = 255, g = 255, b = 255, a = 255;
};
struct Mesh
{
    std::vector<Vertex> vertices;
    std::vector<int> indices;
    bool operator==(const Mesh& o) const
    {
        if (indices != o.indices || vertices.size() != o.vertices.size())
            return false;
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            const Vertex &a = vertices[i], &b = o.vertices[i];
            if (a.x != b.x || a.y != b.y || a.r != b.r || a.g != b.g || a.b != b.b || a.a != b.a)
                return false;
        }
        return true;
    }
    void clear()
    {
        vertices.clear();
        indices.clear();
    }
    // A filled quad (a, b, c, d in order around it).
    void quad(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy, std::uint8_t r, std::uint8_t g,
              std::uint8_t b, std::uint8_t a)
    {
        const int base = int(vertices.size());
        vertices.push_back({ ax, ay, r, g, b, a });
        vertices.push_back({ bx, by, r, g, b, a });
        vertices.push_back({ cx, cy, r, g, b, a });
        vertices.push_back({ dx, dy, r, g, b, a });
        for (int i : { 0, 1, 2, 0, 2, 3 })
            indices.push_back(base + i);
    }
    void rect(float x0, float y0, float x1, float y1, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a)
    {
        quad(x0, y0, x1, y0, x1, y1, x0, y1, r, g, b, a);
    }
};

// One panel's content: a section page, the Effects page or the Scopes page.
class Page
{
public:
    virtual ~Page() = default;
    // The rows as they are now. Called at most a few times a second, and after every action: cheap, and the
    // same rows for the same state (the view compares them and rebuilds nothing when they are equal).
    virtual void rows(std::vector<Row>& out) = 0;
    virtual void act(const Action& a) = 0;
    // The mesh of the plot at (`row`, `widget`) for a plot `wDp` x `hDp` dp (a wheel's face too). False when it
    // has none. Called each time the view refreshes; return the same mesh for the same state.
    virtual bool plot(int row, int widget, float wDp, float hDp, Mesh& out) { return false; }
    // The pane's live plots changed since the last call (a scope's new sample): the view asks plot() again even
    // when the rows did not change. Cheap.
    virtual bool plotsChanged() { return false; }
    // Find: the row showing `key` (a setting) or the header of `section` (`key` empty) -- its section opened.
    // -1 when this page does not show it.
    virtual int reveal(const std::string& section, const std::string& key) { return -1; }
    // After an A_POINTER with PH_RIGHT: a menu to show at the pointer (true). Its choice comes back as
    // A_CHOOSE with part P_MENU, `index` the item, `row` / `widget` those of the right press.
    struct Menu
    {
        std::vector<std::string> items;
        std::vector<bool> checked;
    };
    virtual bool contextMenu(Menu& out) { return false; }
    // The pane stops showing this page (its section changed, the window closed). The page is destroyed after.
    virtual void hidden() {}
};
} // namespace slps

#endif // SL_PHOTOSTUDIOPAGE_H
