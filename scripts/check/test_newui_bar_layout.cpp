// Tests for indra/newview/ssnewuibarlayout.h: the new interface's top bar (#703, boards 1 and 13,
// decision 1). Three pills in Fit to content: the left pill at the window's left edge, the status area
// at its right edge, the command field on the window's centre line whatever the sides' widths. On a
// narrow window the bar gives way in decision 1's order: the field shrinks to its narrowest, the place
// name narrows, the status parts fold (all but the clock and the L$), the pins drop their names, the field becomes its icon,
// and last the status area moves under the top bar. Also the upload list's rows (the classic menu's), the field's
// keycap, the Menu button's tip and the place chip's text.
// Built and run by scripts/check/checks/newui_bar.py.
#include "ssnewuibarlayout.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static bool near(float a, float b, float eps = 0.5f) { return std::fabs(a - b) <= eps; }

// Board 1 at the boards' 1280 dp: the left pill 411 dp (Menu, the place chip with a 150 dp name, Map,
// Upload; the two names 70 dp), the status area 329 dp with no off-by-default part on: its folding
// parts gestures, camera and graphics presets, media and volume 22 dp each, the frame rate 44 (the L$
// chip and the clock, never folding, are the rest).
enum { kBandwidth, kNet, kParcel, kGestures, kCamera, kGraphics, kMedia, kVolume, kFps };
static ssbar::Bar board1(float windowW)
{
    ssbar::Bar b;
    b.windowW   = windowW;
    b.left      = 411.f;
    b.leftSaved = 70.f;
    b.placeText = 150.f;
    b.right     = 329.f;
    for (int i : { kGestures, kCamera, kGraphics, kMedia, kVolume })
        b.parts[i] = 22.f;
    b.parts[kFps] = 44.f;
    return b;
}
static const float kNeverFolds = 329.f - 5.f * 22.f - 44.f; // the L$ chip, the clock, the padding

// The field on the centre line and clear of both pills (by the gap) while it is a field.
static void checkClear(const ssbar::Bar& b, const ssbar::Fit& f)
{
    if (f.fieldIcon)
        return;
    CHECK(near(f.fieldX + f.fieldW * 0.5f, b.windowW * 0.5f));
    CHECK(f.fieldX >= ssbar::kEdge + f.leftW + ssbar::kGap - 0.5f);
    if (!f.statusBelow)
        CHECK(f.fieldX + f.fieldW <= b.windowW - ssbar::kEdge - f.rightW - ssbar::kGap + 0.5f);
}

static void boardOne()
{
    const ssbar::Bar b = board1(1280.f);
    const ssbar::Fit f = ssbar::fit(b);
    CHECK(near(f.fieldW, ssbar::kFieldMax)); // board 1: 360 dp
    CHECK(near(f.fieldX, 460.f));
    CHECK(f.pinNames);
    CHECK(!f.fieldIcon);
    CHECK(!f.statusBelow);
    CHECK(f.partsHidden == 0);
    CHECK(near(f.placeW, 150.f));
    CHECK(near(f.leftW, 411.f));
    CHECK(near(f.rightW, 329.f));
    checkClear(b, f);
}

// The centre line holds whatever the sides' widths: a much wider left pill does not move the field.
static void centreLineWhateverTheSides()
{
    ssbar::Bar b = board1(1920.f);
    for (float left : { 120.f, 411.f, 600.f })
        for (float right : { 0.f, 200.f, 329.f, 520.f })
        {
            b.left  = left;
            b.right = right;
            b.placeText = std::min(150.f, left);
            const ssbar::Fit f = ssbar::fit(b);
            CHECK(!f.fieldIcon);
            CHECK(near(f.fieldX + f.fieldW * 0.5f, 960.f));
            checkClear(b, f);
        }
}

// Step 0: the field shrinks first, down to its narrowest; nothing else gives.
static void fieldShrinksFirst()
{
    const ssbar::Bar b = board1(1120.f);
    const ssbar::Fit f = ssbar::fit(b);
    CHECK(near(f.fieldW, 274.f)); // (560 - 4 - 411 - 8) * 2
    CHECK(near(f.placeW, 150.f));
    CHECK(f.pinNames);
    checkClear(b, f);
}

