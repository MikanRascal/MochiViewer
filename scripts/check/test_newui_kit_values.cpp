// #703 Tests for the new interface's kit values (decision 11; rules 5.1, 5.2, 5.4, 5.5, 6.5, 10.2,
// 10.3): the numbers in ssnewuikitvalues.h, the token table both themes get from
// SSNewUIKit::tokens and the stylesheet the kit generates from it. The values are the boards'
// (doc/design/mockups.html, the .k tokens): semibold 600, radii 6 / 14 / 16 and concentric, a
// 28 dp bar with 22 dp controls, solid borders, surfaces at 92 / 94 % with a 12 dp blur behind every
// glass surface where the target runs it (one shared blur), Slipstream's colours (decision 18: the
// logo's purple accent, its blue for friends, its ink under the dark surfaces) and the bad colour.
#include "ssnewuikitstyle.h"
#include "ssnewuikitvalues.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <regex>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}

std::string value(const SSNewUIKit::Tokens& t, const char* name)
{
    for (const auto& [n, v] : t)
        if (n == name)
            return v;
    return "(missing)";
}

void expectToken(const SSNewUIKit::Tokens& t, const char* theme, const char* name, const char* want)
{
    const std::string got = value(t, name);
    expect(got == want, std::string(theme) + ": $" + name + " is " + got + ", the boards' value is " + want);
}

// A colour that hides nothing behind it: #rrggbb or #rrggbbff.
bool opaque(const std::string& c)
{
    return (c.size() == 7 && c[0] == '#') || (c.size() == 9 && c[0] == '#' && c.compare(7, 2, "ff") == 0);
}

// WCAG contrast of a text colour on a surface, the surface (#rrggbbaa) laid over a world of one grey (0 or 255).
double channel(int v) { const double c = v / 255.0; return c <= .04045 ? c / 12.92 : std::pow((c + .055) / 1.055, 2.4); }
void rgba(const std::string& c, double out[4])
{
    const bool hex = !c.empty() && c[0] == '#' && c.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos;
    for (int i = 0; i < 4; ++i) // a missing token ("(missing)") reads as black, so its check fails rather than throws
        out[i] = !hex ? (i == 3 ? 255 : 0) : c.size() >= size_t(3 + 2 * i) ? std::stoi(c.substr(1 + 2 * i, 2), nullptr, 16) : 255;
}
double luminance(const double rgb[3]) { return .2126 * channel(int(rgb[0] + .5)) + .7152 * channel(int(rgb[1] + .5)) + .0722 * channel(int(rgb[2] + .5)); }
double contrast(const std::string& fg, const std::string& surface, int world)
{
    double f[4], s[4], bg[3];
    rgba(fg, f);
    rgba(surface, s);
    for (int i = 0; i < 3; ++i)
        bg[i] = s[i] * (s[3] / 255) + world * (1 - s[3] / 255);
    const double a = luminance(f), b = luminance(bg);
    return (std::max(a, b) + .05) / (std::min(a, b) + .05);
}
// The same with a tint (a selected row's $selected) laid over the surface first.
double contrastOnTint(const std::string& fg, const std::string& tint, const std::string& surface, int world)
{
    double s[4], m[4];
    rgba(surface, s);
    rgba(tint, m);
    char under[10];
    int  rgb[3];
    for (int i = 0; i < 3; ++i)
    {
        const double bg = s[i] * (s[3] / 255) + world * (1 - s[3] / 255);
        rgb[i]          = int(m[i] * (m[3] / 255) + bg * (1 - m[3] / 255) + .5);
    }
    std::snprintf(under, sizeof(under), "#%02x%02x%02x", rgb[0], rgb[1], rgb[2]);
    return contrast(fg, under, world);
}

// A rule's text colour ("color: ..."; not background-color or border-color), or "".
std::string textColour(const std::string& body)
{
    static const std::regex colour("(^|[^-a-z])color:\\s*([^;}]+)");
    std::smatch m;
    return std::regex_search(body, m, colour) ? m[2].str() : std::string();
}

