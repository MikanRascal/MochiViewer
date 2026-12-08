// #703 Tests for the interface renderer's session mode (indra/newview/ssnewuimode.h): the mode a frame uses
// changes only between frames (asked for any time, applied at the top of the host's tick), what each change
// from -> to stops and starts, and when the RmlUi host is wanted (installed, its session kept) and idle.
#include "ssnewuimode.h"

#include <cstdint>
#include <cstdio>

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
bool same(const ssmode::Change& c, bool stopClassic, bool stopNew, bool startClassic, bool startNew, bool rehook)
{
    return c.stopClassic == stopClassic && c.stopNew == stopNew && c.startClassic == startClassic && c.startNew == startNew &&
           c.rehookNative == rehook;
}
} // namespace

int main()
{
    using namespace ssmode;

    // ---- the session's mode: read from UIRenderer at startup, changed only between frames ----
    {
        expect(clamp(0) == kClassic && clamp(1) == kClassicOnRml && clamp(2) == kNew, "clamp keeps 0, 1, 2");
        expect(clamp(7) == kNew && clamp(0xffffffffu) == kNew, "an out-of-range UIRenderer is the new interface (as before)");

        Session s(9);
        expect(s.live() == kNew && !s.pending(), "the startup value is clamped and live at once");

        Session m(kNew);
        m.request(kClassic);
        expect(m.live() == kNew, "a request does not change the mode this frame uses");
        expect(m.pending() && m.wanted() == kClassic, "a request waits for the next frame");
        uint32_t from = 99;
        expect(m.apply(from) && from == kNew && m.live() == kClassic, "applied between frames: the next frame uses it");
        expect(!m.pending(), "nothing waits once applied");
        expect(!m.apply(from) && from == kClassic && m.live() == kClassic, "applying again changes nothing");

        Session last(kClassic);
        last.request(kNew);
        last.request(kClassicOnRml);
        expect(last.live() == kClassic, "several requests in a frame: still the frame's mode");
        expect(last.apply(from) && from == kClassic && last.live() == kClassicOnRml, "the last request of the frame wins");

        Session back(kNew);
        back.request(kClassic);
        back.request(kNew);
        expect(!back.pending(), "asked away and back within a frame: nothing to apply");
        expect(!back.apply(from) && back.live() == kNew, "... and nothing stops or starts");

        Session odd(kClassic);
        odd.request(42);
        expect(odd.wanted() == kNew, "a request out of range is clamped");
    }

    // ---- what each change stops (between frames) and what the next frame starts ----
    {
        for (uint32_t m = 0; m < 3; ++m)
        {
            expect(!change(m, m, true).any() && !change(m, m, false).any(), "no change: nothing stops, starts or hooks again");
        }
        //                           stopClassic stopNew startClassic startNew rehook
        expect(same(change(0, 2, true), false, false, false, true, true), "0 -> 2: the new interface starts next frame; the native windows let go of their layer mark");
        expect(same(change(2, 0, true), false, true, false, false, true), "2 -> 0: the new interface stops; the native windows mark the layer again");
        expect(same(change(0, 1, true), false, false, true, false, true), "0 -> 1: the classic presenter starts next frame");
        expect(same(change(1, 0, true), true, false, false, false, true), "1 -> 0: the classic presenter stops; the native windows mark again");
        expect(same(change(1, 2, true), true, false, false, true, false), "1 -> 2: the classic presenter stops, the new interface starts");
        expect(same(change(2, 1, true), false, true, true, false, false), "2 -> 1: the new interface stops, the classic presenter starts");

        // The host's RmlUi session is not up (never started, closed, or poisoned): no RmlUi call is made to
        // stop anything (there is nothing running, or RmlUi must not be touched); what the new mode shows
        // still starts whenever the host next records.
        expect(same(change(2, 0, false), false, false, false, false, false), "2 -> 0, host down: nothing to stop");
        expect(same(change(1, 2, false), false, false, false, true, false), "1 -> 2, host down: only the start, when the host runs");
        expect(same(change(0, 1, false), false, false, true, false, false), "0 -> 1, host down: only the start");
        expect(same(change(7, 0, true), false, true, false, false, true), "an out-of-range from is the new interface");
    }

    // ---- when the host is wanted: installed, and its RmlUi session kept ----
    {
        Reasons none;
        expect(!hostWanted(kClassic, none, false), "classic with no reason: no host");
        expect(hostWanted(kClassicOnRml, none, false) && hostWanted(kNew, none, false), "modes 1 and 2 always want the host");
        expect(!hostWanted(kNew, none, true), "a poisoned host is never wanted again");
        Reasons login;
        login.login = true;
        expect(hostWanted(kClassic, login, false), "the login card keeps the host in classic mode");
        expect(!hostWanted(kClassic, login, true), "... but not once poisoned (the classic login panel shows)");
        for (int i = 0; i < 5; ++i)
        {
            Reasons r;
            (i == 0 ? r.demo : i == 1 ? r.camera : i == 2 ? r.studio : i == 3 ? r.native : r.login) = true;
            expect(hostWanted(kClassic, r, false), "every sticky reason keeps the host in classic mode");
        }
        // 2 -> 0 at login while the card is up: the new interface stops, the host and its session stay.
        const Change c = change(kNew, kClassic, true);
        expect(c.stopNew && hostWanted(kClassic, login, false), "2 -> 0 with the login card: teardown without Rml::Shutdown");
        // ... and with no reason left the session goes (the host's close, Rml::Shutdown), as before.
        expect(c.stopNew && !hostWanted(kClassic, none, false), "2 -> 0 with nothing else: the host closes its session");
    }

    // ---- idle: classic mode records nothing per frame unless something of the host's shows ----
    {
        expect(hostIdle(kClassic, false, false, false, false), "classic, nothing shown: idle");
        expect(!hostIdle(kClassic, true, false, false, false), "the proof document: records");
        expect(!hostIdle(kClassic, false, true, false, false), "an overlay mode: records");
        expect(!hostIdle(kClassic, false, false, true, false), "a native window: records");
        expect(!hostIdle(kClassic, false, false, false, true), "the login card: records");
        expect(!hostIdle(kClassicOnRml, false, false, false, false) && !hostIdle(kNew, false, false, false, false),
               "modes 1 and 2 record every frame");
    }

    // ---- what the host's documents() shows per mode ----
    expect(!showsClassic(kClassic) && !showsNew(kClassic), "mode 0: neither presenter");
    expect(showsClassic(kClassicOnRml) && !showsNew(kClassicOnRml), "mode 1: the classic presenter");
    expect(!showsClassic(kNew) && showsNew(kNew), "mode 2: the new interface");

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("newui mode: all passed\n");
    return 0;
}