// Step 1: then the place name narrows, only as far as the left pill is in the field's way.
static void placeNarrows()
{
    const ssbar::Bar b = board1(1060.f);
    const ssbar::Fit f = ssbar::fit(b);
    CHECK(near(f.fieldW, ssbar::kFieldMin));
    CHECK(near(f.placeW, 127.f)); // 150 - (411 - (530 - 130 - 8 - 4))
    CHECK(near(f.leftW, 388.f));
    CHECK(f.pinNames);
    CHECK(f.partsHidden == 0);
    checkClear(b, f);
}

// The place name never narrows for room the right side needs, and stops at its shortest.
static void placeServesOnlyItsSide()
{
    ssbar::Bar b = board1(1060.f);
    b.left      = 300.f;
    b.right     = 420.f;
    b.parts[0]  = 60.f; // bandwidth on
    const ssbar::Fit f = ssbar::fit(b);
    CHECK(near(f.placeW, 150.f));
    CHECK(f.partsHidden == 1);
    checkClear(b, f);

    ssbar::Bar n = board1(900.f);
    const ssbar::Fit g = ssbar::fit(n);
    CHECK(g.placeW >= ssbar::kPlaceMin - 0.5f);
}

// Step 2: the status parts fold, bandwidth first, then ping and loss, then the parcel, then board 1's
// icons, the frame rate last; the L$ and the clock never (they are not in the list).
static void partsFoldInOrder()
{
    ssbar::Bar b = board1(1200.f);
    b.right    = 329.f + 60.f + 110.f + 90.f;
    b.parts[0] = 60.f;  // bandwidth
    b.parts[1] = 110.f; // ping and loss
    b.parts[2] = 90.f;  // parcel
    int last = 0;
    for (float w = 1600.f; w >= 1000.f; w -= 10.f)
    {
        b.windowW = w;
        const ssbar::Fit f = ssbar::fit(b);
        CHECK(f.partsHidden >= last); // narrower never shows more
        last = f.partsHidden;
        checkClear(b, f);
    }
    b.windowW = 1260.f; // (630 - 4 - 589 - 8) < 130: the field at 260 needs the right pill at 488
    const ssbar::Fit f = ssbar::fit(b);
    CHECK(f.partsHidden == 2); // 589 - 60 = 529 > 488; - 110 = 419
    CHECK(near(f.rightW, 419.f));
    CHECK(f.pinNames);
}

// Folding stops at the L$ and the clock: a very long status area folds every part and no more.
static void clockAndBalanceNeverFold()
{
    ssbar::Bar b = board1(1000.f);
    b.right = 600.f;
    const ssbar::Fit f = ssbar::fit(b);
    CHECK(f.partsHidden == ssbar::kParts);
    CHECK(near(f.rightW, 600.f - 154.f));
    CHECK(!f.statusBelow);
}

// The order: gestures before the presets, the camera presets before the graphics presets, media and
// volume after them, the frame rate last.
static void boardIconsFoldInOrder()
{
    ssbar::Bar b = board1(1000.f);
    b.left      = 200.f;
    b.placeText = 100.f;
    for (float right : { 380.f, 400.f, 420.f, 440.f, 460.f, 480.f })
    {
        b.right = right;
        const ssbar::Fit f = ssbar::fit(b);
        // limit for the field at its narrowest: 500 - 130 - 8 - 4 = 358
        float r = right;
        int   n = 0;
        while (n < ssbar::kParts && r > 358.f)
            r -= b.parts[n++];
        CHECK(f.partsHidden == n);
        CHECK(!f.fieldIcon);
        CHECK(f.pinNames);
    }
    CHECK(kGestures < kCamera && kCamera < kGraphics && kGraphics < kMedia && kVolume < kFps && kFps == ssbar::kParts - 1);
}

// Step 3: the pins drop their names next.
static void namesDrop()
{
    const ssbar::Bar b = board1(1000.f);
    const ssbar::Fit f = ssbar::fit(b);
    CHECK(!f.pinNames);
    CHECK(!f.fieldIcon);
    CHECK(near(f.placeW, ssbar::kPlaceMin));
    checkClear(b, f);
}

// Step 4: the field becomes its icon, still on the centre line when it fits there.
static void fieldBecomesIcon()
{
    const ssbar::Bar b = board1(860.f);
    const ssbar::Fit f = ssbar::fit(b);
    CHECK(!f.pinNames);
    CHECK(f.fieldIcon);
    CHECK(near(f.fieldW, ssbar::kFieldIcon));
    CHECK(!f.statusBelow);
    CHECK(f.fieldX >= ssbar::kEdge + f.leftW + ssbar::kGap - 0.5f);
    CHECK(f.fieldX + f.fieldW <= 860.f - ssbar::kEdge - f.rightW - ssbar::kGap + 0.5f);
}

