// Tests for indra/newview/sscameralight.h: the Lighting section of camera mode's Photo Studio rail
// (#703, decision 9.4, boards 11 / 11b). Built and run by scripts/check/checks/camera_light.py.
#include "sscameralight.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <string>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using namespace sscamlight;

static bool near(double a, double b, double e = 1e-6) { return a - b < e && b - a < e; }

int main()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    // ---- the rows: the classic window's controls, in the board's order, ranges from the classic window
    {
        const Entry* e = entries();
        const std::size_t n = entryCount();
        CHECK(n == 21);
        std::string labels;
        for (std::size_t i = 0; i < n; ++i)
            labels += std::string(e[i].label) + ";";
        CHECK(labels == "Brightness;Ambient;Sun colour;Blue horizon;Blue density;Cloud colour;"
                        "Sun azimuth;Sun elevation;Sun scale;Glow focus;Glow size;Star brightness;Show sun beacon;"
                        "Moon azimuth;Moon elevation;Show moon beacon;Cloud coverage;Cloud scale;"
                        "Reflection probe ambiance;Haze horizon;Haze density;");
        // the five colours are swatches, the beacons are toggles, the rest sliders
        int colours = 0, toggles = 0, sliders = 0;
        for (std::size_t i = 0; i < n; ++i)
            (e[i].kind == Kind::Colour ? colours : e[i].kind == Kind::Beacon ? toggles : sliders)++;
        CHECK(colours == 5 && toggles == 2 && sliders == 14);
        // the classic ranges
        CHECK(spec(Id::Brightness).lo == 0.0 && spec(Id::Brightness).hi == 20.0);
        CHECK(spec(Id::ProbeAmbiance).hi == 10.0);
        CHECK(spec(Id::SunAzimuth).hi == 359.99 && spec(Id::SunElevation).lo == -90.0 && spec(Id::SunElevation).hi == 90.0);
        CHECK(spec(Id::SunScale).lo == 0.25 && spec(Id::SunScale).hi == 20.0);
        CHECK(spec(Id::GlowFocus).lo == -2.0 && spec(Id::GlowFocus).hi == 2.0);
        CHECK(spec(Id::GlowSize).hi == 1.99);
        CHECK(spec(Id::StarBrightness).hi == 500.0);
        CHECK(spec(Id::CloudCoverage).hi == 1.0);
        CHECK(spec(Id::CloudScale).lo == 0.01 && spec(Id::CloudScale).hi == 3.0);
        CHECK(spec(Id::HazeHorizon).hi == 5.0 && spec(Id::HazeDensity).hi == 5.0);
        // the haze pair belongs to the Haze section, the rest to Lighting
        CHECK(e[19].section == Section::Haze && e[20].section == Section::Haze);
        CHECK(e[0].section == Section::Lighting && e[18].section == Section::Lighting && e[17].section == Section::Lighting);
        // every row has a tip name
        for (std::size_t i = 0; i < n; ++i)
            CHECK(e[i].tip && e[i].tip[0]);
    }

    // ---- clamp and fractions
    {
        CHECK(clampValue(Id::Brightness, 25.0) == 20.0);
        CHECK(clampValue(Id::Brightness, -3.0) == 0.0);
        CHECK(clampValue(Id::SunScale, 0.0) == 0.25);
        CHECK(near(clampValue(Id::GlowFocus, 0.3), 0.3));
        CHECK(clampValue(Id::Brightness, nan) == spec(Id::Brightness).def);   // never nan
        CHECK(clampValue(Id::SunElevation, inf) == spec(Id::SunElevation).def);
        CHECK(clampValue(Id::SunElevation, -inf) == spec(Id::SunElevation).def);
        CHECK(near(fraction(Id::SunElevation, 0.0), 0.5));
        CHECK(fraction(Id::Brightness, nan) == 0.0);
        CHECK(fraction(Id::Brightness, 99.0) == 1.0);
        CHECK(near(valueAt(Id::Brightness, 0.5), 10.0, 0.011));
        CHECK(valueAt(Id::Brightness, nan) == spec(Id::Brightness).def);
        CHECK(valueAt(Id::Brightness, 2.0) == 20.0 && valueAt(Id::Brightness, -2.0) == 0.0);
        // a drag lands on the row's step
        const double v = valueAt(Id::SunElevation, 0.4321);
        const double steps = (v - spec(Id::SunElevation).lo) / spec(Id::SunElevation).step;
        CHECK(near(steps, static_cast<double>(static_cast<long long>(steps + 0.5)), 1e-6));
        // a step: never past the ends
        CHECK(stepped(Id::SunScale, 20.0, +1) == 20.0);
        CHECK(near(stepped(Id::CloudCoverage, 0.5, +1), 0.5 + spec(Id::CloudCoverage).step));
        CHECK(stepped(Id::CloudCoverage, nan, +1) == spec(Id::CloudCoverage).def + spec(Id::CloudCoverage).step
              || stepped(Id::CloudCoverage, nan, +1) == 1.0);
    }

    // ---- the azimuth wraps; the sliders end at 359.99
    {
        CHECK(near(wrapAzimuth(-90.0), 270.0));
        CHECK(near(wrapAzimuth(360.0), 0.0));
        CHECK(near(wrapAzimuth(725.0), 5.0));
        CHECK(wrapAzimuth(nan) == 0.0);
        CHECK(wrapAzimuth(inf) == 0.0);
        CHECK(wrapAzimuth(359.995) <= 359.99);
    }

    // ---- the glow: the classic mapping both ways (size 0..1.99 <-> 40..0.2, focus -2..2 <-> 10..-10)
    {
        CHECK(near(glowSizeToUi(20.0), 1.0));
        CHECK(near(glowSizeToUi(0.2), 1.99));
        CHECK(near(glowSizeFromUi(1.99), 0.2));
        CHECK(near(glowSizeFromUi(0.0), 40.0));
        CHECK(near(glowFocusToUi(-5.0), 1.0));
        CHECK(near(glowFocusFromUi(1.0), -5.0));
        for (double u : { 0.0, 0.5, 1.0, 1.99 })
            CHECK(near(glowSizeToUi(glowSizeFromUi(u)), u));
        for (double u : { -2.0, -0.7, 0.0, 1.3, 2.0 })
            CHECK(near(glowFocusToUi(glowFocusFromUi(u)), u));
        CHECK(glowSizeToUi(nan) == spec(Id::GlowSize).def);
        CHECK(glowSizeFromUi(inf) == glowSizeFromUi(spec(Id::GlowSize).def));
        CHECK(glowFocusFromUi(nan) == glowFocusFromUi(spec(Id::GlowFocus).def));
    }

    // ---- colours: the swatch is the stored colour over the window's scale, 0..1
    {
        CHECK(near(swatchOf(1.5, kAmbientScale), 0.5));
        CHECK(swatchOf(9.0, kAmbientScale) == 1.0);        // brighter than the swatch can show: clamped
        CHECK(swatchOf(-1.0, kAmbientScale) == 0.0);
        CHECK(swatchOf(nan, kAmbientScale) == 0.0);
        CHECK(near(rawOf(0.5, kBlueScale), 1.0));
        CHECK(rawOf(nan, kBlueScale) == 0.0);
        CHECK(rawOf(2.0, kBlueScale) == kBlueScale);
        CHECK(byteOf(0.0) == 0 && byteOf(1.0) == 255 && byteOf(0.5) == 128);
        CHECK(byteOf(nan) == 0 && byteOf(7.0) == 255 && byteOf(-1.0) == 0);
        CHECK(fractionOfByte(255) == 1.0 && fractionOfByte(0) == 0.0);
        CHECK(hexOf(255, 128, 0) == "#ff8000");
        CHECK(hexOf(0, 0, 0) == "#000000");
        // a channel moved to a position keeps the other two
        double c[3] = { 0.2, 0.4, 0.6 };
        setChannel(c, 1, 1.0);
        CHECK(c[0] == 0.2 && c[1] == 1.0 && c[2] == 0.6);
        setChannel(c, 2, nan);
        CHECK(c[2] == 0.0);
        setChannel(c, 9, 0.5);                              // no such channel: nothing changes
        CHECK(c[0] == 0.2 && c[1] == 1.0 && c[2] == 0.0);
        // the channel's own name for its tooltip and popover row
        CHECK(std::string(channelName(0)) == "Red" && std::string(channelName(2)) == "Blue");
    }

    // ---- value text
    {
        CHECK(text(Id::SunAzimuth, 212.4) == "212\xC2\xB0");
        CHECK(text(Id::SunElevation, -33.6) == "-34\xC2\xB0");
        CHECK(text(Id::SunElevation, -0.2) == "0\xC2\xB0");          // never "-0"
        CHECK(text(Id::Brightness, 1.0) == "1.00");
        CHECK(text(Id::GlowSize, 1.75) == "1.75");
        CHECK(text(Id::StarBrightness, 50.0) == "50");
        CHECK(text(Id::StarBrightness, 49.6) == "50");
        CHECK(text(Id::Brightness, nan) == "1.00");                  // never "nan"
        CHECK(text(Id::SunScale, inf).find("n") == std::string::npos);
        CHECK(text(Id::SunScale, 1e30).size() < 8);                  // clamped first
    }

    // ---- changed: differs from the shared environment by more than a hair; nan is never "changed"
    {
        CHECK(!changed(Id::Brightness, 1.0, 1.0));
        CHECK(!changed(Id::Brightness, 1.0, 1.0 + 1e-6));
        CHECK(changed(Id::Brightness, 1.0, 1.02));
        CHECK(!changed(Id::Brightness, nan, 1.0));
        CHECK(!changed(Id::Brightness, 1.0, nan));
        // an azimuth of 359.99 and 0.01 are close on the circle
        CHECK(!changed(Id::SunAzimuth, 359.999, 0.001));
        CHECK(changed(Id::SunAzimuth, 10.0, 200.0));
        CHECK(!changedColour(0.50, 0.50, 0.50, 0.50, 0.50, 0.50));
        CHECK(changedColour(0.50, 0.50, 0.50, 0.50, 0.50, 0.60));
        CHECK(!changedColour(nan, 0.0, 0.0, 0.0, 0.0, 0.0));
    }

    // ---- greyed with a reason (RLVa @setenv)
    {
        CHECK(blocked(true) == Block::None);
        CHECK(blocked(false) == Block::Restricted);
    }

    // ---- leaving camera mode (the controller's ruling: Lighting is kept; only Photo Studio's own hold is released)
    {
        // skyOnLeave alone
        LeaveIn in;
        CHECK(skyOnLeave(in) == SkyLeave::Keep);                       // nothing used
        in.skyTouched = true;
        CHECK(skyOnLeave(in) == SkyLeave::Keep);                       // the rail's hold already let go
        in.holdingNow = true;
        CHECK(skyOnLeave(in) == SkyLeave::Thaw);                       // the rail's hold: released
        in.heldAtEntry = true;
        CHECK(skyOnLeave(in) == SkyLeave::HoldAgain);                  // held before camera mode: held there again
        in.lightingLive = true;
        CHECK(skyOnLeave(in) == SkyLeave::Keep);                       // the person's lighting stays
        in.lightingLive = false;
        in.foreign = true;
        CHECK(skyOnLeave(in) == SkyLeave::Keep);                       // something else changed it: not ours
        in.foreign = false;
        in.canChange = false;
        CHECK(skyOnLeave(in) == SkyLeave::Keep);                       // @setenv: never overwritten
    }
    {
        // Watch: changes made by camera mode itself (inside begin / end) are its own, any other is foreign
        Watch w;
        w.start();
        CHECK(!w.foreign());
        w.begin();
        w.localChanged();
        w.begin();
        w.localChanged();
        w.end();
        w.localChanged();
        w.end();
        CHECK(!w.foreign());
        w.end();                                                       // an extra end does not go below zero
        w.localChanged();
        CHECK(w.foreign());
        w.start();
        CHECK(!w.foreign());                                           // a new session starts clean
    }
    {
        // The scenarios, through a model of the personal environment, Photo Studio's hold (freezeSkyAt / thawSky,
        // a fixed personal sky reads as held, a day cycle does not) and Lighting's capture (the classic window's:
        // a day is frozen into a copy, a fixed sky is edited in place, none: a copy of the shared sky).
        struct Env
        {
            enum K { None, Day, Fixed } k = None;
            int id = 0;
            bool operator==(const Env& o) const { return k == o.k && (k == None || id == o.id); }
        };
        enum By { ByLighting, ByStudio, ByOther };
        struct Model
        {
            Env  local;
            int  next = 100;
            bool holdOurs = false, lightLive = false, skyTouched = false, heldAtEntry = false, canChange = true;
            Env  preFreeze;
            int  lit = 0; // the sky Lighting edited last
            Watch watch;
            Env  undoEnv;
            bool undoLive = false;
            void set(Env e, By by)
            {
                if (by != ByOther)
                    watch.begin();
                local = e;
                watch.localChanged();
                if (by != ByOther)
                    watch.end();
                if (by != ByLighting)
                    lightLive = false; // Lighting's listener: replaced elsewhere
            }
            bool held() const { return local.k == Env::Fixed; }
            void poll() { if (!held()) holdOurs = false; } // getDayCycleState
            bool holdsSky() { poll(); return holdOurs && held(); }
            void enter() { watch.start(); skyTouched = false; heldAtEntry = holdsSky(); }
            void freezeAt()
            {
                skyTouched = true;
                if (!holdOurs) { preFreeze = local; holdOurs = true; }
                set({ Env::Fixed, next++ }, ByStudio);
            }
            void thaw()
            {
                set(holdOurs ? preFreeze : Env(), ByStudio);
                holdOurs = false;
            }
            void edit()
            {
                if (!lightLive)
                {
                    if (local.k == Env::Fixed)
                        lightLive = true;                              // in place, no signal
                    else
                    {
                        set({ Env::Fixed, next++ }, ByLighting);       // a copy of the day's or the shared sky
                        lightLive = true;
                    }
                }
                lit = local.id;
            }
            void reset()
            {
                undoEnv = local;
                undoLive = lightLive;
                holdOurs = false;                                      // Photo Studio's hold is released
                set(Env(), ByLighting);
                lightLive = false;
            }
            void undo()
            {
                set(undoEnv, ByLighting);
                lightLive = undoLive;
            }
            void leave()
            {
                LeaveIn in;
                in.canChange = canChange;
                in.foreign = watch.foreign();
                in.lightingLive = lightLive;
                in.skyTouched = skyTouched;
                in.heldAtEntry = heldAtEntry;
                in.holdingNow = holdsSky();
                switch (skyOnLeave(in))
                {
                    case SkyLeave::Thaw: thaw(); break;
                    case SkyLeave::HoldAgain: freezeAt(); break;
                    case SkyLeave::Keep: break;
                }
                lightLive = false;
            }
        };
        const Env day{ Env::Day, 1 }, fixed{ Env::Fixed, 2 };
        {
            // a personal day cycle at entry, a Lighting edit, then Hold the sky: the lighting is what stays
            Model m; m.local = day; m.enter();
            m.edit();
            const Env lighting = m.local;
            m.freezeAt();
            m.leave();
            CHECK(m.local == lighting && m.local.id == m.lit);
            CHECK(!m.holdsSky());
        }
        {
            // a personal day cycle, Hold the sky, then a Lighting edit (on the held sky): it stays, edits and all
            Model m; m.local = day; m.enter();
            m.freezeAt();
            m.edit();
            const Env lighting = m.local;
            m.leave();
            CHECK(m.local == lighting && m.local.id == m.lit);
        }
        {
            // a personal day cycle and only the time slider: the day runs again (never left frozen)
            Model m; m.local = day; m.enter();
            CHECK(!m.heldAtEntry);                                     // a day cycle is not a held sky
            m.freezeAt();
            m.freezeAt();
            m.leave();
            CHECK(m.local == day && !m.holdOurs);
        }
        {
            // a fixed personal sky at entry (the classic window's), the time slider: that sky comes back
            Model m; m.local = fixed; m.enter();
            CHECK(!m.heldAtEntry);                                     // fixed, but not Photo Studio's hold
            m.freezeAt();
            m.leave();
            CHECK(m.local == fixed);
        }
        {
            // a fixed personal sky at entry, a Lighting edit: edited in place and kept
            Model m; m.local = fixed; m.enter();
            m.edit();
            m.leave();
            CHECK(m.local == fixed && m.lit == fixed.id);
        }
        {
            // nothing personal at entry, the time slider: back to the shared environment
            Model m; m.enter();
            m.freezeAt();
            m.leave();
            CHECK(m.local == Env());
        }
        {
            // nothing personal at entry, Lighting: kept
            Model m; m.enter();
            m.edit();
            const Env lighting = m.local;
            m.leave();
            CHECK(m.local == lighting && lighting.k == Env::Fixed);
        }
        {
            // nothing personal, Lighting then Hold then the time slider: the hold is released, the lighting returns
            Model m; m.enter();
            m.edit();
            const Env lighting = m.local;
            m.freezeAt();
            m.freezeAt();
            m.leave();
            CHECK(m.local == lighting);
        }
        {
            // Hold the sky then Lighting's Reset: the hold is released, the sky is the shared one and stays so
            Model m; m.local = day; m.enter();
            m.freezeAt();
            m.edit();
            m.reset();
            CHECK(!m.holdOurs);
            m.leave();
            CHECK(m.local == Env());
        }
        {
            // Reset, then Undo: the lighting is back and kept
            Model m; m.enter();
            m.edit();
            const Env lighting = m.local;
            m.reset();
            m.undo();
            m.leave();
            CHECK(m.local == lighting);
        }
        {
            // Photo Studio held the sky before camera mode: held at that point again
            Model m; m.local = day; m.freezeAt(); const Env held = m.preFreeze; m.enter();
            CHECK(m.heldAtEntry);
            m.freezeAt();
            m.leave();
            CHECK(m.held() && m.holdOurs && m.preFreeze == held);
        }
        {
            // something else replaced the personal environment meanwhile (a script under RLVa, ...): left alone
            Model m; m.local = day; m.enter();
            m.freezeAt();
            const Env other{ Env::Fixed, 7 };
            m.set(other, ByOther);
            m.leave();
            CHECK(m.local == other);
        }
        {
            // @setenv: nothing is overwritten
            Model m; m.local = day; m.enter();
            m.freezeAt();
            const Env now = m.local;
            m.canChange = false;
            m.leave();
            CHECK(m.local == now);
        }
        {
            // Lighting only read: nothing changes
            Model m; m.local = day; m.enter();
            m.leave();
            CHECK(m.local == day);
        }
    }

    // ---- the saved open sections keep their bits: Lighting got a new one after the old six
    {
        // display order: Look, Sky and time, Lighting, Haze, Effects, Scene, Camera presets
        const unsigned expect[7] = { 0, 1, 6, 2, 3, 4, 5 };
        for (std::size_t i = 0; i < 7; ++i)
            CHECK(railBit(i) == expect[i]);
        CHECK(railBit(7) == 31u);                              // no such section: a bit nothing sets
        // a value saved before this task: Look (bit 0) and Haze (bit 2) open
        const std::uint32_t saved = (1u << 0) | (1u << 2);
        CHECK(railOpen(saved, 0) && !railOpen(saved, 1) && !railOpen(saved, 2) && railOpen(saved, 3));
        CHECK(!railOpen(saved, 4) && !railOpen(saved, 5) && !railOpen(saved, 6));
        CHECK(railOpen(saved ^ railMask(2), 2));               // toggling Lighting opens it only
        CHECK(railOpen(saved ^ railMask(2), 3));
        CHECK(railMask(7) == 0u);
    }

    // ---- the colour popover's hex field (the owner, 2026-11-29: hex as well as R / G / B)
    {
        int c[3] = { -1, -1, -1 };
        CHECK(parseHex("#A579D6", c) && c[0] == 0xa5 && c[1] == 0x79 && c[2] == 0xd6);
        CHECK(parseHex("a579d6", c) && c[0] == 0xa5 && c[1] == 0x79 && c[2] == 0xd6);
        CHECK(parseHex("#99baea", c) && c[0] == 0x99 && c[1] == 0xba && c[2] == 0xea);
        CHECK(parseHex("#abc", c) && c[0] == 0xaa && c[1] == 0xbb && c[2] == 0xcc);
        CHECK(parseHex("F0A", c) && c[0] == 0xff && c[1] == 0x00 && c[2] == 0xaa);
        CHECK(parseHex("  #000000 ", c) && c[0] == 0 && c[1] == 0 && c[2] == 0);
        CHECK(parseHex("\t#FFFFFF\n", c) && c[0] == 255 && c[1] == 255 && c[2] == 255);
        // Not a colour: c is left as it was.
        int k[3] = { 1, 2, 3 };
        for (const char* bad : { "", " ", "#", "##abc", "#ab", "#abcd", "#abcde", "#a579d", "#gggggg", "#a579d6ff",
                                 "0x123456", "# a579d6", "#a5 79d6", "red", "#-12345", "+12345", "#12345 6" })
        {
            CHECK(!parseHex(bad, k));
            CHECK(k[0] == 1 && k[1] == 2 && k[2] == 3);
        }
        CHECK(hexText(0xa5, 0x79, 0xd6) == "#A579D6");
        CHECK(hexText(0, 0, 0) == "#000000");
        CHECK(hexText(300, -4, 15) == "#FF000F");

        // The field follows the colour (a channel dragged, another row) while it is not typed in.
        HexField f;
        hexFollow(f, 255, 128, 0, false);
        CHECK(f.text == "#FF8000" && !f.error);
        hexFollow(f, 0, 128, 255, false);
        CHECK(f.text == "#0080FF" && !f.error);
        // Typing: the colour does not overwrite it.
        f.text = "#12";
        hexFollow(f, 1, 2, 3, true);
        CHECK(f.text == "#12");
        // Enter / leaving with a colour: it applies, and the field reads it in its own spelling.
        f.text = "abc";
        int rgb[3] = { 0, 0, 0 };
        CHECK(hexCommit(f, rgb) == HexCommit::Apply);
        CHECK(rgb[0] == 0xaa && rgb[1] == 0xbb && rgb[2] == 0xcc && f.text == "#AABBCC" && !f.error);
        hexFollow(f, 0xaa, 0xbb, 0xcc, false); // the colour arrives
        CHECK(f.text == "#AABBCC" && !f.error);
        // The colour it already is: nothing to write (no override of the sky for nothing).
        f.text = "#aabbcc";
        CHECK(hexCommit(f, rgb) == HexCommit::None);
        CHECK(f.text == "#AABBCC" && !f.error);
        // Not a colour: the error, the text kept as typed (rule 4.9), the colour untouched.
        f.text = "#zz0000";
        rgb[0] = rgb[1] = rgb[2] = 7;
        CHECK(hexCommit(f, rgb) == HexCommit::Error);
        CHECK(f.error && f.text == "#zz0000" && rgb[0] == 7 && rgb[1] == 7 && rgb[2] == 7);
        // ... and stays while the colour is the same (the next frames' follow does not wipe it) ...
        hexFollow(f, 0xaa, 0xbb, 0xcc, false);
        CHECK(f.error && f.text == "#zz0000");
        // ... until the colour changes some other way (a channel): the field reads it again.
        hexFollow(f, 0xaa, 0xbb, 0xcd, false);
        CHECK(!f.error && f.text == "#AABBCD");
        // An empty field is not a colour either.
        f.text = "";
        CHECK(hexCommit(f, rgb) == HexCommit::Error && f.error);
        // Esc: back to the colour, no error.
        hexCancel(f);
        CHECK(!f.error && f.text == "#AABBCD");
        // Fixing the text clears the error.
        f.text = "#zz";
        CHECK(hexCommit(f, rgb) == HexCommit::Error);
        f.text = "#102030";
        CHECK(hexCommit(f, rgb) == HexCommit::Apply && !f.error && rgb[0] == 0x10 && rgb[1] == 0x20 && rgb[2] == 0x30);
        // Another row opened: a fresh field.
        f = HexField();
        hexFollow(f, 1, 2, 3, false);
        CHECK(f.text == "#010203" && !f.error);
    }

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