// The stylesheet without its comments (they may name what the kit does not do).
std::string withoutComments(std::string s)
{
    for (size_t a = s.find("/*"); a != std::string::npos; a = s.find("/*", a))
    {
        const size_t b = s.find("*/", a);
        s.erase(a, b == std::string::npos ? std::string::npos : b + 2 - a);
    }
    return s;
}

// The body of the first rule whose selector list is exactly `selector`.
std::string rule(const std::string& sheet, const std::string& selector)
{
    const std::string at = "\n" + selector + " {";
    const size_t      a  = sheet.find(at);
    if (a == std::string::npos)
        return std::string();
    const size_t b = sheet.find('}', a);
    return sheet.substr(a + at.size(), b - a - at.size());
}

void themeChecks(SSNewUIKit::Theme theme, const char* name)
{
    const bool dark = theme == SSNewUIKit::Theme::Dark;
    const SSNewUIKit::Tokens t = SSNewUIKit::tokens(theme, true);

    // ---- type: two weights, the strong one semibold (rule 5.1) ----
    expectToken(t, name, "weightStrong", "600");
    expectToken(t, name, "fontCaption", "11dp");
    expectToken(t, name, "fontBody", "13dp");
    expectToken(t, name, "fontTitle", "15dp");
    expectToken(t, name, "fontDisplay", "20dp");

    // ---- heights (rule 5.2) ----
    expectToken(t, name, "barH", "28dp");
    expectToken(t, name, "chipH", "20dp");
    expectToken(t, name, "controlH", "22dp");
    expectToken(t, name, "rowH", "28dp");
    expectToken(t, name, "denseRowH", "22dp");
    expectToken(t, name, "tabH", "28dp");

    // ---- radii by role, nested ones concentric (rule 5.4) ----
    expectToken(t, name, "radius", "6dp");
    expectToken(t, name, "radiusControl", "6dp");
    expectToken(t, name, "radiusChip", "10dp");
    expectToken(t, name, "radiusControlPill", "11dp");
    expectToken(t, name, "radiusPill", "14dp");
    expectToken(t, name, "radiusPopover", "14dp");
    expectToken(t, name, "radiusPanel", "16dp");
    expectToken(t, name, "radiusInBar", "11dp");
    expectToken(t, name, "radiusMenuRow", "8dp");
    expectToken(t, name, "radiusSegment", "4dp");
    expectToken(t, name, "radiusCamera", "10dp");

    // ---- colour (the boards' .k tokens; rule 6.5) ----
    expectToken(t, name, "text", dark ? "#e8eaed" : "#1b1d22");
    expectToken(t, name, "muted", dark ? "#aab0b8" : "#4c535d");
    // Slipstream's colours (decision 18): the accent is the logo's purple (light: the skin's deep purple), a
    // friend the logo's blue (light: the skin's deep blue); a filled button's label the logo's ink
    expectToken(t, name, "accent", dark ? "#a579d6" : "#6e48a8");
    expectToken(t, name, "onAccent", dark ? "#10151e" : "#ffffff");
    expectToken(t, name, "friend", dark ? "#99baea" : "#2b4877");
    // accent text (links): the accent a step lighter in the dark theme, so it keeps 4.5:1 on a raised
    // surface over a white world (the logo's purple is 4.2:1 there); the accent itself in the light theme
    expectToken(t, name, "accentText", dark ? "#af89db" : "#6e48a8");
    // the frame rate's top band and a setting's cheapest cost: the kit's previous blue (the maintainer's
    // round-3 call), its own token so the purple accent does not take it
    expectToken(t, name, "best", dark ? "#6aafff" : "#1858b8");
    // an object's name: amber (the boards' --chatObject, darker in the light theme for 4.5:1 over a black world; rule 6.5: script dialogs, object lines)
    expectToken(t, name, "object", dark ? "#f2b25c" : "#8f5400");
    expectToken(t, name, "bad", dark ? "#ff8a80" : "#a4231b");
    expectToken(t, name, "good", dark ? "#3ddc84" : "#176b30");
    expectToken(t, name, "warn", dark ? "#ffc857" : "#7a4f00");
    expectToken(t, name, "ok", dark ? "#3ddc84" : "#1f9d55");
    // a selection: the accent at 18 % (light 12 %); the lighter tint 10 % (light 7 %)
    expectToken(t, name, "selected", dark ? "#a579d62e" : "#6e48a81f");
    expectToken(t, name, "selectedSoft", dark ? "#a579d61a" : "#6e48a812");
    expectToken(t, name, "textSelection", dark ? "#a579d680" : "#6e48a84d");
    expectToken(t, name, "dockFill", dark ? "#a579d64d" : "#6e48a82e");
    expectToken(t, name, "field", dark ? "#00000040" : "#ffffff");

    // ---- legibility (rule 10.4, board 13): every colour text is drawn in reads on the surfaces over a white or a black world ----
    for (const char* surface : { "surface", "raised", "bar" })
        for (int world : { 0, 255 })
            for (const char* ink : { "text", "muted", "accentText", "best", "good", "warn", "bad", "friend", "object", "error" })
            {
                const double c = contrast(value(t, ink), value(t, surface), world);
                expect(c >= 4.5, std::string(name) + ": $" + ink + " on $" + surface + " over a " + (world ? "white" : "black") + " world is only " +
                                     std::to_string(c).substr(0, 4) + ":1 (text needs 4.5:1)");
            }
    // the accent as a graphic (a toggle's on part, a focus border, a slider's knob): 3:1 on every surface
    for (const char* surface : { "surface", "raised", "bar" })
        for (int world : { 0, 255 })
            expect(contrast(value(t, "accent"), value(t, surface), world) >= 3.0,
                   std::string(name) + ": $accent on $" + surface + " over a " + (world ? "white" : "black") + " world is under 3:1");
    // a selected row's text: the text colour and a friend's name on the $selected tint over a surface (the
    // accent is never text on its own tint: rule 5.5, on = tint and semibold)
    for (const char* surface : { "surface", "raised" })
        for (int world : { 0, 255 })
            for (const char* ink : { "text", "friend" })
            {
                const double c = contrastOnTint(value(t, ink), value(t, "selected"), value(t, surface), world);
                expect(c >= 4.5, std::string(name) + ": $" + ink + " on $selected over $" + surface + " over a " + (world ? "white" : "black") +
                                     " world is only " + std::to_string(c).substr(0, 4) + ":1");
            }
    // a filled button's label: $onAccent on $accent, and on the error fill (Video Studio's record button)
    expect(contrast(value(t, "onAccent"), value(t, "accent"), 0) >= 4.5, std::string(name) + ": $onAccent on $accent is under 4.5:1");
    expect(contrast(value(t, "onAccent"), value(t, "error"), 0) >= 4.5, std::string(name) + ": $onAccent on $error (the record fill) is under 4.5:1");
    // the histogram's bars ($muted) on its well, and the dots that mark state ($ok) on a surface: graphics need 3:1
    {
        double well[4];
        rgba(value(t, "histogram"), well);
        std::string solid = "#";
        char hex[3];
        for (int i = 0; i < 3; ++i) { std::snprintf(hex, sizeof(hex), "%02x", int(well[i])); solid += hex; }
        const std::string raised = value(t, "raised");
        double r[4];
        rgba(raised, r);
        // the well is a tint (its alpha) over the raised card
        double over[3];
        for (int i = 0; i < 3; ++i) over[i] = well[i] * (well[3] / 255) + r[i] * (1 - well[3] / 255);
        char card[8];
        std::snprintf(card, sizeof(card), "#%02x%02x%02x", int(over[0] + .5), int(over[1] + .5), int(over[2] + .5));
        expect(contrast(value(t, "muted"), card, 0) >= 4.5, std::string(name) + ": the histogram bars ($muted) on their well are under 4.5:1");
    }
    for (const char* surface : { "surface", "raised" })
        expect(contrast(value(t, "ok"), value(t, surface), 255) >= 3.0, std::string(name) + ": $ok on $" + surface + " is under 3:1");

    // ---- borders: a solid tint, never see-through (rule 10.2) ----
    expectToken(t, name, "border", dark ? "#2a3242" : "#d9dce1");
    expectToken(t, name, "borderStrong", dark ? "#3b4558" : "#c3c7ce");
    expect(value(t, "borderSolid") == "(missing)", std::string(name) + ": $borderSolid is folded into $borderStrong");

    // ---- surfaces: the boards' 92 % bar and 94 % raised surfaces, a 12 dp blur behind them (10.2) ----
    // the dark surfaces are the logo's ink (decision 18), the light ones unchanged
    expectToken(t, name, "bar", dark ? "#10151eeb" : "#f5f6f8eb");
    expectToken(t, name, "surface", dark ? "#10151eeb" : "#f5f6f8eb");
    expectToken(t, name, "raised", dark ? "#19202df0" : "#fffffff0");
    expectToken(t, name, "solid", dark ? "#10151eff" : "#f5f6f8ff");
    expectToken(t, name, "solidRaised", dark ? "#19202dff" : "#ffffffff");
    expectToken(t, name, "disc", dark ? "#19202d" : "#ffffff");
    expectToken(t, name, "blur", "blur(12dp)");
    for (const char* s : { "solid", "solidRaised", "border", "borderStrong", "disc" })
        expect(opaque(value(t, s)), std::string(name) + ": $" + s + " (" + value(t, s) + ") must be opaque");
    // Without the blur (HDR, large targets) nothing else changes: the blur is decoration, never backing (10.3).
    const SSNewUIKit::Tokens noBlur = SSNewUIKit::tokens(theme, false);
    expectToken(noBlur, name, "blur", "none");
    expect(noBlur.size() == t.size(), std::string(name) + ": the tables with and without the blur differ in size");
    for (const auto& [n, v] : t)
        if (n != "blur")
            expect(value(noBlur, n.c_str()) == v, std::string(name) + ": $" + n + " differs without the blur");

    // ---- the stylesheet ----
    const std::string sheet = withoutComments(SSNewUIKit::stylesheet(t));
    // the blur: every surface the boards draw as glass, only in a .glass document (they all sample the
    // one shared blur of the world, ssrmluibackdrop.h, so a small surface costs a draw, not a pass)
    expect(rule(sheet, ".glass .floatbar, .glass .popover, .glass .panel, .glass .capsule, .glass .tipcard, .glass .standpill, "
                       ".glass .pinbar, .glass .etface, .glass .pinhint, .glass .cbtn, .glass .dragchip, .glass .tnote, "
                       ".glass .ncard, .glass .nlist")
                   .find("backdrop-filter: blur(12dp)") != std::string::npos,
           std::string(name) + ": the floating bars, popovers, panels, capsules, tip cards, Stand up pill, tool tab and chips "
                               "are not blurred under .glass (the pin bar, its edge tab and its hint among them; board 5's dragged pin; a note; "
                               "board 2's cards and their list)");
    // Each glass surface has rounded corners: its clip is then its own shape, drawn straight into
    // the UI batch with the shared blur (ssbackdrop::sampleThrough Shape, no mask and no pass).
    for (const char* sel : { ".floatbar", ".popover", ".panel", ".capsule", ".tipcard", ".standpill", ".pinbar", ".edgetab .etface", ".pinhint",
                             ".cbtn", ".dragchip", ".tnote", ".ncard", ".nlist", "body.window" })
    {
        const std::string body = rule(sheet, sel);
        const size_t      at   = body.find("border-radius:");
        const std::string r    = at == std::string::npos ? std::string() : body.substr(at + 14, body.find(';', at) - at - 14);
        expect(r.find_first_of("123456789") != std::string::npos,
               std::string(name) + ": glass surface " + sel + " has no rounded corners (border-radius '" + r + "')");
    }
    expect(rule(sheet, "body.window.glass").find("backdrop-filter: blur(12dp)") != std::string::npos,
           std::string(name) + ": a .glass window is not blurred");
    // one panel style docked or floating (the maintainer's review, round 5; was board 6's raised floating panel):
    // the 92 % surface in every placement, only the docked edges differ (square, no border on the screen edge)
    expect(rule(sheet, "body.window").find("background-color: " + value(t, "surface")) != std::string::npos,
           std::string(name) + ": a window is not the 92 % surface without the blur");
    expect(rule(sheet, "body.window.docked").find("background-color") == std::string::npos,
           std::string(name) + ": a docked window has a background of its own (one style docked or floating)");
    // the tabs in a docked header read as its title: the title's size
    expect(rule(sheet, ".wdtab").find("font-size: " + value(t, "fontTitle")) != std::string::npos,
           std::string(name) + ": the docked header's tabs are not the title's size");
    const std::regex blurRule("([^{}]*)\\{[^}]*backdrop-filter:\\s*([^;}]+)");
    for (auto it = std::sregex_iterator(sheet.begin(), sheet.end(), blurRule); it != std::sregex_iterator(); ++it)
    {
        const std::string filter = (*it)[2].str();
        if (filter.rfind("none", 0) == 0)
            continue;
        std::string sels = (*it)[1].str();
        for (size_t at = 0; at <= sels.size();)
        {
            const size_t end = std::min(sels.find(',', at), sels.size());
            std::string sel = sels.substr(at, end - at);
            while (!sel.empty() && (sel.front() == ' ' || sel.front() == '\n'))
                sel.erase(0, 1);
            while (!sel.empty() && sel.back() == ' ')
                sel.pop_back();
            static const char* const kGlass[] = { ".glass .floatbar", ".glass .popover",   ".glass .panel",   ".glass .capsule",
                                                  ".glass .tipcard",  ".glass .standpill", ".glass .pinbar",  ".glass .etface",
                                                  ".glass .pinhint",  ".glass .cbtn",      "body.window.glass",
                                                  ".glass .pinbar.nobg .pin", // board 1b: No background, each pin its own glass pill
                                                  ".glass .dragchip",         // board 5: the dragged pin (.dragpin, blur 12)
                                                  ".glass .tnote",            // board 2: a note, top centre
                                                  ".glass .ncard", ".glass .nlist" }; // board 2: the cards and their list
            bool glass = false;
            for (const char* g : kGlass)
                glass |= sel == g;
            expect(glass, std::string(name) + ": '" + sel + "' is blurred (only the boards' glass surfaces are, under .glass)");
            at = end + 1;
        }
    }
    expect(sheet.find("box-shadow") == std::string::npos, std::string(name) + ": the kit has a box shadow");
    // every weight is regular or semibold, never bold (rule 5.1)
    const std::regex weight("font-weight:\\s*([^;}]+)");
    for (auto it = std::sregex_iterator(sheet.begin(), sheet.end(), weight); it != std::sregex_iterator(); ++it)
    {
        std::string w = (*it)[1].str();
        while (!w.empty() && w.back() == ' ')
            w.pop_back();
        expect(w == "600" || w == "normal" || w == "400", std::string(name) + ": font-weight " + w + " (only 400 and 600)");
    }
    // accent text is a link, nothing else (rule 5.5): names, kinds and friends are not accent
    for (const char* sel : { ".avatar-name.friend", ".opt .kind", ".msg .from", ".tab:focus", ".rchoice .cv:hover" })
    {
        const std::string c = textColour(rule(sheet, sel));
        expect(c != value(t, "accent") && c != value(t, "accentText"), std::string(name) + ": " + sel + " is in the accent");
    }
    expect(textColour(rule(sheet, ".link")) == value(t, "accentText"), std::string(name) + ": .link is not in the accent's text colour");
    // the frame rate's top band stays blue, not the purple accent (the maintainer's round-3 call)
    expect(textColour(rule(sheet, ".best")) == value(t, "best"), std::string(name) + ": .best is not $best (blue)");
    // a checked option of a select: tint and semibold in the text colour (accent text on its own tint is under 4.5:1)
    expect(textColour(rule(sheet, "select option:checked")) == value(t, "text"), std::string(name) + ": a checked option's text is not the text colour");
    // names: semibold in the text colour; a friend's (where people are listed) the friend colour
    expect(rule(sheet, ".avatar-name").find("font-weight: 600") != std::string::npos, std::string(name) + ": .avatar-name is not semibold");
    expect(rule(sheet, ".fr, .avatar-name.fr").find("color: " + value(t, "friend")) != std::string::npos,
           std::string(name) + ": .fr (a friend's name) is not the friend colour");
    expect(rule(sheet, ".fi").find(value(t, "friend")) != std::string::npos, std::string(name) + ": .fi (the friend icon) is not the friend colour");
    // friends are the friend colour alone by default (the owner, 2026-11-29): the icon (.fi) shows only under
    // .fion, which the interface puts on its documents while Mark friends with an icon (SLFriendIcon) is on
    expect(rule(sheet, ".fi").find("display: none") != std::string::npos, std::string(name) + ": .fi (the friend icon) shows by default");
    expect(rule(sheet, ".fion .fi").find("display: block") != std::string::npos,
           std::string(name) + ": .fion .fi does not show the friend icon while the setting is on");
    // destroying menu rows in the bad colour (rule 6.5)
    expect(rule(sheet, ".opt.bad, .btn.bad").find("color: " + value(t, "bad")) != std::string::npos,
           std::string(name) + ": no bad-colour class for menu rows (.opt.bad)");
    // controls 22 dp in a 28 dp bar, concentric
    expect(rule(sheet, ".chip").find("height: 20dp") != std::string::npos, std::string(name) + ": .chip is not 20 dp");
    expect(rule(sheet, ".cbtn").find("height: 22dp") != std::string::npos, std::string(name) + ": .cbtn is not 22 dp");
    expect(rule(sheet, ".st").find("height: 22dp") != std::string::npos, std::string(name) + ": .st is not 22 dp");
    expect(rule(sheet, ".tab").find("height: 28dp") != std::string::npos, std::string(name) + ": .tab is not 28 dp");
    expect(rule(sheet, ".bar .btn, .bar .cbtn, .stats .st").find("border-radius: 11dp") != std::string::npos,
           std::string(name) + ": controls in a bar are not concentric (11 dp)");
    expect(rule(sheet, ".menu .opt").find("border-radius: 8dp") != std::string::npos, std::string(name) + ": menu rows are not 8 dp");
    // camera mode keeps board 11's corners (decision 11)
    for (const char* sel : { ".cell", ".qcell", ".tipcard", ".bb" })
        expect(rule(sheet, sel).find("border-radius: 10dp") != std::string::npos, std::string(name) + ": " + sel + " lost its 10 dp corners");
    // the bottom pin bar (boards 1b, 5b): a 28 dp pill, its 22 dp pins concentric (11), the tab rounded toward the world
    expect(rule(sheet, ".pinbar").find("border-radius: 14dp") != std::string::npos, std::string(name) + ": the pin bar is not a 14 dp pill");
    expect(rule(sheet, ".pin").find("border-radius: 11dp") != std::string::npos, std::string(name) + ": pins are not concentric (11 dp)");
    expect(rule(sheet, ".edgetab .etface").find("border-radius: 6dp 6dp 0 0") != std::string::npos,
           std::string(name) + ": the edge tab is not rounded toward the world (6 dp)");
    expect(rule(sheet, ".seg").find("border-radius: 4dp") != std::string::npos, std::string(name) + ": segments are not 4 dp");
    expect(rule(sheet, ".panel").find("border-radius: 16dp") != std::string::npos, std::string(name) + ": panels are not 16 dp");
    // a field with a button inside (.infield, .fbtn): the field never squeezed by a column (in-world: the Copy button
    // stuck out above and below its address), the button inset, ghost, concentric, no border of its own
    {
        const std::string field = rule(sheet, ".infield"), button = rule(sheet, ".fbtn");
        expect(field.find("flex: 0 0 auto") != std::string::npos && field.find("height: 28dp") != std::string::npos &&
                   field.find("align-items: center") != std::string::npos && field.find("padding: 0 2dp 0 10dp") != std::string::npos,
               std::string(name) + ": .infield is not a 28 dp row that keeps its height, its button 3 dp from its right edge");
        expect(button.find("height: 22dp") != std::string::npos && button.find("border-radius: 3dp") != std::string::npos &&
                   button.find("background-color: transparent") != std::string::npos && button.find("border:") == std::string::npos &&
                   button.find("border-width") == std::string::npos && button.find("border-color") == std::string::npos,
               std::string(name) + ": .fbtn is not a 22 dp ghost with 3 dp corners and no border");
        expect(rule(sheet, ".fbtn:hover").find("background-color: " + value(t, "hover")) != std::string::npos,
               std::string(name) + ": .fbtn's hover is not the kit's hover tint");
        expect(rule(sheet, ".infield .ftext").find("text-overflow: ellipsis") != std::string::npos,
               std::string(name) + ": the text before a field's button is not ellipsised");
    }
    expect(rule(sheet, ".popover").find("border-radius: 14dp") != std::string::npos, std::string(name) + ": popovers are not 14 dp");
    expect(rule(sheet, ".popover").find("border-top-color") == std::string::npos, std::string(name) + ": popovers have a lighter top rim");
}
} // namespace