// Step 5, last: the status area moves under the top bar; its parts show again while its row has room.
static void statusMovesUnderLast()
{
    ssbar::Bar b = board1(480.f);
    b.right += 60.f;
    b.parts[0] = 60.f;
    const ssbar::Fit f = ssbar::fit(b);
    CHECK(f.fieldIcon);
    CHECK(!f.pinNames);
    CHECK(f.statusBelow);
    CHECK(f.partsHidden == 0); // 389 fits a 472 dp row
    CHECK(near(f.rightW, 0.f));
    CHECK(f.fieldX >= ssbar::kEdge + f.leftW + ssbar::kGap - 0.5f);
}

// The order as the window narrows: each step only after the one before it.
static void orderAsTheWindowNarrows()
{
    ssbar::Bar b = board1(1600.f);
    b.right += 60.f;
    b.parts[0] = 60.f;
    bool names = true, field = true, status = true;
    int  hidden = 0;
    float place = 150.f;
    for (float w = 1600.f; w >= 500.f; w -= 5.f)
    {
        b.windowW = w;
        const ssbar::Fit f = ssbar::fit(b);
        CHECK(f.placeW <= place + 0.01f);
        place = f.placeW;
        if (!f.pinNames)
            names = false;
        CHECK(f.pinNames || !names); // names never come back as it narrows
        // parts folded (as far as the field needed, or all) before the names dropped
        if (!f.pinNames && !f.statusBelow)
            CHECK(f.partsHidden == ssbar::kParts || f.rightW <= w * 0.5f - ssbar::kFieldMin * 0.5f - ssbar::kGap - ssbar::kEdge + 0.5f);
        if (!f.statusBelow)
            CHECK(f.partsHidden >= hidden);
        hidden = f.statusBelow ? hidden : f.partsHidden;
        if (f.fieldIcon)
        {
            CHECK(!f.pinNames);
            field = false;
        }
        CHECK(!f.fieldIcon || !field);
        if (f.statusBelow)
        {
            CHECK(f.fieldIcon);
            status = false;
        }
        CHECK(f.statusBelow || status);
        if (!f.fieldIcon && f.fieldW < ssbar::kFieldMin - 0.5f)
            CHECK(false); // a field is never narrower than its narrowest
        checkClear(b, f);
    }
    CHECK(!status);
}

// UI scale 1.5: a 1920 px window is board 1's 1280 dp; a 1366 px window (910 dp) gives way cleanly.
static void uiScale()
{
    const ssbar::Fit f = ssbar::fit(board1(1920.f / 1.5f));
    CHECK(near(f.fieldW, ssbar::kFieldMax));
    // 1366 px at 1.5: board 1's icons fold (gestures) before the field becomes its icon
    const ssbar::Bar small = board1(1366.f / 1.5f);
    const ssbar::Fit g     = ssbar::fit(small);
    checkClear(small, g);
    CHECK(!g.statusBelow);
    CHECK(!g.fieldIcon);
    CHECK(g.partsHidden > kGestures);
    CHECK(g.rightW >= kNeverFolds);
}

// Nonsense measures (a pill not laid out yet) count as nothing; nothing comes out not-a-number.
static void garbageIn()
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    ssbar::Bar b;
    b.windowW   = 1280.f;
    b.left      = nan;
    b.right     = -5.f;
    b.leftSaved = nan;
    b.placeText = 1e9f;
    b.parts[1]  = nan;
    const ssbar::Fit f = ssbar::fit(b);
    for (float v : { f.fieldX, f.fieldW, f.placeW, f.leftW, f.rightW })
        CHECK(v == v && v >= 0.f);
    ssbar::Bar z;
    const ssbar::Fit g = ssbar::fit(z);
    for (float v : { g.fieldX, g.fieldW, g.placeW, g.leftW, g.rightW })
        CHECK(v == v && v >= 0.f);
}

