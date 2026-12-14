// #703 Tests for indra/newview/ssnewuistatuspop.h: the status area's popovers (decision 15, option A of
// board 15). Which popover an icon opens and what its click does; when a popover opens and leaves (the
// 0.3 s rest, the 0.3 s grace, a press held on it, right-click and keys keep it); the volume rows (order,
// names, settings, the readings); the media rows (the four places, playing first, kind and distance, the
// row's button); the camera presets (the views, then the saved ones); the graphics popover's quality
// stops and readings; where each popover's link opens Settings.
// Built and run by scripts/check/checks/newui_status_pop.py, with and without -ffast-math (the Windows
// build is /fp:fast: no "nan" in a reading).
#include "ssnewuistatuspop.h"

#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using namespace sspop;

static void parts()
{
    CHECK(kindOfPart("st-volume") == Kind::Volume);
    CHECK(kindOfPart("st-media") == Kind::Media);
    CHECK(kindOfPart("st-presets") == Kind::Graphics);
    CHECK(kindOfPart("st-camera") == Kind::Camera);
    CHECK(kindOfPart("st-gestures") == Kind::Gestures);
    CHECK(kindOfPart("st-fps") == Kind::None);
    CHECK(kindOfPart("st-money") == Kind::None);
    CHECK(kindOfPart("") == Kind::None);
    for (Kind k : { Kind::Volume, Kind::Media, Kind::Graphics, Kind::Camera, Kind::Gestures })
        CHECK(kindOfPart(partOf(k)) == k);
    CHECK(std::strcmp(nameOf(Kind::None), "") == 0);
    CHECK(std::strcmp(nameOf(Kind::Graphics), "graphics") == 0);
    CHECK(kindOfName("camera") == Kind::Camera);
    CHECK(kindOfName("nope") == Kind::None);
    // A click keeps its job: volume mutes, media plays or pauses all, the other three open their popover.
    CHECK(clickOf(Kind::Volume) == Click::MuteAll);
    CHECK(clickOf(Kind::Media) == Click::PlayPauseAll);
    CHECK(clickOf(Kind::Graphics) == Click::Open);
    CHECK(clickOf(Kind::Camera) == Click::Open);
    CHECK(clickOf(Kind::Gestures) == Click::Open);
}

static In over(Kind k)
{
    In in;
    in.over = k;
    return in;
}

static void pointing()
{
    Popovers p;
    // a rest of 0.3 s on the icon opens it, pointing: no focus, no scrim
    CHECK(!p.update(over(Kind::Volume), 10.0));
    CHECK(!p.update(over(Kind::Volume), 10.29));
    CHECK(p.update(over(Kind::Volume), 10.3));
    CHECK(p.open == Kind::Volume && p.how == How::Pointing);
    CHECK(!p.takesFocus() && !p.scrim());
    // onto the popover: it stays
    In onPop;
    onPop.overPopover = true;
    CHECK(!p.update(onPop, 10.5));
    CHECK(!p.update(onPop, 20.0));
    CHECK(p.open == Kind::Volume);
    // off both: it leaves 0.3 s later, not before
    CHECK(!p.update(In(), 21.0));
    CHECK(!p.update(In(), 21.29));
    CHECK(p.update(In(), 21.3));
    CHECK(p.open == Kind::None);
    // crossing the gap back in time keeps it
    p = Popovers();
    p.update(over(Kind::Media), 0.0);
    p.update(over(Kind::Media), 0.3);
    CHECK(p.open == Kind::Media);
    p.update(In(), 0.4);
    p.update(onPop, 0.6);
    CHECK(!p.update(In(), 0.65));
    CHECK(!p.update(In(), 0.9));
    CHECK(p.open == Kind::Media);
    CHECK(p.update(In(), 0.95));
}

static void passing()
{
    Popovers p;
    // a pointer that only passes the icon opens nothing
    p.update(over(Kind::Gestures), 0.0);
    p.update(In(), 0.2);
    p.update(over(Kind::Gestures), 0.25);
    CHECK(!p.update(over(Kind::Gestures), 0.5));
    CHECK(p.open == Kind::None);
    CHECK(p.update(over(Kind::Gestures), 0.55));
    // never while a mouse button is held, in mouselook, or with a menu open
    Popovers q;
    In held = over(Kind::Volume);
    held.buttonDown = true;
    q.update(held, 0.0);
    CHECK(!q.update(held, 1.0));
    In look = over(Kind::Volume);
    look.mouselook = true;
    q.update(look, 2.0);
    CHECK(!q.update(look, 3.0));
    In menu = over(Kind::Volume);
    menu.menu = true;
    q.update(menu, 4.0);
    CHECK(!q.update(menu, 5.0));
    CHECK(q.open == Kind::None);
}

