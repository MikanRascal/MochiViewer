// #703 Tests for indra/newview/ssnewuistatuslevels.h: the colours of the status area's frame rate, ping
// and packet loss, and the readings. Frame rate: from 60 best (blue, $best), from 45 good (green), from 25
// a warning, else bad; ONE scale, on the displayed rate: while frames are generated (frame generation,
// VR space warp) the number and its colour are the frames shown (owner, 2026-11-29: frame generation is a
// valid way to more frames), the tip names both rates. Ping: under 120 ms good, under
// 250 ms a warning, else bad. Packet loss: under 0.5 % good, under 2 % a warning, else bad. Nothing
// measured yet (NaN, infinite, negative): no colour and the reading "-", never "nan".
// Built and run by scripts/check/checks/newui_status.py, with and without -ffast-math (the Windows
// build is /fp:fast, which folds std::isfinite to true).
#include "ssnewuistatuslevels.h"

#include <cstdio>
#include <limits>
#include <string>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static void frameRate()
{
    using namespace ssstatus;
    CHECK(fpsLevel(120.0) == Best);
    CHECK(fpsLevel(60.0) == Best);
    CHECK(fpsLevel(59.9) == Good);
    CHECK(fpsLevel(45.0) == Good);
    CHECK(fpsLevel(44.9) == Warn);
    CHECK(fpsLevel(25.0) == Warn);
    CHECK(fpsLevel(24.9) == Bad);
    CHECK(fpsLevel(0.0) == Bad);
    // frames generated: the number and its colour are the frames shown (one scale)
    CHECK(fpsLevel(121.0) == Best); // 121 shown, ~40 rendered (frame generation 3x): blue
    CHECK(fpsLevel(90.0) == Best);  // 90 shown by VR space warp, 30 rendered: blue
    CHECK(fpsWhat(62, 62, 1, false) == "62 frames per second (blue from 60, green from 45, yellow from 25).");
    CHECK(fpsWhat(99, 50, 2, false) == "99 fps shown, 50 rendered; frame generation 2x. The colour is the shown rate's (blue from 60, green from 45, yellow from 25).");
    CHECK(fpsWhat(90, 45, 1, true) == "90 fps shown, 45 rendered; VR space warp. The colour is the shown rate's (blue from 60, green from 45, yellow from 25).");
}

static void network()
{
    using namespace ssstatus;
    CHECK(pingLevel(20.0) == Good);
    CHECK(pingLevel(119.9) == Good);
    CHECK(pingLevel(120.0) == Warn);
    CHECK(pingLevel(249.9) == Warn);
    CHECK(pingLevel(250.0) == Bad);
    CHECK(lossLevel(0.0) == Good);
    CHECK(lossLevel(0.49) == Good);
    CHECK(lossLevel(0.5) == Warn);
    CHECK(lossLevel(1.99) == Warn);
    CHECK(lossLevel(2.0) == Bad);
}

static void nothingMeasured()
{
    using namespace ssstatus;
    volatile double zero = 0.0;
    const double    runtimeNan = zero / zero; // made at run time, as the viewer's empty period is
    const double    nan = std::numeric_limits<double>::quiet_NaN();
    const double    inf = std::numeric_limits<double>::infinity();
    for (double v : { runtimeNan, nan, inf, -1.0 })
    {
        CHECK(!measured(v));
        CHECK(fpsLevel(v) == None);
        CHECK(pingLevel(v) == None);
        CHECK(lossLevel(v) == None);
        CHECK(reading(v, 0) == "-");
        CHECK(reading(v, 1) == "-");
    }
    CHECK(reading(0.0, 1) == "0.0");
    CHECK(reading(2.34, 1) == "2.3");
    CHECK(reading(212.4, 0) == "212");
}

static void constants()
{
    using namespace ssstatus;
    // The document's classes test these numbers (ssnewuistatusdocs.h: good 1, warn 2, bad 3, best 5).
    CHECK(None == 0 && Good == 1 && Warn == 2 && Bad == 3 && Best == 5);
    // Each band's class, and so its colour (ssnewuikitstyle.cpp: .best $best, .good $good, .warn $warn,
    // .bad $bad): blue, green, yellow, red. With frames generated the shown rate takes the rendered
    // rate's band (no class of its own; formerly .fgen, plain and then blue).
    CHECK(std::string(levelClass(Best)) == "best");
    CHECK(std::string(levelClass(Good)) == "good");
    CHECK(std::string(levelClass(Warn)) == "warn");
    CHECK(std::string(levelClass(Bad)) == "bad");
    CHECK(std::string(levelClass(None)).empty());
    // Ping and packet loss keep three bands: never the blue.
    CHECK(pingLevel(0.0) == Good && lossLevel(0.0) == Good);
}

int main()
{
    frameRate();
    network();
    nothingMeasured();
    constants();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("newui status levels: all tests passed\n");
    return 0;
}