// The upload list is the classic Upload menu as it is (ssbar::uploadRows): its shown call and check
// items in its order with their labels (the fee as the classic callback filled it in), greyed when the
// classic item is, separators kept (never leading, trailing or doubled), tear-offs and the like not
// rows. The classic menu itself is checked against the list by the newui-upload check.
static ssmenu::TreeItem item(ssmenu::TreeItem::Type type, const char* name, const char* label, bool visible = true, bool enabled = true)
{
    ssmenu::TreeItem t;
    t.type    = type;
    t.name    = name;
    t.label   = label;
    t.visible = visible;
    t.enabled = enabled;
    return t;
}
static void uploadList()
{
    using T = ssmenu::TreeItem::Type;
    const std::vector<ssmenu::TreeItem> menu = {
        item(T::Other, "", ""),                                       // the tear-off
        item(T::Separator, "", ""),                                   // leading: dropped
        item(T::Call, "Upload Image", " Image... "),
        item(T::Call, "Upload Sound", "Sound (L$10)..."),
        item(T::Call, "Upload Model", "Model...", false),            // hidden by its visible callback
        item(T::Separator, "", ""),
        item(T::Separator, "", ""),                                   // doubled: one line
        item(T::Call, "Upload Material", "Material...", true, false), // greyed
        item(T::Check, "Some Check", "Check..."),
        item(T::Branch, "Sub", "Sub"),                                // no submenus in the list
        item(T::Call, "Blank", "  "),
        item(T::Separator, "", ""),                                   // trailing: dropped
    };
    const std::vector<ssbar::UploadRow> rows = ssbar::uploadRows(menu);
    CHECK(rows.size() == 5);
    if (rows.size() != 5)
        return;
    // every row opens a file picker: the classic "..." says nothing there and is dropped (the owner, 2026-11-29)
    CHECK(rows[0].label == "Image" && rows[0].source == 2 && rows[0].enabled && !rows[0].line);
    CHECK(rows[1].label == "Sound (L$10)" && rows[1].source == 3);
    CHECK(rows[2].line && !rows[2].enabled && rows[2].source == -1 && rows[2].label.empty());
    CHECK(rows[3].label == "Material" && rows[3].source == 7 && !rows[3].enabled);
    CHECK(rows[4].label == "Check" && rows[4].source == 8 && rows[4].enabled);
    // the typographic ellipsis too, and only at the end
    CHECK(ssbar::uploadRows({ item(T::Call, "A", "Model (bulk)\xe2\x80\xa6") })[0].label == "Model (bulk)");
    CHECK(ssbar::uploadRows({ item(T::Call, "A", "Mid...dle ... ") })[0].label == "Mid...dle");
    CHECK(ssbar::uploadRows({}).empty());
    CHECK(ssbar::uploadRows({ item(T::Separator, "", "") }).empty());
}

// Final review A-M7: the upload list from a pin on a pin bar stands at that pin, on the bar's inner
// side: over a bottom pin (its rows from the pin's left, the list's 15 dp inset), beside a side pin,
// level with it (from its bottom in the lower half); always on the window, 4 dp from its edges.
static void uploadAtPin()
{
    const float W = 1280.f, H = 720.f, listW = 220.f;
    // the bottom bar: a pin at x 600, 28 dp tall, 4 dp over the bottom edge
    ssbar::PopAt a = ssbar::uploadAt(ssbar::Side::Bottom, { 600.f, 688.f, 60.f, 28.f }, W, H, listW);
    CHECK(near(a.left, 585.f) && a.fromBottom && near(a.y, 36.f));
    // the left bar: right of the pin; upper half from the pin's top, lower half up from its bottom
    a = ssbar::uploadAt(ssbar::Side::Left, { 4.f, 200.f, 44.f, 44.f }, W, H, listW);
    CHECK(near(a.left, 52.f) && !a.fromBottom && near(a.y, 200.f));
    a = ssbar::uploadAt(ssbar::Side::Left, { 4.f, 500.f, 44.f, 44.f }, W, H, listW);
    CHECK(near(a.left, 52.f) && a.fromBottom && near(a.y, 176.f));
    // the right bar: left of the pin
    a = ssbar::uploadAt(ssbar::Side::Right, { 1232.f, 300.f, 44.f, 44.f }, W, H, listW);
    CHECK(near(a.left, 1232.f - 4.f - listW) && !a.fromBottom && near(a.y, 300.f));
    // the top bar: under the pin
    a = ssbar::uploadAt(ssbar::Side::Top, { 300.f, 7.f, 70.f, 22.f }, W, H, listW);
    CHECK(near(a.left, 285.f) && !a.fromBottom && near(a.y, 33.f));
    // kept on the window: a bottom pin at the right edge, one at the left edge
    a = ssbar::uploadAt(ssbar::Side::Bottom, { 1250.f, 688.f, 28.f, 28.f }, W, H, listW);
    CHECK(near(a.left, W - listW - ssbar::kEdge));
    a = ssbar::uploadAt(ssbar::Side::Bottom, { 2.f, 688.f, 28.f, 28.f }, W, H, listW);
    CHECK(near(a.left, ssbar::kEdge));
    // garbage (not laid out, nan): on the window, never nan
    const float nan = std::numeric_limits<float>::quiet_NaN();
    a = ssbar::uploadAt(ssbar::Side::Left, { nan, nan, nan, nan }, nan, H, listW);
    CHECK(a.left >= ssbar::kEdge - 0.01f && a.left < 1e6f && a.y >= 0.f && a.y < 1e6f);
}