static void switching()
{
    Popovers p;
    p.update(over(Kind::Volume), 0.0);
    p.update(over(Kind::Volume), 0.3);
    // resting on the next icon swaps the popover, as the classic pull-downs did
    p.update(over(Kind::Media), 0.4);
    CHECK(p.open == Kind::Volume);
    CHECK(p.update(over(Kind::Media), 0.7));
    CHECK(p.open == Kind::Media && p.how == How::Pointing);
}

static void heldOpen()
{
    Popovers p;
    p.update(over(Kind::Volume), 0.0);
    p.update(over(Kind::Volume), 0.3);
    // a slider pressed on it and dragged off: it stays while the button is held (rule 2.5)
    In drag;
    drag.held = true;
    drag.buttonDown = true;
    CHECK(!p.update(drag, 1.0));
    CHECK(!p.update(drag, 5.0));
    drag.over = Kind::Media; // even over another icon
    CHECK(!p.update(drag, 6.0));
    CHECK(p.open == Kind::Volume);
    // released off it: the grace runs from then
    CHECK(!p.update(In(), 7.0));
    CHECK(p.update(In(), 7.3));
}

static void pressed()
{
    Popovers p;
    // a right-click opens it at once and keeps it (a scrim, no focus)
    CHECK(p.press(Kind::Camera, How::Pressed));
    CHECK(p.open == Kind::Camera && p.how == How::Pressed);
    CHECK(p.scrim() && !p.takesFocus());
    CHECK(!p.update(In(), 1.0));
    CHECK(!p.update(In(), 9.0));
    CHECK(!p.update(over(Kind::Volume), 10.0));
    CHECK(!p.update(over(Kind::Volume), 12.0));
    CHECK(p.open == Kind::Camera);
    // again on the same icon: it closes
    CHECK(p.press(Kind::Camera, How::Pressed));
    CHECK(p.open == Kind::None);
    // a click on a popover that opened by pointing keeps it
    p.update(over(Kind::Graphics), 0.0);
    p.update(over(Kind::Graphics), 0.3);
    CHECK(p.how == How::Pointing);
    CHECK(p.press(Kind::Graphics, How::Pressed));
    CHECK(p.open == Kind::Graphics && p.how == How::Pressed);
    CHECK(!p.update(In(), 5.0));
    CHECK(p.open == Kind::Graphics);
    // a press on another icon swaps
    CHECK(p.press(Kind::Gestures, How::Pressed));
    CHECK(p.open == Kind::Gestures);
    // a menu opening closes it
    In menu;
    menu.menu = true;
    CHECK(p.update(menu, 6.0));
    CHECK(p.open == Kind::None);
}

static void keyboard()
{
    Popovers p;
    CHECK(p.press(Kind::Volume, How::Keyboard));
    CHECK(p.takesFocus() && p.scrim());
    // a key on a popover a press opened gives it the keyboard; again from the keyboard: closed
    Popovers q;
    q.press(Kind::Media, How::Pressed);
    CHECK(q.press(Kind::Media, How::Keyboard));
    CHECK(q.open == Kind::Media && q.takesFocus());
    CHECK(q.press(Kind::Media, How::Keyboard));
    CHECK(q.open == Kind::None);
    // hidden (mouselook, the bar off): closed whatever opened it
    CHECK(p.open == Kind::Volume); // (still open from the first press)
    In look;
    look.mouselook = true;
    CHECK(p.update(look, 1.0));
    CHECK(p.open == Kind::None && !p.takesFocus());
    CHECK(!p.close());
    CHECK(!p.press(Kind::None, How::Pressed));
}

