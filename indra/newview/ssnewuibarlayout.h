// #703 The new interface's top bar (boards 1 and 13, decision 1, rules 1.4, 7.13, 8.3): where its
// parts go, pure and host-tested (scripts/check/test_newui_bar_layout.cpp, the newui-bar check).
//
// The top bar in its default style, Fit to content: three pills with the world between them. The left
// pill at the window's left edge (the Menu button, the place chip with Home and the star, the top bar's
// pins: Map and Upload by default), the status area at the right edge, and the command field, itself
// the centre pill, on the window's centre line whatever the side pills' widths (rule 8.3). The pills
// sit kEdge from the window's edges (board 1: 4 dp); the field is 360 dp (board 1) and keeps kGap
// clear of either side pill.
//
// On a narrow window (or a large UI scale) the bar gives way in decision 1's order:
//   0. the field shrinks, down to kFieldMin (its hint and its key still fit; the owner's ruling of
//      2026-11-22, kept from the first build);
//   1. the place name narrows (ellipsis), down to kPlaceMin;
//   2. the status parts fold, all but the clock and the L$ (decision 1: "The clock and L$ never fold"),
//      the off-by-default ones first: bandwidth, ping and loss, the parcel, then gestures, camera
//      presets, graphics presets, media, volume, and the frame rate last;
//   3. the pins drop their names (each keeps its icon);
//   4. the field becomes its icon, on the centre line, or between the pills when the centre is taken;
//   5. last, the status area moves under the top bar (over it at the bottom edge); its parts show
//      again there while its own row has room.
// Steps 1 and 2 each serve one side: they are taken only as far as that side is in the field's way
// (a short place name is never ellipsised for room the status area needs). The steps are cumulative:
// as the window narrows nothing given way comes back. All lengths in dp (UI units). Standard headers
// and ssnewuimenunav.h (itself standard headers only).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "ssnewuimenunav.h"

namespace ssbar
{
constexpr float kBarH      = 28.f;  // a pill's height (the kit's $barH)
constexpr float kEdge      = 4.f;   // the pills from the window's edges (board 1)
constexpr float kGap       = 8.f;   // the field from either side pill (board 1)
constexpr float kFieldMax  = 360.f; // the field (board 1)
constexpr float kFieldMin  = 260.f; // narrower than this, the sides give way (the hint and the key fit)
constexpr float kFieldIcon = 28.f;  // the field as its icon
constexpr float kPlaceMin  = 120.f; // the place name narrows to this, no further
// The status parts that fold, in folding order: bandwidth, ping and loss, parcel, gestures, camera
// presets, graphics presets, media, volume, frame rate (never the clock or the L$).
constexpr int   kParts     = 9;

// The bar's measures with nothing given way (dp).
struct Bar
{
    float windowW   = 0.f;
    float left      = 0.f;  // the left pill with the pins' names and the place's whole name
    float leftSaved = 0.f;  // what dropping the pins' names gives back
    float placeText = 0.f;  // the place name's whole width (within `left`)
    float right     = 0.f;  // the status area with every switched-on optional part shown (0: none)
    float parts[kParts] = {}; // each folding part's width, in folding order (within `right`; 0 while off)
};

struct Fit
{
    float fieldX = 0.f, fieldW = 0.f; // the field's left edge (from the window's left edge) and width
    bool  pinNames    = true;         // the pins show their names
    bool  fieldIcon   = false;        // the field is its icon
    bool  statusBelow = false;        // the status area under the top bar
    float placeW      = 0.f;          // the place name's width (ellipsised below Bar::placeText)
    int   partsHidden = 0;            // the first this many folding parts are folded
    float leftW = 0.f, rightW = 0.f;  // the side pills as laid out (rightW 0 while the status area is under)
};

// A measure as given, or 0 when it is not a positive finite length: tested on the bits, since the
// Windows build's /fp:fast may fold `v == v` away (no "nan" anywhere).
inline float sane(float v)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof bits);
    if ((bits & 0x7f800000u) == 0x7f800000u) // inf or nan
        return 0.f;
    return v > 0.f && v < 1e6f ? v : 0.f;
}

// The strip the top bar covers, in the classic view's units (`barBottomDp` dp from the window's
// edge; `dipRatio` RmlUi pixels a dp, `density` RmlUi pixels a classic unit), rounded up so not a
// pixel of a classic window's title bar goes under the bar; 0 for garbage, at most 200.
inline int reservedUnits(float barBottomDp, float dipRatio, float density)
{
    const float dp = sane(barBottomDp), r = sane(dipRatio), d = sane(density);
    if (dp <= 0.f || r <= 0.f || d <= 0.f)
        return 0;
    const float units = dp * r / d;
    const int whole = int(units);
    const int up = float(whole) < units ? whole + 1 : whole;
    return std::min(up, 200);
}

