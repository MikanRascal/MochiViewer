// #703 decision 16: tests for the default interface size (indra/newview/ssnewuiinterfacesize.h).
// Automatic = the largest of 100-200% (steps of 25%) that leaves at least 1440 dp of the screen's
// height, or 100% when the system already scales the screen; a size chosen by hand ends it; a saved
// size that is not the default is kept as chosen by hand; the Settings row's choices and caption.
#include "ssnewuiinterfacesize.h"

#include <cmath>
#include <cstdio>
#include <limits>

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
bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }
} // namespace

int main()
{
    using namespace uisize;

    // ---- Automatic on a screen the system leaves at 100% (board 16's table) ----
    expect(near(automaticScale(1080, 1.f), 1.f), "1920x1080: 100%");
    expect(near(automaticScale(1440, 1.f), 1.f), "2560x1440 and 3440x1440: 100%");
    expect(near(automaticScale(2160, 1.f), 1.5f), "3840x2160: 150% (exactly 1440 dp left)");
    expect(near(automaticScale(2880, 1.f), 2.f), "5120x2880: 200% (exactly 1440 dp left)");
    expect(near(automaticScale(1600, 1.f), 1.f), "2560x1600: 125% would leave 1280 dp: 100%");
    expect(near(automaticScale(1800, 1.f), 1.25f), "3200x1800: 125% leaves 1440 dp");
    expect(near(automaticScale(2400, 1.f), 1.5f), "3840x2400: 175% would leave 1371 dp: 150%");
    expect(near(automaticScale(2520, 1.f), 1.75f), "1440 dp at 175%");
    expect(near(automaticScale(4320, 1.f), 2.f), "7680x4320: never above 200%");
    expect(near(automaticScale(720, 1.f), 1.f), "a small screen: never below 100%");
    expect(near(automaticScale(0, 1.f), 1.f), "an unknown screen: 100%");
    expect(near(automaticScale(-5, 1.f), 1.f), "a garbage height: 100%");

    // ---- the system already scales: its own choice stands ----
    expect(near(automaticScale(2160, 1.5f), 1.f), "4K at a system 150%: 100% on top of it");
    expect(near(automaticScale(2880, 2.f), 1.f), "a laptop at 200%: 100%");
    expect(near(automaticScale(1440, 1.25f), 1.f), "1440p at 125%: 100%");
    expect(near(automaticScale(2160, 1.005f), 1.5f), "a system scale of 1.005 is 100% (rounding noise)");
    expect(near(automaticScale(2160, 0.f), 1.5f), "an unknown system scale is 100%");
    expect(near(automaticScale(2160, std::numeric_limits<float>::quiet_NaN()), 1.5f), "a NaN system scale is 100%");
    expect(systemScales(1.25f) && !systemScales(1.f) && !systemScales(0.5f), "systemScales: only above 100%");

    // ---- the saved mode: first start of this version (Unset) migrates once ----
    expect(resolveMode(kUnset, 1.f) == kAutomatic, "new or default user: Automatic");
    expect(resolveMode(kUnset, 1.0004f) == kAutomatic, "the default within float noise: Automatic");
    expect(resolveMode(kUnset, 1.25f) == kByHand, "a saved 125% is kept, chosen by hand");
    expect(resolveMode(kUnset, 0.8f) == kByHand, "a saved 80% is kept, chosen by hand");
    expect(resolveMode(kUnset, 3.5f) == kByHand, "a saved 350% is kept, chosen by hand");
    expect(resolveMode(kUnset, std::numeric_limits<float>::quiet_NaN()) == kAutomatic, "a garbage saved size loads the default");
    expect(resolveMode(kUnset, 99.f) == kAutomatic, "an out-of-range saved size loads the default");
    expect(resolveMode(kUnset, 0.f) == kAutomatic, "a zero saved size loads the default");
    expect(resolveMode(kAutomatic, 1.5f) == kAutomatic, "Automatic stays Automatic (its own 150% is not a hand choice)");
    expect(resolveMode(kByHand, 1.f) == kByHand, "100% chosen by hand stays by hand");
    expect(resolveMode(7, 1.f) == kAutomatic && resolveMode(7, 1.5f) == kByHand, "a garbage mode migrates again");

    // ---- a size set from anywhere but Automatic ends it (slider, debug settings, an import) ----
    expect(endsAutomatic(kAutomatic, 1.25f, 1.5f), "a hand change on a 4K screen ends Automatic");
    expect(!endsAutomatic(kAutomatic, 1.5f, 1.5f), "Automatic's own value (or a Cancel restoring it) does not");
    expect(!endsAutomatic(kByHand, 1.25f, 1.5f), "already by hand: nothing to end");
    expect(!endsAutomatic(kUnset, 1.25f, 1.5f), "not yet resolved: the migration decides");

    // ---- the Advanced "UI size" row: its default is Automatic's pick, its reset returns to Automatic ----
    expect(!sliderRowModified(kAutomatic, 1.5f, 1.5f), "Automatic at 150% on 4K: not Changed");
    expect(!sliderRowModified(kAutomatic, 1.f, 1.f), "Automatic at 100%: not Changed");
    expect(sliderRowModified(kByHand, 1.25f, 1.5f), "125% by hand on 4K: Changed");
    expect(sliderRowModified(kByHand, 1.f, 1.5f), "100% by hand on 4K: Changed (Automatic would give 150%)");
    expect(!sliderRowModified(kByHand, 1.5f, 1.5f), "by hand at Automatic's own size: nothing to reset");
    expect(sliderRowModified(kByHand, 1.3f, 1.f), "an exact 130% on 1080p: Changed");
    expect(!sliderRowModified(kAutomatic, std::numeric_limits<float>::quiet_NaN(), 1.5f), "Automatic: never Changed, whatever the value");

    // ---- the Settings row: Automatic first, then 100-200% ----
    {
        const auto list = choices(1.5f, 1.5f, true);
        expect(list.size() == 6, "row: Automatic + five steps");
        expect(list.size() == 6 && list[0].label == "Automatic (150%)" && list[0].automatic, "row: Automatic shows what it picked");
        expect(list.size() == 6 && list[1].label == "100%" && list[3].label == "150%" && list[5].label == "200%", "row: steps in order");
        expect(list.size() == 6 && list[0].selected && !list[3].selected, "row: Automatic selected, not its 150%");
        expect(list.size() == 6 && list[2].label == "125%" && list[4].label == "175%", "row: 125 and 175");
        expect(list.size() == 6 && list[0].value == "auto" && list[3].value == "1.50", "row: values the commit reads");
    }
    {
        const auto list = choices(1.5f, 1.25f, false);
        expect(list.size() == 6 && !list[0].selected && list[2].selected, "row: 125% chosen by hand is selected");
        expect(list.size() == 6 && list[0].label == "Automatic (150%)", "row: Automatic still says what it would pick");
    }
    {
        const auto list = choices(1.f, 1.3f, false);   // the Advanced slider's exact value
        expect(list.size() == 7, "row: an exact value off the steps gets its own entry");
        expect(list.size() == 7 && list[3].label == "130%" && list[3].selected, "row: in order, selected");
        int selected = 0;
        for (const auto& c : list) selected += c.selected ? 1 : 0;
        expect(selected == 1, "row: exactly one selected");
    }
    {
        const auto list = choices(1.f, 3.f, false);
        expect(list.size() == 7 && list[6].label == "300%" && list[6].selected, "row: a large exact value at the end");
    }
    {
        const auto list = choices(1.f, 1.2499f, false);
        expect(list.size() == 6 && list[2].selected, "row: a step within float noise is that step");
    }

    // ---- reading a choice back ----
    float scale = 0.f;
    bool automatic = false;
    expect(parseChoice("auto", automatic, scale) && automatic, "parse: Automatic");
    expect(parseChoice("1.75", automatic, scale) && !automatic && near(scale, 1.75f), "parse: 175%");
    expect(parseChoice("1.30", automatic, scale) && !automatic && near(scale, 1.3f), "parse: an exact entry");
    expect(!parseChoice("", automatic, scale), "parse: empty refused");
    expect(!parseChoice("big", automatic, scale), "parse: garbage refused");
    expect(!parseChoice("0.1", automatic, scale) && !parseChoice("9", automatic, scale), "parse: out of range refused");
    expect(!parseChoice("nan", automatic, scale) && !parseChoice("inf", automatic, scale), "parse: non-finite refused");

    // ---- the caption ----
    expect(caption(3840, 2160, 1.f) ==
               "Automatic picks the largest size that leaves at least 1440 dp of height: 150% on this 3840 \xC3\x97 2160 screen. "
               "By hand: 100% to 200%, in steps of 25%.",
           "caption: board 16 wording on a 4K screen");
    expect(caption(2880, 1800, 2.f).find("system already scales this screen (200%)") != std::string::npos &&
               caption(2880, 1800, 2.f).find("Automatic adds nothing: 100%") != std::string::npos,
           "caption: a scaled screen names the system's scale");
    expect(caption(0, 0, 1.f).find("on this screen") == std::string::npos &&
               caption(0, 0, 1.f).find("Automatic picks") == 0,
           "caption: an unknown screen gives the rule only");

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("interface size: Automatic steps, system scale, migration, row choices and caption PASS\n");
    return 0;
}