static void volume()
{
    // seven rows, All first, then by how often each is changed; "Buttons" is "Interface" (rule 4.1)
    const char* labels[] = { "All", "Voice", "Music", "Media", "Sounds", "Ambient", "Interface" };
    const char* levels[] = { "AudioLevelMaster", "AudioLevelVoice", "AudioLevelMusic", "AudioLevelMedia", "AudioLevelSFX",
                             "AudioLevelAmbient", "AudioLevelUI" };
    const char* mutes[]  = { "MuteAudio", "MuteVoice", "MuteMusic", "MuteMedia", "MuteSounds", "MuteAmbient", "MuteUI" };
    CHECK(kChannelCount == 7);
    for (int i = 0; i < kChannelCount; ++i)
    {
        CHECK(std::strcmp(kChannels[i].label, labels[i]) == 0);
        CHECK(std::strcmp(kChannels[i].level, levels[i]) == 0);
        CHECK(std::strcmp(kChannels[i].mute, mutes[i]) == 0);
    }
    // the classic sliders: 0 to 1 in steps of 0.025
    CHECK(kLevel.min == 0.f && kLevel.max == 1.f && kLevel.step == 0.025f);
    CHECK(percent(0.8f) == "80%");
    CHECK(percent(1.f) == "100%");
    CHECK(percent(0.f) == "0%");
    CHECK(percent(0.6f) == "60%");
    CHECK(percent(0.125f) == "13%");
    CHECK(percent(2.f) == "100%");
    CHECK(percent(-1.f) == "0%");
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(percent(nan) == "0%");
    CHECK(volumeReading(0.4f, false) == "40%");
    CHECK(volumeReading(0.4f, true) == "Off");
    CHECK(snap(0.81f, kLevel) == 0.8f);
    CHECK(snap(0.8124f, kLevel) == 0.8f);
    CHECK(snap(0.8126f, kLevel) == 0.825f);
    CHECK(snap(3.f, kLevel) == 1.f);
    CHECK(snap(nan, kLevel) == 0.f);
    // the fill under a slider, to its thumb
    CHECK(fill(0.8f, kLevel) == "80%");
    CHECK(fill(0.f, kLevel) == "0%");
    CHECK(fill(nan, kLevel) == "0%");
    CHECK(fill(256.f, Range{ 8.f, 4096.f, 8.f }) == "6.07%");
}

static Media item(const char* id, Source s, bool inParcel, bool playing, int rank, double distance = -1.0)
{
    Media m;
    m.id       = id;
    m.name     = id;
    m.source   = s;
    m.inParcel = inParcel;
    m.playing  = playing;
    m.rank     = rank;
    m.distance = distance;
    m.timeBased = s == Source::ParcelMusic;
    return m;
}

static std::vector<std::string> ids(const std::vector<Media>& v)
{
    std::vector<std::string> out;
    for (const Media& m : v)
        out.push_back(m.id);
    return out;
}

static void media()
{
    CHECK(std::strcmp(kFilterLabels[0], "All") == 0 && std::strcmp(kFilterLabels[1], "This parcel") == 0 &&
          std::strcmp(kFilterLabels[2], "Elsewhere") == 0 && std::strcmp(kFilterLabels[3], "On avatars") == 0);
    // the classic Show list's values (panel_nearby_media.xml)
    CHECK(classicShowValue(Filter::All) == 0 && classicShowValue(Filter::ThisParcel) == 2 &&
          classicShowValue(Filter::Elsewhere) == 3 && classicShowValue(Filter::OnAvatars) == 4);
    CHECK(filterOf(2) == Filter::Elsewhere && filterOf(9) == Filter::All && filterOf(-1) == Filter::All);
    const std::vector<Media> all = { item("pmedia", Source::ParcelMedia, true, false, -2),
                                     item("music", Source::ParcelMusic, true, true, -1),
                                     item("tv", Source::Object, true, false, 0, 12.4),
                                     item("jukebox", Source::Object, true, true, 1, 8.0),
                                     item("far", Source::Object, false, false, 2, 40.0),
                                     item("pip", Source::Avatar, false, true, 3, 8.2) };
    // playing first, then the classic order (parcel media, parcel music, then nearest)
    CHECK((ids(arrange(all, Filter::All)) == std::vector<std::string>{ "music", "jukebox", "pip", "pmedia", "tv", "far" }));
    CHECK((ids(arrange(all, Filter::ThisParcel)) == std::vector<std::string>{ "music", "jukebox", "pmedia", "tv" }));
    CHECK((ids(arrange(all, Filter::Elsewhere)) == std::vector<std::string>{ "pip", "far" }));
    CHECK((ids(arrange(all, Filter::OnAvatars)) == std::vector<std::string>{ "pip" }));
    CHECK(kindText(all[0]) == "Parcel media");
    CHECK(kindText(all[1]) == "Parcel music");
    CHECK(kindText(all[3]) == "Object \xc2\xb7 8 m");
    CHECK(kindText(all[2]) == "Object \xc2\xb7 12 m");
    CHECK(kindText(all[5]) == "On an avatar \xc2\xb7 8 m");
    Media hud = item("hud", Source::Object, true, false, 4);
    CHECK(kindText(hud) == "Object");
    hud.distance = std::numeric_limits<double>::quiet_NaN();
    CHECK(kindText(hud) == "Object");
    // the row's button: a playing stream pauses, playing web media stops, the rest plays
    CHECK(rowAct(all[1]) == Act::Pause);
    Media web = all[3];
    web.timeBased = false;
    CHECK(rowAct(web) == Act::Stop);
    web.timeBased = true;
    CHECK(rowAct(web) == Act::Pause);
    CHECK(rowAct(all[0]) == Act::Play);
}

