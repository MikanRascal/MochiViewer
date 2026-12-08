// #703 The new interface's pin bars (decision 2, rule 1.8; boards 1, 1b, 5, 5b), grown from the tool
// grid: the pins of the left, bottom and right edges (ssnewuipinbar.h), and the pin model of the top
// bar, whose pins ssnewui.cpp draws (UINewTopPins mirrors its ids for the session).
//
// Which pins: UINewPins (per account, the top bar's ids included; the old global UINewTopPins went once to
// the first account that loaded after they became per account; loading never takes a pin off a bar). The first start gets Speak, Inventory, Appearance and Snapshot,
// or, when the person's classic toolbars were customised, those toolbars edge for edge (the top
// toolbar's join the top bar's pins once). Garbage saved pins load the defaults and stay as they are
// until a pin changes. Pinned inventory items stay on the classic toolbars (their handlers need the
// classic button). A pin is a toolbar command, run exactly as a classic toolbar button runs it (its
// execute function while its enable function allows it, press / release for a command with a stop
// function: Speak, its running state lit), or a Menu item, a window or a native window from the
// command index (run as the command surface runs it).
//
// The bars: the bottom bar 28 dp, icon and name; a side bar 44 dp, icons only (its names on
// pointing), its pins centred along the edge. Each bar has a names switch and a style: Fit to content
// (the default: one rounded surface round its pins), Full width (the strip along the edge; the side
// and bottom strips meet as one L) or No background (each pin its own pill). When the pins do not
// fit, the last slot is "more", a list of the rest. The Add slot ("+ Add", "+") shows at a bar's end
// while the pointer is on it and opens the command surface to pin something there.
//
// When they show: in world (not before login) with the new interface (UIRenderer 2), whose bars
// replace the classic toolbars (they are hidden while it runs). Camera mode hides them with the rest of
// the interface (the RmlUi host suspends every other document). A bar with no pins is not shown.
//
// Folding (sswin::PullUp): with Auto-hide bars on (UINewAutoHideBars, the default) each bar rests as
// its edge tab, 88 x 12 dp (12 x 88 on a side); a 150 ms rest on the tab brings it out over the world
// beside its tab, and it folds 300 ms after the pointer has left the bar and the tab (never while a pin
// is held or its menu is open). A click on the tab keeps it open (the bottom bar's UINewToolGridLocked,
// a side bar's own flag in UINewPins), and the grip on its inner edge, shown while the pointer is on
// it, folds it again. Off, every bar is out with no tab and no grip; the kept flags stay.
//
// The right-click menu (board 1b) on a pin, or on a bar's empty space: Move this pin to (Top bar,
// Left edge, Bottom edge, Right edge), Open panel on pointing (a pin that opens a panel: a 150 ms rest
// on the pin opens it, it goes 300 ms after the pointer left the pin and the panel, a click keeps it),
// Move this bar to (Left, Bottom, Right edge; onto a bar there: merged), Show names on this bar, Bar
// style (Full width, Fit to content, No background; Apply to all bars), Keep this bar open (while
// Auto-hide bars is on), Unpin. The top bar's pins have the same menu (no Move this bar to, no Keep
// this bar open: it is always shown).
//
// Drag and drop (task 11, decision 2, rules 1.8 and 7.13, board 5; the rules in ssnewuipindrag.h): a
// left press on a pin (a top bar pin too), on a bar's own space or on its grip becomes a drag past
// 3 dp; a held pin (Speak) never does. While dragging, the bars that can take it light up (the one
// under the pointer most; a folded bar as its tab, which does not open while the button is held), an
// empty edge shows the outline of the bar it would get, a gap opens where the pin will land and the
// pin follows the pointer as a chip; a whole bar dropped on an occupied edge merges (a hint says so).
// Let go on a lit target: the same moves as the menu. Elsewhere, Esc, the capture lost or mouselook:
// nothing moves, and the release is not a click.
//
// The first time, a hint above the bottom tab says where the buttons are (eight seconds; the command
// surface's "Show where my buttons are" shows it again).
//
// Stand up / Stop flying (decision 5, board 1; rules in ssnewuistand.h): while the avatar sits or
// flies (as the classic LLPanelStandStopFlying, hidden with the classic bottom chrome, would show
// its button), a pill at the bottom centre 8 dp above the folded tab, riding up with the bottom bar 8 dp
// above it while it is out, with the bar's own slide. It runs the classic button's action (RLVa's
// refusal to stand included; greyed with the reason while it would refuse) and hides in mouselook.
// The pointer on it keeps an open bar out, never opens it. The document shows for the pill alone
// when no bar has pins. The People pin opens the native People; the Conversations pin the native chat;
// the Inventory pin the classic Inventory
// (ssnewuiwindowroute.h).
#pragma once

