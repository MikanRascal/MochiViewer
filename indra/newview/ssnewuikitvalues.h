// #703 The new interface's kit values (decision 11; rules 5.1, 5.2, 5.4): the weights, heights and
// radii the boards are drawn with, in dp (they follow the UI scale). The kit's token table
// (ssnewuikitstyle.cpp) is built from them, the controllers that place bars use the same numbers
// (ssnewui.cpp), and the newui-kit-values check tests them. Standard C++ only.
#pragma once

namespace sskit
{
// A rounded shape inside another: the outer radius minus the inset between them, never below
// square (rule 5.4, "nested corners are concentric").
constexpr int concentric(int outerRadius, int inset)
{
    return outerRadius > inset ? outerRadius - inset : 0;
}

// Type (rule 5.1): two weights, strong text semibold; four sizes.
constexpr int kWeightRegular = 400, kWeightStrong = 600;
constexpr int kFontCaption = 11, kFontBody = 13, kFontTitle = 15, kFontDisplay = 20;

// The blur behind a surface (decision 11, rule 10.2), where the target runs it.
constexpr int kBlurDp = 12;

// Heights (rule 5.2): a chip 20, a control and a dense row 22, a row, the bar and a tab 28.
constexpr int kChipDp = 20, kControlDp = 22, kDenseRowDp = 22, kRowDp = 28, kBarDp = 28, kTabDp = 28;

// Radii by role (rule 5.4): rows and controls 6, popovers and menus 14, panels and cards 16; a
// pill is half its height.
constexpr int kRadiusControl = 6, kRadiusPopover = 14, kRadiusPanel = 16;
constexpr int kRadiusPill        = kBarDp / 2;     // the bar, a bar-high pill (14)
constexpr int kRadiusControlPill = kControlDp / 2; // a control-high pill (11): camera mode's chips, the status parts
constexpr int kRadiusChip        = kChipDp / 2;    // a chip (10)

// The insets of nested shapes: a control in the bar (its 1 dp border and 2 dp padding), a row in a
// menu, a
// segment in a segmented control, a control in a panel or card.
constexpr int kBarInsetDp = (kBarDp - kControlDp) / 2, kMenuInsetDp = 6, kSegmentInsetDp = 2, kPanelInsetDp = 10;
constexpr int kRadiusInBar   = concentric(kRadiusPill, kBarInsetDp);        // 11
constexpr int kRadiusMenuRow = concentric(kRadiusPopover, kMenuInsetDp);    // 8
constexpr int kRadiusSegment = concentric(kRadiusControl, kSegmentInsetDp); // 4
constexpr int kRadiusInPanel = concentric(kRadiusPanel, kPanelInsetDp);     // 6
// A field with a button inside it (.infield / .fbtn: a link's address and Copy, an attachment and Keep, a search
// and its clear): the field a row high, the button a control high, inset the same on every side, its corners
// concentric with the field's.
constexpr int kFieldDp       = kRowDp;
constexpr int kFieldInsetDp  = (kFieldDp - kControlDp) / 2;                  // 3
constexpr int kRadiusInField = concentric(kRadiusControl, kFieldInsetDp);     // 3

// Camera mode keeps the radii board 11 was drawn from until camera mode is redrawn (decision 11):
// its value cells, bar buttons, quick tiles, readout and the tip card, and the tool grid's cells
// until the pin bar replaces it.
constexpr int kRadiusCamera = 10;
} // namespace sskit