static void camera()
{
    const std::vector<std::string> names = { "Over the shoulder", "Rear View", "Dance floor", "Side View", "Front View" };
    const std::vector<Preset> rows = cameraRows(names, "Rear View");
    CHECK(rows.size() == 5);
    CHECK(rows[0].name == "Rear View" && rows[0].label == "Rear view" && rows[0].view && rows[0].on);
    CHECK(rows[1].name == "Front View" && rows[1].label == "Front view" && rows[1].view && !rows[1].on);
    CHECK(rows[2].name == "Side View" && rows[2].label == "Side view" && rows[2].view);
    CHECK(rows[3].name == "Over the shoulder" && rows[3].label == "Over the shoulder" && !rows[3].view);
    CHECK(rows[4].name == "Dance floor" && !rows[4].view && !rows[4].on);
    CHECK(savedCount(rows) == 2);
    CHECK(cameraRows({}, "").empty());
    const std::vector<Preset> mine = cameraRows({ "Dance floor" }, "Dance floor");
    CHECK(mine.size() == 1 && mine[0].on && !mine[0].view && savedCount(mine) == 1);
}

static void graphics()
{
    // Quality and speed: seven stops, four named (Low, Mid, High, Ultra)
    CHECK(kQualityStops == 7);
    CHECK(std::strcmp(qualityName(0), "Low") == 0);
    CHECK(std::strcmp(qualityName(1), "") == 0);
    CHECK(std::strcmp(qualityName(2), "Mid") == 0);
    CHECK(std::strcmp(qualityName(4), "High") == 0);
    CHECK(std::strcmp(qualityName(6), "Ultra") == 0);
    CHECK(std::strcmp(qualityName(7), "") == 0);
    CHECK(qualityStop(4.4f) == 4 && qualityStop(9.f) == 6 && qualityStop(-3.f) == 0);
    CHECK(qualityStop(std::numeric_limits<float>::quiet_NaN()) == 0);
    // draw distance, complexity, brightness: the classic sliders' ranges and readings
    CHECK(kDrawDistance.min == 8.f && kDrawDistance.max == 4096.f && kDrawDistance.step == 8.f);
    CHECK(metres(256.f) == "256 m");
    CHECK(kComplexity.min == 1.f && kComplexity.max == 101.f && kComplexity.step == 1.f);
    CHECK(complexityText(101) == "No limit");
    CHECK(complexityText(100) == "350K");
    CHECK(complexityText(1) == "20K");
    CHECK(complexityText(0) == "20K");
    CHECK(kBrightness.min == 0.5f && kBrightness.max == 4.f && kBrightness.step == 0.1f);
    CHECK(tenths(1.f) == "1.0");
    CHECK(tenths(2.25f) == "2.3" || tenths(2.25f) == "2.2");
    CHECK(tenths(std::numeric_limits<float>::quiet_NaN()) == "0.0");
    // the upscaler choices: the classic list, DLSS (7 to 11) only where it runs
    CHECK(kUpscalerCount == 17);
    CHECK(kUpscalers[0].value == 0 && std::strcmp(kUpscalers[0].label, "Off (native)") == 0);
    CHECK(kUpscalers[16].value == 16);
    for (int i = 0; i < kUpscalerCount; ++i)
        CHECK(kUpscalers[i].value == i && upscalerNeedsDlss(i) == (i >= 7 && i <= 11));
}