#include "ssnewuiwindowdock.h"

#include <functional>
#include <string>
#include <vector>

namespace Rml
{
class Context;
class ElementDocument;
}

class SSNewUITools
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;

    static SSNewUITools& instance();
    bool start(Rml::Context* context, const DocumentLoader& load);
    void stop();
    bool active() const;
    // `floorDp`: the bottom bar's edge, dp above the window's bottom edge (0, or the top bar's top when
    // the top bar is at the bottom); `topDp`: what the top bar takes at the top (0 when it is at the
    // bottom); `density`: pixels per UI unit. True when the document changed.
    bool sync(int floorDp, int topDp, float density);
    bool ownsDocument(const Rml::ElementDocument* doc) const;
    // Any mouse button released anywhere: a held command (push to talk) is let go.
    void releaseHeld();
    bool holding() const;
    // The pointer is on the Stand up / Stop flying pill: every press, the wheel and the tooltip stay
    // on it (the pill takes the left button through RmlUi; the rest go nowhere).
    bool overStand() const;
    // A right press over the document (the pointer moved there first; `xPx` / `yPx` where, in the
    // RmlUi context's pixels from its top left): on a pin or a bar its menu (board 1b), on a tab or
    // the hint nothing; true when the press is the bars' (never the world's menu through them).
    // False over the Stand up pill or nothing of the document.
    bool rightPress(float xPx, float yPx);

    // The top bar's part of the pin model (ssnewui.cpp draws the bar): its names switch, its style
    // (sspin::Style as int: 0 Fit to content, 1 Full width, 2 No background), the right-click menu on
    // its pin `pinId` ("": the bar's own space) at `xDp` / `yDp` from the window's top left, and a
    // toolbar command pinned there: its name and icon (an llimage decorator), run on a click (one
    // with a stop function, Speak, toggles there).
    bool topNames() const;
    int  topStyle() const;
    void topMenu(const std::string& pinId, int xDp, int yDp);
    bool describe(const std::string& id, std::string& label, std::string& icon) const;
    void runPin(const std::string& id);
    // A press on a top bar pin: a command with a stop function (Speak) is held as on a pin bar, and
    // any release, the capture lost or the bar gone lets it go (releaseHeld).
    void pressPin(const std::string& id);
    // A click on the top bar pin `id` whose panel came out on pointing: kept open, where it lives;
    // true when it was (the click then runs nothing).
    bool clickPointed(const std::string& id);
    // Each frame: the top bar's pin under the pointer ("" none), where it is and the bar's inner edge
    // (its bottom; its top while the bar is at the bottom, `above`), dp from the window's top left,
    // for Open panel on pointing.
    void topPointer(const std::string& pinId, float xDp, float yDp, float wDp, float hDp, float barEdgeDp, bool above);
    // What the bottom pin bar takes from the world view's edge (rule 2.4): Full width and out for
    // good (kept, or Auto-hide bars off), dp from the window's bottom; 0 otherwise.
    int bottomStripDp() const;
    // How far above the window's bottom edge the bottom pin bar reaches while out for good (kept, or
    // Auto-hide bars off), its rows included (decision 17), dp; 0 while folded, peeking or empty. Classic
    // windows keep above it (LLFloaterView::setReservedEdges).
    int bottomReachDp() const;
    // What the right pin bar takes from the right edge while it is out for good (kept, or Auto-hide bars
    // off): its edge gap and its width, dp; 0 while it is folded, peeking or empty. The card column keeps
    // clear of it (ssnewuinotices.h).
    int rightBarDp() const;
    // What a docked panel keeps clear of (task 17a, ssnewuiwindowdock.h), as laid out last frame, dp from
    // the window's top left: each bar out for good (a bar out by pointing passes over the panels), each
    // folded bar's tab with its 4 dp of grace, and the Stand up pill, with the edge each belongs to.
    std::vector<sswin::Clear> keepClear() const;
    // Pinning from the Menu and the command surface: `id` is on a pin bar (left, bottom, right);
    // togglePin unpins it wherever it is, or pins it at the end of `edge` (sspin::Edge as int; the top
    // bar is 0). False when nothing changed (no room, or not ready).
    bool pinnedOnBar(const std::string& id) const;
    // The id pinned anywhere that is `id` or opens the same window ("" when none; in-game round 1: one
    // pin per thing, sspin::pinnedAs); togglePin unpins that one.
    std::string pinnedAs(const std::string& id) const;
    bool togglePin(const std::string& id, int edge);
    // A bar's style (the Menu's Top bar style row), or every bar's (Apply to all bars).
    void setStyle(int edge, int style);
    void applyStyleToAll(int style);
    // Brings the bar out as if its tab were pointed at (the NewUI event API's "peek": tests without a pointer).
    void setPeek(bool on);
    // Reset the layout: the pin bars back to the defaults (the bottom bar's four), saved.
    void resetPins();
    // The first-login hint again (the command surface's "Show where my buttons are").
    void showHint();
    // The document again under new tokens (a theme switch); its model and state stay.
    bool reload(const DocumentLoader& load);

    // Drag and drop (task 11). A left press, after RmlUi had it (a held Speak is held by then): on a
    // pin, a pin bar's space or its grip, or on the top bar's pin `topPin` (""), at `xDp` / `yDp` from
    // the window's top left. True when it may become a drag: the caller holds the mouse until the
    // release and reports the pointer (pointerMove). pointerUp before RmlUi has the release (true: a
    // drop), releaseDone after it; a click that ends a drag is not a click (clickAllowed).
    bool pressAt(float xDp, float yDp, const std::string& topPin);
    bool pressing() const; // armed or dragging
    bool dragging() const;
    void pointerMove(float xDp, float yDp);
    bool pointerUp(float xDp, float yDp);
    void releaseDone();
    bool clickAllowed() const;
    // Esc, the capture lost: true when a drag was cancelled (nothing moves).
    bool cancelDrag();
    // Each frame from ssnewui.cpp: the top bar's pill with its pins (dp from the window's top left; w 0
    // none), and its shown pins' ids and centres along it.
    void topLayout(float xDp, float yDp, float wDp, float hDp, const std::vector<std::string>& ids, const std::vector<float>& centres);
    // What the top bar shows while a pin is dragged: lit (0, 1, 2 under the pointer), the pin lifted
    // from it (its id), the gap before the pin at `gapBefore` (ids.size(): at the end; -1 none) drawn
    // at the dragged pin's size (its label and icon), or the lifted slot as the gap.
    struct TopDrop
    {
        int         lit = 0, gapBefore = -1;
        bool        liftedIsGap = false;
        std::string lifted, label, icon;
        bool operator==(const TopDrop& o) const
        {
            return lit == o.lit && gapBefore == o.gapBefore && liftedIsGap == o.liftedIsGap && lifted == o.lifted && label == o.label && icon == o.icon;
        }
        bool operator!=(const TopDrop& o) const { return !(*this == o); }
    };
    TopDrop topDrop() const;
};