int main()
{
    using namespace sskit;

    // ---- nested corners are concentric, never below square (rule 5.4) ----
    expect(concentric(14, 3) == 11, "concentric: a 22 dp control 3 dp inside a 14 dp pill is 11");
    expect(concentric(14, 6) == 8, "concentric: a row 6 dp inside a menu is 8");
    expect(concentric(6, 2) == 4, "concentric: a segment 2 dp inside a 6 dp segmented control is 4");
    expect(concentric(16, 10) == 6, "concentric: a control 10 dp inside a panel is 6");
    expect(concentric(6, 10) == 0, "concentric: square when the inset passes the radius");
    expect(concentric(6, 6) == 0, "concentric: square at an inset equal to the radius");

    // ---- the values (decision 11) ----
    expect(kWeightStrong == 600 && kWeightRegular == 400, "weights: 400 and 600");
    expect(kBarDp == 28 && kChipDp == 20 && kControlDp == 22 && kRowDp == 28 && kDenseRowDp == 22 && kTabDp == 28,
           "heights: bar 28, chip 20, control 22, row 28, dense 22, tab 28");
    expect(kRadiusControl == 6 && kRadiusPopover == 14 && kRadiusPanel == 16, "radii: 6, 14, 16");
    expect(kRadiusPill == 14 && kRadiusControlPill == 11 && kRadiusChip == 10, "radii: a pill is half its height");
    expect(kBarInsetDp == 3, "a 22 dp control sits 3 dp inside the 28 dp bar");
    expect(kRadiusInBar == 11 && kRadiusMenuRow == 8 && kRadiusSegment == 4 && kRadiusInPanel == 6, "nested radii: 11, 8, 4, 6");
    expect(kRadiusCamera == 10, "camera mode keeps board 11's 10 dp corners");
    // a button inside a field (the confirm card's address and Copy, the owner's in-world look of 2026-11-29): the
    // field a row high, the button a control high in it, 3 dp in on every side, its corners concentric
    expect(kFieldDp == kRowDp && kFieldInsetDp == (kFieldDp - kControlDp) / 2 && kFieldInsetDp == 3,
           "a field with a button inside is a row high (28), its button a control high (22), 3 dp in");
    expect(kRadiusInField == concentric(kRadiusControl, kFieldInsetDp) && kRadiusInField == 3, "a button inside a field: 3 dp corners");

    themeChecks(SSNewUIKit::Theme::Dark, "dark");
    themeChecks(SSNewUIKit::Theme::Light, "light");

    if (gFailures)
        std::printf("%d failure(s)\n", gFailures);
    return gFailures ? 1 : 0;
}
