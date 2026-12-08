// Tests for indra/newview/sscamerabarlayout.h: camera mode's quick-shot bar (#1572). The shutter sits
// exactly on the window's centre line, the two sides are mirrored in width, labels shrink one type step
// before they truncate, and the hint row shows for 8 s.
// Built and run by scripts/check/checks/camera_bar_layout.py.
#include "sscamerabarlayout.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static bool near(float a, float b, float eps = 0.5f) { return std::fabs(a - b) <= eps; }

static void shutterCentredAtAnyWidth()
{
    for (float w : { 1280.f, 1920.f, 2561.f })
        for (float dp : { 1.f, 1.5f })
        {
            const sscambar::Bar b = sscambar::layoutBar(w, dp);
            CHECK(near(b.shutter.x + b.shutter.w / 2, w / 2));
            CHECK(near(b.left + b.width / 2, w / 2));
        }
}

static void sidesMirrored()
{
    for (float dp : { 1.f, 1.5f })
    {
        const sscambar::Bar b = sscambar::layoutBar(1920.f, dp);
        CHECK(near(b.leave.w, 104 * dp) && near(b.controls.w, 104 * dp));
        CHECK(near(b.saveTo.w, 168 * dp) && near(b.size.w, 168 * dp));
        CHECK(near(b.avatars.w, 108 * dp) && near(b.layer.w, 108 * dp));   // the pair flanks the shutter
        CHECK(near(b.shutter.w, 46 * dp));
        CHECK(near(b.shutter.x - (b.avatars.x + b.avatars.w), b.layer.x - (b.shutter.x + b.shutter.w)));
        CHECK(near(b.shutter.x - (b.avatars.x + b.avatars.w), 12 * dp));
        CHECK(near(b.leave.x - b.left, 6 * dp));
        CHECK(near(b.left + b.width - (b.controls.x + b.controls.w), 6 * dp));
        CHECK(near(b.saveTo.x, b.leave.x + b.leave.w) && near(b.controls.x, b.size.x + b.size.w));
        CHECK(near(b.avatars.x, b.saveTo.x + b.saveTo.w) && near(b.size.x, b.layer.x + b.layer.w));
        CHECK(!b.compact);
    }
}

static void barWidth()
{
    for (float dp : { 1.f, 1.5f })
        CHECK(near(sscambar::layoutBar(1920.f, dp).width, (2 * 6 + 2 * 104 + 2 * 168 + 2 * 108 + 46 + 2 * 12) * dp));
}

// A window too narrow for the full bar: the pair is icon-only, still mirrored, the shutter still centred.
static void narrowWindowCompacts()
{
    const float full = 2 * 6 + 2 * 104 + 2 * 168 + 2 * 108 + 46 + 2 * 12;
    CHECK(!sscambar::layoutBar((full + 32) + 1.f, 1.f).compact);
    CHECK(sscambar::layoutBar((full + 32) - 1.f, 1.f).compact);
    for (float w : { 800.f, 860.f })
    {
        const sscambar::Bar b = sscambar::layoutBar(w, 1.f);
        CHECK(b.compact);
        CHECK(near(b.avatars.w, 52.f) && near(b.layer.w, 52.f));
        CHECK(near(b.shutter.x + b.shutter.w / 2, w / 2));
        CHECK(near(b.left + b.width / 2, w / 2));
        CHECK(b.width < full);
    }
}

// A popover stays in the window, centred on its button when it can.
static void popoverStaysInWindow()
{
    CHECK(near(sscambar::popoverLeft(500.f, 200.f, 1920.f, 1.f), 400.f));
    CHECK(near(sscambar::popoverLeft(50.f, 200.f, 1920.f, 1.f), 8.f));
    CHECK(near(sscambar::popoverLeft(1900.f, 200.f, 1920.f, 1.f), 1920.f - 208.f));
    CHECK(near(sscambar::popoverLeft(500.f, 3000.f, 1920.f, 1.f), 8.f));   // wider than the window: the left margin
    CHECK(near(sscambar::popoverLeft(500.f, 200.f, 1920.f, 1.5f), 500.f - 150.f));
}

static void labelStepShrinksBeforeTruncating()
{
    CHECK(sscambar::labelStep(160, 168) == 0);
    CHECK(sscambar::labelStep(168, 168) == 0);
    CHECK(180.f * 11 / 13 <= 168.f);
    CHECK(sscambar::labelStep(180, 168) == 1);
    CHECK(sscambar::labelStep(260, 168) == 2);
}

// The bar's labels are 15 dp and shrink to 13 dp: the step is judged at those sizes.
static void labelStepCustomSizes()
{
    CHECK(sscambar::labelStep(150, 160, 15, 13) == 0);
    CHECK(sscambar::labelStep(170, 160, 15, 13) == 1);  // 170 * 13 / 15 = 147
    CHECK(sscambar::labelStep(200, 160, 15, 13) == 2);  // 173 still too wide
}

static void hintEightSeconds()
{
    CHECK(sscambar::hintVisible(0.0, 0.0));
    CHECK(sscambar::hintVisible(7.9, 0.0));
    CHECK(!sscambar::hintVisible(8.0, 0.0));
    CHECK(!sscambar::hintVisible(-0.1, 0.0));
    CHECK(sscambar::hintVisible(105.0, 100.0));
}

int main()
{
    shutterCentredAtAnyWidth();
    sidesMirrored();
    barWidth();
    narrowWindowCompacts();
    popoverStaysInWindow();
    labelStepShrinksBeforeTruncating();
    labelStepCustomSizes();
    hintEightSeconds();
    if (failures)
        std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