// The widest centred field clear of both pills (may be below kFieldMin, or negative).
inline float centredWidth(float windowW, float left, float right)
{
    return std::min(kFieldMax, 2.f * (windowW * 0.5f - kEdge - std::max(left, right) - kGap));
}

inline Fit fit(Bar b)
{
    // Nonsense measures (a pill not laid out yet) count as nothing.
    b.windowW   = sane(b.windowW);
    b.left      = sane(b.left);
    b.right     = sane(b.right);
    b.leftSaved = std::min(sane(b.leftSaved), b.left);
    b.placeText = std::min(sane(b.placeText), b.left);
    float partsSum = 0.f;
    int   lastOn   = 0; // folding stops after the last part that is on
    for (int i = 0; i < kParts; ++i)
    {
        b.parts[i] = b.right > 0.f ? sane(b.parts[i]) : 0.f;
        partsSum += b.parts[i];
        if (b.parts[i] > 0.f)
            lastOn = i + 1;
    }
    if (partsSum > b.right)
        for (float& p : b.parts)
            p = 0.f, lastOn = 0;

    Fit         f;
    float       left = b.left, right = b.right;
    const float placeMin = std::min(b.placeText, kPlaceMin);
    f.placeW             = b.placeText;
    auto narrowPlace = [&](float need)
    {
        const float cut = std::clamp(need, 0.f, f.placeW - placeMin);
        f.placeW -= cut;
        left -= cut;
    };
    auto hideParts = [&](auto more)
    {
        while (f.partsHidden < lastOn && more())
            right -= b.parts[f.partsHidden++];
    };
    const auto fieldFits = [&] { return centredWidth(b.windowW, left, right) >= kFieldMin; };

    if (!fieldFits())
    {
        // Each side as far in as a field at its narrowest allows.
        const float limit = b.windowW * 0.5f - kFieldMin * 0.5f - kGap - kEdge;
        narrowPlace(left - limit);
        hideParts([&] { return right > limit; });
        if (!fieldFits())
        {
            f.pinNames = false;
            left -= b.leftSaved;
        }
    }
    if (fieldFits())
    {
        f.fieldW = centredWidth(b.windowW, left, right);
        f.fieldX = b.windowW * 0.5f - f.fieldW * 0.5f;
        f.leftW  = left;
        f.rightW = right;
        return f;
    }

    // The icon: the sides share what is left of the window.
    f.fieldIcon      = true;
    f.fieldW         = kFieldIcon;
    const float room = b.windowW - 2.f * (kEdge + kGap) - kFieldIcon;
    narrowPlace(left + right - room);
    hideParts([&] { return left + right > room; });
    if (left + right > room && b.right > 0.f)
    {
        // The status area under the top bar: its parts back while its own row has room.
        f.statusBelow = true;
        right         = 0.f;
        float shown   = b.right;
        f.partsHidden = 0;
        while (f.partsHidden < lastOn && shown > b.windowW - 2.f * kEdge)
            shown -= b.parts[f.partsHidden++];
    }
    const float leftEdge = kEdge + left, rightEdge = b.windowW - kEdge - right;
    float       x        = b.windowW * 0.5f - kFieldIcon * 0.5f;
    // The centre taken by a pill: in the middle of the room between them.
    if (x < leftEdge + kGap || x + kFieldIcon > rightEdge - kGap)
        x = (leftEdge + rightEdge) * 0.5f - kFieldIcon * 0.5f;
    f.fieldX = std::max(0.f, x);
    f.leftW  = std::max(0.f, left);
    f.rightW = std::max(0.f, right);
    return f;
}