static void links()
{
    // each popover's link: where it opens Settings (ssnewuisearchroute.h's placementOf)
    CHECK(std::strcmp(linkOf(Kind::Volume).label, "Sound and media settings") == 0);
    CHECK(std::strcmp(linkOf(Kind::Volume).control, "enable_music") == 0);
    CHECK(std::strcmp(linkOf(Kind::Media).label, "Media settings") == 0);
    CHECK(std::strcmp(linkOf(Kind::Media).control, "enable_media") == 0);
    CHECK(std::strcmp(linkOf(Kind::Graphics).label, "Graphics settings") == 0);
    CHECK(std::strcmp(linkOf(Kind::Graphics).setting, "RenderQualityPerformance") == 0);
    CHECK(std::strcmp(linkOf(Kind::Camera).label, "Camera position settings") == 0);
    CHECK(std::strcmp(linkOf(Kind::Camera).floater, "prefs_view_advanced") == 0);
    CHECK(std::strcmp(linkOf(Kind::Gestures).label, "Manage gesture sets") == 0);
    CHECK(std::strcmp(linkOf(Kind::Gestures).floater, "gesture_sets") == 0);
    CHECK(linkOf(Kind::Gestures).classic);
    CHECK(!linkOf(Kind::Volume).classic);
}

static void placement()
{
    // owner, in-game 2026-11-29: centred under the icon where it fits, shifted only as far as needed
    CHECK(widthOf(Kind::Volume) == 292.f && widthOf(Kind::Media) == 340.f && widthOf(Kind::Graphics) == 364.f &&
          widthOf(Kind::Camera) == 224.f && widthOf(Kind::Gestures) == 224.f && widthOf(Kind::None) == 0.f);
    CHECK(centredLeft(600.f, 224.f, 1280.f) == 488.f);           // room: centred on the icon
    CHECK(centredLeft(1200.f, 224.f, 1280.f) == 1280.f - 4.f - 224.f); // the right edge: in by 4 dp
    CHECK(centredLeft(1279.f, 340.f, 1280.f) == 936.f);
    CHECK(centredLeft(50.f, 224.f, 1280.f) == 4.f);               // the left edge
    CHECK(centredLeft(100.f, 400.f, 300.f) == 4.f);               // wider than the window: from its left
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(centredLeft(nan, 224.f, 1280.f) == 1280.f - 4.f - 224.f); // no icon box: at the right edge
    // above the status area when it sits in the window's lower half (the top bar at the bottom)
    CHECK(!opensAbove(4.f, 36.f, 720.f));
    CHECK(opensAbove(680.f, 712.f, 720.f));
}

static void mediaNames()
{
    // the title where there is one; else the address without its scheme; the tip holds both
    CHECK(mediaLabel("Lantern Radio", "https://radio.example/stream") == "Lantern Radio");
    CHECK(mediaLabel("", "https://suppon.itch.io/spolous") == "suppon.itch.io/spolous");
    CHECK(mediaLabel("https://suppon.itch.io/spolous", "https://suppon.itch.io/spolous") == "suppon.itch.io/spolous");
    CHECK(mediaLabel("", "http://example.com/") == "example.com");
    CHECK(mediaLabel("", "HTTPS://Example.com/a") == "Example.com/a");
    CHECK(mediaLabel("", "") == "Untitled media");
    CHECK(mediaTip("Lantern Radio", "https://radio.example/stream") == "Lantern Radio\nhttps://radio.example/stream");
    CHECK(mediaTip("", "https://suppon.itch.io/spolous") == "https://suppon.itch.io/spolous");
    CHECK(mediaTip("https://a.b/c", "https://a.b/c") == "https://a.b/c");
}

int main()
{
    placement();
    mediaNames();
    parts();
    pointing();
    passing();
    switching();
    heldOpen();
    pressed();
    keyboard();
    volume();
    media();
    camera();
    graphics();
    links();
    if (failures)
        std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