// Final review A-M2: with the top bar at the bottom edge the bottom pin bar sits on it, and on the status
// row too while that row stands over the bar (a narrow window); at the top it rests on the window's edge.
static void pinFloor()
{
    CHECK(ssbar::pinFloorDp(false, false, 28, 4, 4) == 0);
    CHECK(ssbar::pinFloorDp(false, true, 28, 4, 4) == 0);
    CHECK(ssbar::pinFloorDp(true, false, 28, 4, 4) == 32);
    CHECK(ssbar::pinFloorDp(true, true, 28, 4, 4) == 64);
    CHECK(ssbar::pinFloorDp(true, true, 28, 0, 4) == 60); // Full width: the bar flush with the edge
}

// The field's keycap as the board writes it ("Ctrl K"), the Menu's tip with its key.
static void keysAndTips()
{
    CHECK(ssbar::keycap("Ctrl+K") == "Ctrl K");
    CHECK(ssbar::keycap("Ctrl+Shift+K") == "Ctrl Shift K");
    CHECK(ssbar::keycap("Ctrl++") == "Ctrl +");
    CHECK(ssbar::keycap("F10") == "F10");
    CHECK(ssbar::keycap("") == "");
    CHECK(ssbar::menuTip("F10") == "Menu (F10)");
    CHECK(ssbar::menuTip("") == "Menu");
}

// The place chip at rest: "Starfall Isle · Tower Loft", the region then the parcel.
static void placeText()
{
    CHECK(ssbar::placeName("Starfall Isle", "Tower Loft") == "Starfall Isle \xc2\xb7 Tower Loft");
    CHECK(ssbar::placeName("Starfall Isle", "") == "Starfall Isle");
    CHECK(ssbar::placeName("Starfall Isle", "Starfall Isle") == "Starfall Isle");
}

// A classic window never opens or is dragged under the top bar: the floater view keeps the bar's
// strip clear, measured in the classic view's units and rounded up so not a pixel of the title bar
// is covered.
static void classicStrip()
{
    CHECK(ssbar::reservedUnits(32.f, 1.f, 1.f) == 32);       // Fit to content: 4 + 28 dp
    CHECK(ssbar::reservedUnits(32.f, 1.5f, 1.5f) == 32);     // UI scale on both sides
    CHECK(ssbar::reservedUnits(32.f, 1.5f, 1.f) == 48);      // RmlUi denser than the classic view
    CHECK(ssbar::reservedUnits(32.f, 1.25f, 1.f) == 40);
    CHECK(ssbar::reservedUnits(28.3f, 1.f, 1.f) == 29);      // rounded up
    CHECK(ssbar::reservedUnits(0.f, 1.f, 1.f) == 0);
    CHECK(ssbar::reservedUnits(-5.f, 1.f, 1.f) == 0);
    CHECK(ssbar::reservedUnits(std::numeric_limits<float>::quiet_NaN(), 1.f, 1.f) == 0);
    CHECK(ssbar::reservedUnits(32.f, 1.f, 0.f) == 0);
    CHECK(ssbar::reservedUnits(32.f, std::numeric_limits<float>::infinity(), 1.f) == 0);
    CHECK(ssbar::reservedUnits(5000.f, 1.f, 1.f) == 200);    // never more than a bar's worth
}

int main()
{
    boardOne();
    centreLineWhateverTheSides();
    fieldShrinksFirst();
    placeNarrows();
    placeServesOnlyItsSide();
    partsFoldInOrder();
    clockAndBalanceNeverFold();
    boardIconsFoldInOrder();
    namesDrop();
    fieldBecomesIcon();
    statusMovesUnderLast();
    orderAsTheWindowNarrows();
    uiScale();
    garbageIn();
    uploadList();
    uploadAtPin();
    pinFloor();
    keysAndTips();
    placeText();
    classicStrip();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("newui bar layout: all tests pass\n");
    return 0;
}