// ---- the upload list (board 13, decision 1) ----
// The upload list is the classic Upload menu (menu_viewer.xml, Build › Upload) as it is: every item it
// shows, in its order, with its own label (the fee filled in by its own Upload.CalculateCosts callback,
// "Sound (L$10)", the trailing "..." dropped: every row opens a file picker), greyed while its enable callback says so, and its separators (none leading,
// trailing or doubled). Nothing is listed by name here, so an upload added to the classic menu shows
// in the new interface too (the newui-upload check). `items` is the menu's items as their callbacks
// left them (ssnewui.cpp refreshNavigation; the lab and the check read menu_viewer.xml).
struct UploadRow
{
    std::string label;      // the classic label, outer whitespace trimmed (a line: empty)
    int         source = -1; // the classic item it runs (its index in `items`); a line: -1
    bool        line = false, enabled = true;
};
inline std::vector<UploadRow> uploadRows(const std::vector<ssmenu::TreeItem>& items)
{
    std::vector<UploadRow> rows;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const ssmenu::TreeItem& t = items[i];
        if (!t.visible)
            continue;
        if (t.type == ssmenu::TreeItem::Type::Separator)
        {
            if (!rows.empty() && !rows.back().line)
            {
                UploadRow r;
                r.line    = true;
                r.enabled = false;
                rows.push_back(std::move(r));
            }
            continue;
        }
        // a tear-off and the like are no rows (the classic Upload menu has no submenu)
        if (t.type != ssmenu::TreeItem::Type::Call && t.type != ssmenu::TreeItem::Type::Check)
            continue;
        if (ssmenu::indexLabel(t.label).empty())
            continue;
        const size_t b = t.label.find_first_not_of(" \t\r\n"), e = t.label.find_last_not_of(" \t\r\n");
        UploadRow    r;
        r.label   = t.label.substr(b, e - b + 1);
        // Every row opens a file picker, so the classic "..." (or "\u2026") that says "a dialog follows"
        // says nothing here: dropped from the end of the label (the owner, 2026-11-29); the classic menu keeps it.
        for (const std::string_view dots : { std::string_view("..."), std::string_view("\xe2\x80\xa6") })
            if (r.label.size() > dots.size() && r.label.compare(r.label.size() - dots.size(), dots.size(), dots) == 0)
            {
                r.label.erase(r.label.size() - dots.size());
                r.label.erase(r.label.find_last_not_of(" \t") + 1);
                break;
            }
        r.source  = int(i);
        r.enabled = t.enabled;
        rows.push_back(std::move(r));
    }
    while (!rows.empty() && rows.back().line)
        rows.pop_back();
    return rows;
}

// ---- the upload list at a pin bar's pin (final review A-M7) ----
enum class Side
{
    Top,
    Bottom,
    Left,
    Right
};
struct Rect
{
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f; // dp from the window's top left
};
struct PopAt
{
    float left       = kEdge; // the list's left edge (dp)
    float y          = kEdge; // its top edge, or (fromBottom) its bottom edge's distance from the window's bottom
    bool  fromBottom = false;
};
// The upload list (`listW` wide) opened from a pin on the bar at `edge`: on the bar's inner side of the
// pin, 4 dp from it. Over a bottom pin and under a top one its rows start under the pin's (the list's
// 1 + 6 dp inset and the row's 8 dp: 15 dp left of the pin); beside a side pin level with it, from its
// top in the window's upper half, up from its bottom in the lower half. Always on the window.
inline PopAt uploadAt(Side edge, Rect pin, float windowW, float windowH, float listW)
{
    windowW = sane(windowW);
    windowH = sane(windowH);
    listW   = sane(listW);
    pin.x = sane(pin.x);
    pin.y = sane(pin.y);
    pin.w = sane(pin.w);
    pin.h = sane(pin.h);
    PopAt at;
    float left = pin.x - 15.f;
    if (edge == Side::Left)
        left = pin.x + pin.w + 4.f;
    else if (edge == Side::Right)
        left = pin.x - 4.f - listW;
    at.left = std::clamp(left, kEdge, std::max(kEdge, windowW - listW - kEdge));
    switch (edge)
    {
        case Side::Top:
            at.y = pin.y + pin.h + 4.f;
            break;
        case Side::Bottom:
            at.fromBottom = true;
            at.y          = std::max(0.f, windowH - pin.y + 4.f);
            break;
        case Side::Left:
        case Side::Right:
            at.fromBottom = pin.y + pin.h * 0.5f > windowH * 0.5f;
            at.y          = at.fromBottom ? std::max(0.f, windowH - pin.y - pin.h) : pin.y;
            break;
    }
    return at;
}

// The bottom pin bar's floor (dp above the window's bottom edge; final review A-M2): with the top bar at
// the bottom edge it sits on the bar and its gap, and on the status row too while that row stands over
// the bar (a narrow window: `statusBelow`, a bar's height and `rowGapDp` more); at the top, the edge.
inline int pinFloorDp(bool atBottom, bool statusBelow, int barDp, int topGapDp, int rowGapDp)
{
    if (!atBottom)
        return 0;
    return barDp + topGapDp + (statusBelow ? barDp + rowGapDp : 0);
}

// ---- words on the bar ----
// A key binding as the board's keycap writes it: "Ctrl+K" -> "Ctrl K" (a '+' key stays).
inline std::string keycap(const std::string& binding)
{
    std::string out = binding;
    for (size_t i = 0; i + 1 < out.size(); ++i)
        if (out[i] == '+')
            out[i] = ' ';
    return out;
}

// The Menu button's tip: "Menu (F10)" with its binding (decision 1).
inline std::string menuTip(const std::string& binding)
{
    return binding.empty() ? std::string("Menu") : "Menu (" + binding + ")";
}

// The place chip's text (board 1): "Starfall Isle · Tower Loft", the region then the parcel.
inline std::string placeName(const std::string& region, const std::string& parcel)
{
    if (parcel.empty() || parcel == region)
        return region;
    return region + " \xc2\xb7 " + parcel;
}
} // namespace ssbar
