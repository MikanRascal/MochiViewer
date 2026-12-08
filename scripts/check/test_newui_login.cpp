// #703 Tests for the login card's rules (indra/newview/ssnewuilogin.h): which surface shows (the card, or the
// classic panel as the fallback), what the card shows per state (saved accounts, the Options fold, Grid, Start in
// VR), the local errors, the password and its stored-hash filler, Remember me, the Modern/Classic choice and the
// backdrop (the Flow light, the last screen) with its drift.
#include "ssnewuilogin.h"
#include "ssnewuiloginblur.h"
#include "ssnewuilogindocs.h"

#include <cmath>

#include <algorithm>
#include <cstdio>
#include <vector>
#include <string>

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
} // namespace

int main()
{
    using namespace sslogin;

    // ---- which surface: the card, or the classic panel when the host cannot run ----
    {
        expect(surface(true, true, false) == Surface::Card, "the panel would show, the host is usable: the card");
        expect(surface(true, false, false) == Surface::Classic, "the host cannot run: the classic panel (nobody locked out)");
        expect(surface(true, true, true) == Surface::Classic, "the card's document never came up: the classic panel");
        expect(surface(false, true, false) == Surface::None, "the panel would not show (in world, connecting): neither");
        expect(surface(false, false, true) == Surface::None, "no panel wanted: neither, whatever the host");
        expect(wantsHost(Surface::Card) && !wantsHost(Surface::Classic) && !wantsHost(Surface::None),
               "only the card holds the host's login reason");
    }

    // ---- what the card shows ----
    {
        Shown none = shown(false, false, false, false);
        expect(!none.chips && !none.grid && !none.vr && !none.optionsBody, "first launch: no chips, options folded");
        Shown saved = shown(true, false, false, false);
        expect(saved.chips, "saved accounts: the chips show");
        Shown open = shown(false, true, true, true);
        expect(open.optionsBody && open.grid && open.vr, "options open: Grid and Start in VR when available");
        Shown noVr = shown(false, true, true, false);
        expect(noVr.optionsBody && !noVr.vr, "Start in VR only when available");
        Shown folded = shown(false, false, true, true);
        expect(!folded.optionsBody && !folded.grid && !folded.vr, "options folded: none of their rows");
        Shown oneGrid = shown(false, true, false, true);
        expect(oneGrid.optionsBody && !oneGrid.grid, "Grid only when the panel would show it");
    }

    // ---- the local errors: name first, then password ----
    {
        Password typed{false, true, "secret"};
        expect(check("", typed) == Error::EmptyName, "an empty name: its error");
        expect(check("   \t", typed) == Error::EmptyName, "a name of only spaces is empty");
        expect(check("Ann Resident", typed) == Error::None, "a name and a password: no error");
        Password blank{false, false, ""};
        expect(check("ann", blank) == Error::EmptyPassword, "no password and none stored: its error");
        expect(check("", blank) == Error::EmptyName, "both empty: the name's error first");
        Password stored{true, false, ""};
        expect(check("ann", stored) == Error::None, "a stored password (the filler): no error");
        Password cleared{true, true, ""};
        expect(check("ann", cleared) == Error::EmptyPassword, "a stored password the user cleared: its error");
    }

    // ---- the password and the stored-hash filler ----
    {
        Password stored{true, false, ""};
        expect(!sendTyped(stored), "a stored password untouched: the panel keeps its filler (the hash is sent)");
        expect(!canShow(stored), "the filler cannot be shown (it is not the password)");
        Password edited = typedInto(stored, "n");
        expect(edited.modified && edited.text == "n" && edited.stored, "typing into the filler replaces it, modified");
        expect(sendTyped(edited) && canShow(edited), "a typed password is sent (and may be shown)");
        Password fresh{false, false, ""};
        Password t = typedInto(fresh, "abc");
        expect(sendTyped(t) && t.text == "abc", "no stored hash: the typed password is sent");
        expect(!canShow(fresh), "nothing typed: nothing to show");
        Password reset = accountChosen(edited, true);
        expect(reset.stored && !reset.modified && reset.text.empty(), "choosing a saved account with a hash: the filler again");
        Password none = accountChosen(edited, false);
        expect(!none.stored && !none.modified && none.text.empty(), "choosing a saved account without a hash: empty");
        expect(capsWarning(true, true) && !capsWarning(true, false) && !capsWarning(false, true),
               "Caps Lock warns only while the password field has focus");
    }

    // ---- Remember me: a listed account cannot be un-remembered (the panel refuses, with its notice) ----
    {
        expect(rememberAfter(false, true, false) == Remember::Refused, "un-ticking a listed account: refused");
        expect(rememberAfter(false, true, true) == Remember::Off, "the first login of this install may un-tick");
        expect(rememberAfter(false, false, false) == Remember::Off, "a new name may un-tick");
        expect(rememberAfter(true, true, false) == Remember::On, "ticking is always fine");
    }

    // ---- Modern / Classic ----
    {
        expect(choiceFor(2) == Choice::Modern && choiceFor(0) == Choice::Classic && choiceFor(1) == Choice::Classic,
               "the control shows the saved UIRenderer");
        expect(choiceFor(9) == Choice::Modern, "an out-of-range UIRenderer is the new interface (as the host reads it)");
        expect(rendererFor(Choice::Modern, 0) == 2 && rendererFor(Choice::Modern, 1) == 2, "Modern is 2");
        expect(rendererFor(Choice::Classic, 2) == 0 && rendererFor(Choice::Classic, 0) == 0, "Classic is 0");
        expect(rendererFor(Choice::Classic, 1) == 1, "Classic keeps the classic-on-RmlUi renderer when that was saved");
    }

    // ---- the backdrop (the owner's tuned browser demo, 2026-11-29: Downloads/ui-v4/login/demo/index.html) ----
    {
        expect(backdrop(false) == Backdrop::Flow, "no last screen: the Flow light over the base (Modern and Classic alike)");
        expect(backdrop(true) == Backdrop::Snapshot, "an account with a last screen: that");
        // Classic looks as Modern does, only standing still (owner 2026-12-02: no duller than Modern)
        const std::string rml = SSNewUILoginDocs::kLoginRml;
        expect(rml.find("class=\"wash\"") == std::string::npos && rml.find("#bd.classic") == std::string::npos &&
                   rml.find("data-if=\"flow\"") == std::string::npos,
               "Classic: no dull wash, no darker shade, the Flow light shown");
        // the approved values
        expect(kBlurCssPx == 6.f && kSaturation == 1.f && kDarkness == 0.38f && kVignette == 0.75f,
               "the last screen: blur 6 px, saturation 100 %, darkness 38 %, vignette 75 %");
        const Shade sh = shade(kDarkness, kVignette);
        expect(std::fabs(sh.centre - 0.095f) < 1e-4f && std::fabs(sh.mid - 0.38f) < 1e-4f && std::fabs(sh.edge - 0.659f) < 1e-4f,
               "the shade: the demo's #shade formula (d(1-v), d, d + (1-d) v 0.6)");
        expect(shadeRcss() == "radial-gradient(ellipse farthest-corner at 50% 45%, $base18 0%, $base61 55%, $basea8 100%)",
               "the shade as RCSS over the kit's base");
        expect(std::string(SSNewUILoginDocs::kLoginRml).find(shadeRcss()) != std::string::npos,
               "the document's shade is that gradient");
        expect(kFlowOverPicture == 0.45f && kFlowBare == 0.60f && flowStrength(true) == 0.45f && flowStrength(false) == 0.60f,
               "Flow at 45 % over the last screen, 60 % over the bare base");
        // motion
        expect(backdropMoves(Choice::Modern, false) && !backdropMoves(Choice::Modern, true) && !backdropMoves(Choice::Classic, false),
               "Modern moves; reduce motion and Classic do not");
        expect(backdropRuns(Choice::Modern, false, true) && !backdropRuns(Choice::Modern, false, false),
               "an unfocused window pauses the clock");
        expect(parallaxOn(Choice::Modern, true, false) && !parallaxOn(Choice::Modern, false, false) &&
                   !parallaxOn(Choice::Modern, true, true) && !parallaxOn(Choice::Classic, true, false),
               "the parallax: Modern with a last screen, unless reduce motion");
        // the drift: 1.04 -> 1.14, -2.5 % / -1.5 %, 46 s ease-in-out, alternate
        const Pose d0 = driftPose(0.f, 1600.f, 900.f), d1 = driftPose(46.f, 1600.f, 900.f), dh = driftPose(23.f, 1600.f, 900.f);
        expect(std::fabs(d0.scale - 1.04f) < 1e-4f && std::fabs(d0.x) < 1e-3f && std::fabs(d0.y) < 1e-3f, "the drift starts at scale 1.04");
        expect(std::fabs(d1.scale - 1.14f) < 1e-4f && std::fabs(d1.x + 40.f) < 1e-2f && std::fabs(d1.y + 13.5f) < 1e-2f,
               "after 46 s: scale 1.14, -2.5 % / -1.5 % (40 / 13.5 px at 1600 x 900)");
        expect(std::fabs(dh.scale - 1.09f) < 1e-3f, "half way (ease-in-out is symmetric): 1.09");
        expect(std::fabs(driftPose(69.f, 1600.f, 900.f).scale - dh.scale) < 1e-3f && std::fabs(driftPose(92.f, 1600.f, 900.f).scale - 1.04f) < 1e-4f,
               "alternate: back to 1.04 after 92 s");
        expect(std::fabs(cubicBezier(0.42f, 0.f, 0.58f, 1.f, 0.25f) - 0.129f) < 0.005f, "ease-in-out is CSS's cubic-bezier(.42,0,.58,1)");
        // the parallax: +-9 px / +-6 px at 1600 px wide, scaled to the window; scale 1.03
        const Pose pl = parallaxTarget(0.f, 0.f, 1600.f, 900.f), pr = parallaxTarget(1600.f, 900.f, 1600.f, 900.f);
        expect(std::fabs(pl.x - 9.f) < 1e-3f && std::fabs(pl.y - 6.f) < 1e-3f && std::fabs(pr.x + 9.f) < 1e-3f && std::fabs(pr.y + 6.f) < 1e-3f &&
                   pl.scale == 1.03f,
               "the pointer top left: the picture shifts +9 / +6 px (opposite), scale 1.03");
        expect(std::fabs(parallaxTarget(0.f, 0.f, 3200.f, 1800.f).x - 18.f) < 1e-3f, "twice the width: twice the shift");
        expect(std::fabs(follow(0.f, 10.f, 0.45f) - 10.f * (1.f - std::exp(-0.45f / kParallaxTau))) < 1e-4f && follow(0.f, 10.f, 0.45f) > 8.5f,
               "the follow eases like the 0.9 s transition (~90 % in 0.45 s)");
        // the Flow fields: the demo's formulas
        {
            const float W = 1600.f, H = 900.f, L = std::hypot(W, H), t = 30.f;
            for (int i = 0; i < kFlowFields; ++i)
            {
                const FlowField f = flowField(i, t, W, H);
                const float u = std::fmod(t * (0.018f + 0.006f * float(i)) + float(i) * 0.23f, 1.4f) - 0.7f;
                expect(std::fabs(f.x - u * L) < 0.01f, "a field drifts along the diagonal at 0.018 + 0.006 i of it a second, wrapping");
                expect(std::fabs(f.y - (std::sin(t * 0.07f + float(i) * 1.7f) * 0.28f + (float(i) - 2.f) * 0.12f) * H) < 0.01f,
                       "and sways across it");
                expect(std::fabs(f.sx * kFlowRx * L - (0.55f + 0.15f * std::sin(t * 0.11f + float(i))) * L) < 0.05f &&
                           std::fabs(f.sy * kFlowRy * H - (0.16f + 0.05f * std::cos(t * 0.13f + float(i) * 2.f)) * H) < 0.05f,
                       "its radii breathe as the demo's rx / ry");
            }
            expect(flowField(0, 0.f, W, H).opacity < 0.01f && flowField(3, 0.f, W, H).opacity > 0.99f,
                   "a field at the end of its path is faded out (no pop at the wrap); mid-path: full");
            expect(kFlowAngle == -0.42f && kFlowColours[0] == 0xa579d6 && kFlowColours[1] == 0x3a5bb0 && kFlowColours[2] == 0x99baea &&
                       kFlowColours[3] == 0x6e48a8 && kFlowColours[4] == 0x5aaad2,
                   "the logo's diagonal; accent purple, deep blue, the logo's light blue, deep purple, teal-blue");
            const Box b = flowBox(W, H);
            expect(std::fabs(b.w - 2.f * 1.3f * 0.55f * L) < 0.1f && std::fabs(b.h - 2.f * 1.3f * 0.16f * H) < 0.1f &&
                       std::fabs(b.left + b.w / 2.f - W / 2.f) < 0.1f,
                   "a field's element: centred, its mean radii with room for the blur");
        }
        // the profile: the demo's falloff ((1 - r)^2: its canvas gradient to transparent black is unpremultiplied) blurred
        // by its 36 px (a quarter of a field's half height)
        {
            for (int k = 0; k + 1 < kFlowStops; ++k)
            {
                const double r = double(k) * kFlowReach / double(kFlowStops - 1), s = kFlowBlur;
                double sum = 0.0;
                const int n = 3000;
                for (int j = 0; j <= n; ++j)
                {
                    const double x = -1.5 + 3.0 * j / n, w = std::exp(-x * x / (2 * s * s)), c = std::pow(std::max(0.0, 1.0 - std::fabs(r - x)), 2.0);
                    sum += w * c * (3.0 / n) * (j == 0 || j == n ? 0.5 : 1.0);
                }
                expect(std::fabs(sum / (s * std::sqrt(2 * 3.14159265358979)) - kFlowProfile[k]) < 0.005, "kFlowProfile is the blurred falloff");
            }
            expect(kFlowProfile[kFlowStops - 1] == 0.f, "and ends at nothing");
            const std::string deco = flowDecorator(0, 0.45f);
            expect(deco.rfind("radial-gradient(ellipse closest-side, #a579d626 0.0%", 0) == 0 && deco.find("#a579d600 100.0%)") != std::string::npos,
                   "field 0 at 45 %: the accent at 0.66 x 0.5 x 0.45 (0x26) to nothing");
            expect(flowDecorator(2, 0.6f).find("#99baea33 0.0%") != std::string::npos, "the bare base: 60 %");
        }
    }

    // ---- when the panel is seen (the card stands in for it): the login screen, or a login prompt over it ----
    {
        expect(panelSeen(true, true, false, false), "the login screen: seen");
        expect(panelSeen(true, true, false, true), "the login screen under a progress view that is going: still seen");
        expect(!panelSeen(true, false, false, true), "connecting (the progress view over it): not seen");
        expect(panelSeen(true, false, false, false), "a login step with the progress view hidden (MFA, terms): seen behind it");
        expect(!panelSeen(true, false, true, false), "in world: never");
        expect(!panelSeen(false, true, false, false), "no panel: nothing to stand in for");
    }

    // ---- the card's document never came up: the classic panel after a wait, so nobody is locked out ----
    {
        expect(cardFailed(true, false, 0.f, 0u), "the host said the card did not start: failed at once");
        expect(!cardFailed(false, false, 1.f, 30u), "not up yet, a moment in: wait");
        // 2026-11-29, the owner's first launch: the login screen at 21:24:42 while startup pipelines compiled for
        // seconds (few, slow frames); the card was given up at 4 s. A cold start's compile is not a failure.
        expect(!cardFailed(false, false, 4.5f, 40u), "4.5 s of a startup compile, few frames: still waiting");
        expect(!cardFailed(false, false, kCardWait + 1.f, 60u), "long, but few frames drawn: still waiting");
        expect(!cardFailed(false, false, 8.f, kCardFrames + 10u), "many frames, but not long: still waiting");
        expect(cardFailed(false, false, kCardWait + 0.5f, kCardFrames + 1u), "long and many frames, not up: the classic panel");
        expect(!cardFailed(false, true, kCardWait + 9.f, kCardFrames + 9u), "it came up: never failed by waiting");
    }

    // ---- the password across the user's other edits ----
    {
        Password typed{false, true, "secret"};
        Password afterName = afterNameTyped(typed);
        expect(afterName.modified && afterName.text == "secret", "a typed password stays when the name is edited");
        Password filler{true, false, ""};
        Password gone = afterNameTyped(filler);
        expect(!gone.stored && !gone.modified && gone.text.empty(), "the stored filler goes with the account it belonged to");
        expect(check("bob", gone) == Error::EmptyPassword, "...so Log in asks for the password of the new name");
        Password overFiller = typedInto(filler, "x");
        expect(afterNameTyped(overFiller).text == "x", "typed over a filler: kept as typed");

        expect(afterRefresh(typed, false, true).text == "secret", "the panel still holds what was typed: kept");
        Password dropped = afterRefresh(typed, false, false);
        expect(!dropped.modified && dropped.text.empty(), "the panel lost it (another account): the card follows");
        Password refilled = afterRefresh(typed, true, false);
        expect(refilled.stored && !refilled.modified && refilled.text.empty(), "the panel shows a filler: stored, untouched");
        expect(!afterRefresh(filler, true, true).modified, "nothing typed: a refresh never invents a typed password");
    }

    // ---- Remember me and the stored password ----
    {
        expect(rememberPasswordAfter(Remember::On, false), "ticking Remember me keeps the password too (one click next time)");
        expect(!rememberPasswordAfter(Remember::Off, true), "un-ticking forgets the password");
        expect(rememberPasswordAfter(Remember::Refused, true) && !rememberPasswordAfter(Remember::Refused, false),
               "a refused un-tick leaves the password setting as it was");
    }

    // ---- the text input: a password text input (no IME) for the password, never none ----
    {
        expect(fieldInput("lpass") == FieldInput::Password && fieldInput("lpassv") == FieldInput::Password,
               "the password (and its shown copy): password text input (characters arrive, no IME)");
        expect(fieldInput("lname") == FieldInput::Text && fieldInput("lregion") == FieldInput::Text,
               "the username and the region: text input with the IME (committed text)");
        expect(fieldInput("") == FieldInput::Text, "no field: text (a field taking the focus decides)");
    }

    // ---- the first field to take the keyboard (LLPanelLogin::giveFocus) ----
    {
        expect(firstFocus("", Password{}) == Focus::Name, "no name: the name");
        expect(firstFocus("ann", Password{}) == Focus::Password, "a name and no password: the password");
        expect(firstFocus("ann", Password{true, false, ""}) == Focus::Name, "a stored password: the name (one click to Log in)");
        expect(firstFocus("ann", Password{false, true, "x"}) == Focus::Name, "both filled: the name");
        expect(firstFocus("ann", Password{true, false, ""}, true) == Focus::Password, "after a failed login: the password");
        expect(firstFocus("", Password{true, false, ""}, true) == Focus::Name, "after a failed login with no name: the name");
    }

    // ---- one button (L3): a saved account whose password is remembered ----
    {
        const Password kept{true, false, ""};
        expect(oneButton(true, kept, false, false), "a saved account with a stored password: one button, no fields");
        expect(!oneButton(false, kept, false, false), "a new name (the Add chip, or no saved accounts): the fields");
        expect(!oneButton(true, Password{}, false, false), "a saved account without a stored password: the fields");
        expect(!oneButton(true, kept, true, false), "the account's last login failed: the fields");
        expect(!oneButton(true, kept, false, true), "the name or Change clicked: the fields");
        expect(!oneButton(true, Password{true, true, "x"}, false, false), "a password typed: the fields (it stays in view)");

        expect(failedFor("Wrong password.", "ann.resident", "ann.resident"), "the failed login was this account's");
        expect(failedFor("Wrong password.", "Ann.Resident", "ann.resident"), "names compare without case (as the grid's)");
        expect(!failedFor("Wrong password.", "ann.resident", "bob.resident"), "another account: not failed");
        expect(!failedFor("", "ann.resident", "ann.resident"), "no message: not failed");
        expect(!failedFor("Wrong password.", "", ""), "no name at the failure: not an account's");

        // After the failure the password field is empty: what the user typed goes (and the panel's copy with it,
        // sendTyped); a stored hash is untouched (the panel keeps its filler and sends it again, as before).
        const Password typed = afterFailure(Password{false, true, "wrong"});
        expect(typed.modified && typed.text.empty() && sendTyped(typed), "a typed password: emptied, the panel emptied too");
        expect(check("ann", typed) == Error::EmptyPassword, "...so Log in asks for it again");
        const Password stored = afterFailure(kept);
        expect(stored.stored && !stored.modified && stored.text.empty() && !sendTyped(stored), "a stored hash: the filler stays the panel's");
        expect(check("ann", stored) == Error::None && !canShow(stored), "...Log in sends the hash again; Show never shows it");
    }

    // ---- the account's last screen (LLAppViewer::saveFinalSnapshot) ----
    {
        expect(screenLastPath("C:\\Users\\x\\SL", "\\", "ann_resident", true, "agni") == "C:\\Users\\x\\SL\\ann_resident\\screen_last.png",
               "the production grid: screen_last.png in the account's folder");
        expect(screenLastPath("/home/x/.sl", "/", "Ann Resident", false, "OSGrid") == "/home/x/.sl/ann_resident/screen_last.osgrid.png",
               "another grid: its id in the name; the folder in lower case with _ for spaces (setLindenUserDir)");
        expect(screenLastPath("/home/x/.sl", "/", "", true, "agni").empty(), "no account: no file");
    }

    // ---- the account's initials (chips without a picture) ----
    {
        expect(initials("Ann Resident") == "AR", "two words: both initials");
        expect(initials("ann.resident") == "AR", "a dotted name: both parts");
        expect(initials("ann") == "A", "one word: one initial");
        expect(initials("  ") == "?", "nothing: a question mark");
    }

    // ---- the first-launch chooser (L1): once, before the first login, never for a long-time user ----
    {
        expect(chooserShows(false, true, false, false), "a fresh install, nothing chosen: the chooser");
        expect(!chooserShows(true, true, false, false), "chosen (Continue or Escape) once: never again");
        expect(!chooserShows(false, false, false, false), "logged in with this install before: already chosen");
        expect(!chooserShows(false, true, true, false), "saved accounts: an existing install, already chosen");
        expect(!chooserShows(false, true, false, true), "a UIRenderer set by hand: already chosen");
        expect(chooserAnswer(Choice::Classic, false) == Choice::Classic, "Continue saves the selected tile");
        expect(chooserAnswer(Choice::Modern, false) == Choice::Modern, "Continue on the default: Modern");
        expect(chooserAnswer(Choice::Classic, true) == Choice::Modern, "Escape keeps the default, Modern");
        expect(rendererFor(chooserAnswer(Choice::Modern, true), 0) == 2, "Escape on a fresh install saves the new interface (2)");
    }

    // ---- the account's cached picture: files ----
    {
        expect(picturePath("C:/x/SL", "/", "Ann Resident", true, "agni") == "C:/x/SL/ann_resident/login_picture.png",
               "the production grid: login_picture.png in the account's folder");
        expect(pictureInfoPath("/h/.sl", "/", "ann", false, "OSGrid") == "/h/.sl/ann/login_picture.osgrid.json",
               "another grid: its id in the name (a same-named account elsewhere shares the folder)");
        expect(picturePath("/h", "/", "", true, "agni").empty(), "no account: no file");
        expect(screenLastPath("/h", "/", "ann", false, "Aditi") == "/h/ann/screen_last.aditi.png", "screen_last unchanged");
    }

    // ---- the picture: square, ~128 px ----
    {
        Crop c = pictureCrop(512, 384);
        expect(c.x == 64 && c.y == 0 && c.side == 384 && c.out == kPictureSize, "a wide picture: its centre square, 128 px");
        Crop t = pictureCrop(64, 100);
        expect(t.x == 0 && t.y == 18 && t.side == 64 && t.out == 64, "a small picture: never scaled up");
        expect(pictureCrop(0, 10).side == 0, "no pixels: nothing");
        expect(!pictureReady(64, 64, false) && pictureReady(128, 256, false) && pictureReady(32, 32, true),
               "the decode is used once 128 px across, or at its last level");
    }

    // ---- in world: write once per login, only when it changed ----
    {
        const std::string a = "11111111-2222-3333-4444-555555555555", b = "66666666-7777-8888-9999-aaaaaaaaaaaa";
        const std::string nul = "00000000-0000-0000-0000-000000000000";
        expect(pictureStep(a, a, true) == PictureStep::Keep, "the same picture, cached: nothing written");
        expect(pictureStep(b, a, true) == PictureStep::Write, "a new picture: written");
        expect(pictureStep(a, a, false) == PictureStep::Write, "the file went: written again");
        expect(pictureStep(nul, a, true) == PictureStep::Remove, "the picture removed from the profile: the cache goes (initials)");
        expect(pictureStep(nul, nul, false) == PictureStep::Keep && pictureStep("", a, false) == PictureStep::Keep,
               "no picture and nothing cached: nothing to do");
    }

    // ---- in world: asking for the profile (2026-11-29 in-world test: no picture was ever written, nothing logged) ----
    {
        expect(profileAsk(true) == ProfileAsk::Cap, "the region has the AgentProfile capability: ask through it (as the profile does)");
        expect(profileAsk(false) == ProfileAsk::Legacy, "no capability (yet, or OpenSim): the UDP request");
        expect(profileAskAgain(ProfileAsk::Cap, false) == ProfileAsk::Legacy, "the capability never answered: the UDP request, once");
        expect(profileAskAgain(ProfileAsk::Cap, true) == ProfileAsk::None && profileAskAgain(ProfileAsk::Legacy, false) == ProfileAsk::None,
               "answered, or the UDP request already tried: nothing more (a warning)");
        // The folder the in-world writer uses (LLDir::setLindenUserDir: the login name, lower case, spaces to '_') is the one
        // the card reads at the next launch.
        expect("C:/x/SL/theslowly_resident/" + accountFileName(true, "Agni", "login_picture", "png") ==
                   picturePath("C:/x/SL", "/", "TheSlowly Resident", true, "Agni"),
               "the picture written in world is the one the chip reads at the next launch");
        expect("C:/x/SL/theslowly_resident/" + accountFileName(false, "OSGrid", "login_picture", "json") ==
                   pictureInfoPath("C:/x/SL", "/", "TheSlowly Resident", false, "OSGrid"),
               "and its info file, off the production grid too");
    }

    // ---- the info file beside the picture (login_picture.json) ----
    {
        PictureInfo i;
        i.agentId = "11111111-2222-3333-4444-555555555555";
        i.imageId = "66666666-7777-8888-9999-aaaaaaaaaaaa";
        i.fetched = 1764400000;
        i.aspect  = 1.5f;
        PictureInfo r = parsePictureInfo(pictureInfoJson(i));
        expect(r.agentId == i.agentId && r.imageId == i.imageId && r.fetched == i.fetched && r.aspect > 1.49f && r.aspect < 1.51f,
               "the info file reads back what was written");
        PictureInfo bad = parsePictureInfo("{\"agent_id\":\"../../etc\",\"fetched\":\"x\"}");
        expect(bad.agentId.empty() && bad.fetched == 0 && bad.aspect == 1.f, "a damaged file: no id, never fetched, square");
        expect(parsePictureInfo("").agentId.empty(), "no file: nothing");
        expect(isUuid("11111111-2222-3333-4444-555555555555") && !isUuid("1111111-2222-3333-4444-5555555555555") &&
                   !isUuid("11111111-2222-3333-4444-55555555555g"),
               "an id is a UUID or nothing");
    }

    // ---- the web refresh: Second Life grids only, after 3 days, never blocking, falling back ----
    {
        const int64_t now = 1764400000, day = 24 * 3600;
        PictureInfo i;
        i.agentId = "11111111-2222-3333-4444-555555555555";
        i.imageId = "66666666-7777-8888-9999-aaaaaaaaaaaa";
        i.fetched = now - day;
        expect(!webRefresh(true, i, true, now), "a picture a day old: kept, no request");
        expect(webRefresh(true, i, false, now), "the picture missing: fetched");
        i.fetched = now - kPictureStale - 1;
        expect(webRefresh(true, i, true, now), "older than three days: fetched again");
        expect(!webRefresh(false, i, false, now), "OpenSim (any grid but Second Life's): never");
        PictureInfo noId = i;
        noId.agentId.clear();
        expect(!webRefresh(true, noId, false, now), "no UUID yet (a first login on this PC): initials, no request");
        PictureInfo none = i;
        none.imageId = "00000000-0000-0000-0000-000000000000";
        none.fetched = now - day;
        expect(!webRefresh(true, none, false, now), "known to have no picture, lately: no request");
        PictureInfo future = i;
        future.fetched = now + day;
        expect(webRefresh(true, future, true, now), "a clock set back: stale");

        expect(residentUrl("11111111-2222-3333-4444-555555555555") == "https://world.secondlife.com/resident/11111111-2222-3333-4444-555555555555",
               "the resident page");
        expect(residentUrl("x/../y").empty() && pictureUrl("00000000-0000-0000-0000-000000000000").empty(), "never a request without a real id");
        expect(pictureUrl("66666666-7777-8888-9999-AAAAAAAAAAAA") == "https://picture-service.secondlife.com/66666666-7777-8888-9999-aaaaaaaaaaaa/256x192.jpg",
               "the picture service's 256x192");

        const std::string agent = "3d6181b0-6a4b-97ef-18d8-722652995cf1";
        const std::string page =
            "<head>\n  <meta name=\"imageid\" content=\"89556747-24cb-43ed-920b-47caed15465f\">\n"
            "  <meta name=\"agentid\" content=\"3d6181b0-6a4b-97ef-18d8-722652995cf1\">\n";
        WebAnswer w = parseResidentPage(page, agent);
        expect(w.kind == WebPage::Picture && w.imageId == "89556747-24cb-43ed-920b-47caed15465f", "the page's imageid: the picture");
        WebAnswer n = parseResidentPage("<meta name=\"imageid\" content=\"00000000-0000-0000-0000-000000000000\">"
                                        "<meta name=\"agentid\" content=\"3d6181b0-6a4b-97ef-18d8-722652995cf1\">", agent);
        expect(n.kind == WebPage::NoPicture, "a null imageid: the resident has no picture");
        expect(parseResidentPage(page, "11111111-2222-3333-4444-555555555555").kind == WebPage::Unknown,
               "another resident's page: not trusted (the cache stays)");
        expect(parseResidentPage("<html>maintenance</html>", agent).kind == WebPage::Unknown, "no imageid: unknown (the cache stays)");
        WebAnswer og = parseResidentPage("<meta name=\"agentid\" content=\"3d6181b0-6a4b-97ef-18d8-722652995cf1\">"
                                         "<meta property=\"og:image\" content=\"https://picture-service.secondlife.com/89556747-24cb-43ed-920b-47caed15465f/256x192.jpg\">",
                                         agent);
        expect(og.kind == WebPage::Picture && og.imageId == "89556747-24cb-43ed-920b-47caed15465f", "an og:image on the picture service");

        Size u = webFullFrame(256, 192, 1.f);
        expect(u.w == 256 && u.h == 256, "a square picture comes back 4:3 from the service: unsquashed");
        Size v = webFullFrame(256, 192, 4.f / 3.f);
        expect(v.w == 256 && v.h == 192, "a 4:3 picture: as it came");
    }

    // ---- a chip's picture as the kit's round decorator ----
    {
        expect(avatarDecorator("C:/Users/x/SL/ann/login_picture.png") == "llavatar('C:/Users/x/SL/ann/login_picture.png')", "quoted");
        expect(avatarDecorator("/h/O'Brien/login_picture.png") == "llavatar(\"/h/O'Brien/login_picture.png\")", "an apostrophe: double quotes");
        expect(avatarDecorator("/h/a'b\"c.png") == "none" && avatarDecorator("") == "none", "no safe quoting, or no file: none (initials)");
    }

    // ---- the launch: the splash until the card can draw, then a cross-fade (owner: "fade in nicely") ----
    {
        auto near = [](float a, float b) { return a > b - 0.002f && a < b + 0.002f; };
        // cold start: the card has not drawn yet
        Launch a = launch(0.f, -1.f, -1.f, false);
        expect(a.drawn && near(a.base, 1.f) && near(a.mark, 0.f) && near(a.card, 0.f),
               "the first frame: the card's base colour, no mark yet, the card invisible");
        Launch g = launch(kSplashGrace * 0.9f, -1.f, -1.f, false);
        expect(near(g.mark, 0.f), "within the grace the mark stays away (a warm start never shows it)");
        Launch s = launch(kSplashGrace + kMarkIn + 0.01f, -1.f, -1.f, false);
        expect(s.drawn && near(s.base, 1.f) && s.mark >= kBreathLow - 0.01f && s.mark <= kBreathHigh + 0.01f && near(s.card, 0.f),
               "a cold start: the mark is in, breathing between its low and high");
        float lo = 1.f, hi = 0.f;
        for (int i = 0; i < 240; ++i)
        {
            const float m = launch(kSplashGrace + kMarkIn + i * kBreathPeriod / 120.f, -1.f, -1.f, false).mark;
            lo = std::min(lo, m);
            hi = std::max(hi, m);
        }
        expect(near(lo, kBreathLow) && near(hi, kBreathHigh), "the breath spans 0.55 .. 0.85");
        expect(near(kBreathLow, 0.55f) && near(kBreathHigh, 0.85f) && near(kBreathPeriod, 2.4f) && near(kCrossFade, 0.3f),
               "the owner's numbers: 0.55 <-> 0.85 over 2.4 s, a 300 ms cross-fade");
        const float t1 = kSplashGrace + kMarkIn + 0.37f, t2 = kSplashGrace + kMarkIn + 1.53f;
        Launch r1 = launch(t1, -1.f, -1.f, true), r2 = launch(t2, -1.f, -1.f, true);
        expect(near(r1.mark, r2.mark) && near(r1.mark, (kBreathLow + kBreathHigh) * 0.5f), "reduce motion: the mark is still");

        // the cross-fade once the card has drawn (at 3 s)
        const float at = 3.f;
        const float m0 = launch(at, -1.f, -1.f, false).mark;
        Launch c0 = launch(at, at, -1.f, false);
        expect(c0.drawn && near(c0.card, 0.f) && near(c0.mark, m0) && near(c0.base, 1.f), "the fade starts where the splash was: no jump");
        Launch c1 = launch(at + kCrossFade * 0.5f, at, -1.f, false);
        expect(c1.card > 0.5f && c1.card < 1.f && c1.mark < m0 * 0.5f && near(c1.base, 1.f),
               "half way: ease-out (the card more than half in, the mark more than half out), the base stays under the card");
        Launch c2 = launch(at + kCrossFade + 0.01f, at, -1.f, false);
        expect(!c2.drawn && near(c2.card, 1.f), "after the cross-fade: the card alone, the splash gone");
        float prev = -1.f;
        bool  monotonic = true;
        for (int i = 0; i <= 30; ++i)
        {
            const float c = launch(at + kCrossFade * i / 30.f, at, -1.f, false).card;
            monotonic = monotonic && c >= prev;
            prev = c;
        }
        expect(monotonic, "the card's opacity only rises");
        expect(near(launch(at + kCrossFade * 0.5f + 0.001f, at, -1.f, false).mark, 0.f),
               "the mark is gone half way (it would show through the card's middle)");
        expect(near(easeOut(0.f), 0.f) && near(easeOut(1.f), 1.f) && easeOut(0.5f) > 0.5f && near(easeOut(2.f), 1.f), "ease-out");

        // warm start: the card drew in the first frames
        Launch w = launch(0.05f, 0.03f, -1.f, false);
        expect(near(w.mark, 0.f) && w.card > 0.f && w.card < 1.f, "a warm start: no splash mark, just the card's fade-in");
        expect(!launch(0.03f + kCrossFade + 0.01f, 0.03f, -1.f, false).drawn, "a warm start: done after the fade-in");

        // the classic fallback: the splash fades out over the panel
        Launch f0 = launch(20.f, -1.f, 20.f, false);
        Launch f1 = launch(20.f + kCrossFade * 0.5f, -1.f, 20.f, false);
        expect(near(f0.base, 1.f) && f1.base < 0.5f && f1.base > 0.f && near(f1.card, 0.f), "given up: the splash fades out (base too)");
        expect(!launch(20.f + kCrossFade + 0.01f, -1.f, 20.f, false).drawn, "given up: the classic panel alone after the fade");

    }

    // ---- the Menu (owner: "like the interface's"): its order, Help and Develop as submenus ----
    {
        const std::vector<MenuSlot> top = menuTop();
        std::string order;
        for (const MenuSlot& m : top)
            order += (m.kind == MenuSlot::Sep ? std::string("|") : m.kind == MenuSlot::Help ? std::string(">Help")
                      : m.kind == MenuSlot::Develop ? std::string(">Develop") : std::string(m.name)) + ";";
        expect(order == "Preferences...;Grid Manager;Fullscreen;|;>Help;First Run Chooser;Report Bug;Check For Updates;"
                        "About Second Life;|;Quit;>Develop;",
               "the Menu: Preferences, Grids, Fullscreen | Help > | set up, report, updates, about | Exit, Develop > last");
        const std::vector<std::string> help = menuHelp();
        expect(!help.empty() && help.front() == "Slipstream Help" && help[1] == "Slipstream Website" && help[2] == "-" &&
                   std::find(help.begin(), help.end(), "How To") != help.end() &&
                   std::find(help.begin(), help.end(), "Second Life Blogs") != help.end(),
               "Help: Slipstream's help and website, then Second Life's help items");
        bool noDebug = true;
        for (const MenuSlot& m : top)
            for (const char* d : { "Debug Settings", "Fonts", "UI Tests", "Set Logging Level", "UI Preview Tool", "Show Debug Menu" })
                noDebug = noDebug && !(m.kind == MenuSlot::Item && std::string(m.name) == d);
        for (const std::string& h : help)
            noDebug = noDebug && h != "Debug Settings" && h != "Fonts";
        expect(noDebug, "no developer item outside Develop");
        expect(developShown(true) && !developShown(false), "Develop shows only while Ctrl+Alt+D has the debug menu shown");
    }

    // ---- the last screen behind the card: small, blurred in float, dithered (no banding) ----
    {
        using namespace ssblur;
        ssblur::Size z = target(2560, 1440);
        expect(z.w == kWidth && z.h == 360, "the last screen is prepared at 640 px across, its own shape");
        expect(std::fabs(kSigma - sslogin::kBlurCssPx * float(kWidth) / sslogin::kDemoWidth) < 1e-4f,
               "Modern's blur: the demo's 6 px at 1600 px across");
        ssblur::Size t = target(100, 50);
        expect(t.w == 100 && t.h == 50, "a small picture is never scaled up");
        // a dark, slow gradient (where banding showed): after the blur and the 8-bit write, neighbouring pixels differ
        // by at most one level, and it never steps backwards
        const int w = 384, h = 8;
        ssblur::Image img(w, h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                for (int c = 0; c < 3; ++c)
                    img.at(x, y, c) = 0.03f + 0.05f * float(x) / float(w - 1);
        gaussian(img, kSigma);
        const std::vector<unsigned char> out = quantize(img);
        bool smooth = true;
        for (int x = 1; x < w; ++x)
        {
            const int d = int(out[size_t(4 * x)]) - int(out[size_t(4 * (x - 1))]);
            smooth = smooth && d >= -1 && d <= 1;
        }
        expect(smooth, "no step over one level in a dark gradient (dithered, from float)");
        expect(out[3] == 255 && out.size() == size_t(w * h * 4), "opaque RGBA");
        // the area-average downscale keeps the mean
        std::vector<unsigned char> src(size_t(8 * 8 * 3), 0);
        for (size_t i = 0; i < src.size(); i += 6)
            src[i] = src[i + 1] = src[i + 2] = 200;
        ssblur::Image small = downscale(src.data(), 8, 8, 3, 2, 2);
        expect(small.w == 2 && small.h == 2 && small.at(0, 0, 0) > 0.38f && small.at(0, 0, 0) < 0.4f, "area average");
    }

    // ---- folds: Options and one button <-> fields slide (height + opacity), no jump ----
    {
        expect(foldMax(false, 180.4f) == "0dp" && foldMax(true, 180.4f) == "181dp" && foldMax(true, 0.f) == "0dp",
               "a fold's height: its content's (rounded up) when open, 0 shut");
        expect(kFoldSeconds > 0.15f && kFoldSeconds < 0.25f, "~200 ms");
        expect(foldMoving(0.1f) && !foldMoving(kFoldSeconds + 0.1f), "laid out every frame while a fold moves");
    }

    // ---- L7: the card turns into the login's progress ----
    {
        auto near = [](float a, float b) { return a > b - 0.002f && a < b + 0.002f; };
        // startup states as the bridge passes them: cleanup 4 .. started 24 (llstartup.h's order)
        const ProgressStates st{ 4, 7, 8, 14, 24 };
        expect(progressPhase(4, st) == 0 && progressPhase(6, st) == 0, "connecting: the first step");
        expect(progressPhase(7, st) == 1, "the login answer: signing in");
        expect(progressPhase(8, st) == 2 && progressPhase(13, st) == 2, "the world and the region: the third step");
        expect(progressPhase(14, st) == 3 && progressPhase(23, st) == 3, "inventory, textures, wearables: your avatar");
        expect(progressPhase(24, st) == 4, "in world: every step done");
        expect(stepState(0, 2) == StepState::Done && stepState(2, 2) == StepState::Now && stepState(3, 2) == StepState::Pending,
               "a step is done, now or still to come");
        expect(slowSeconds(9.9f) == 0 && slowSeconds(10.f) == 10 && slowSeconds(23.6f) == 23, "a slow step says its time after 10 s");
        expect(progressCard(true, true, true, false, false), "logging in from the card: the card is the progress");
        expect(progressCard(true, true, false, false, false),
               "the progress view hidden mid-login (a code, the terms): the card stays, behind the prompt");
        expect(progressCard(true, false, true, true, true), "...until its fade into the world ends");
        expect(!progressCard(true, false, true, true, false), "in world without the fade: a teleport's progress stays classic");
        expect(!progressCard(false, true, true, false, false), "a login from the classic panel: the classic progress screen");
        // the progress's Cancel (the owner, 2026-12-01: back to the login screen, not quit) while the viewer can back out:
        // states as llstartup.h orders them (process response 7, world init 8, seed granted wait 11, started 24)
        const CancelStates cs{ 8, 11 };
        expect(loginCancel(4, cs) == LoginCancel::Abandon && loginCancel(7, cs) == LoginCancel::Abandon,
               "no session yet (the login server's answer pending): drop the request, back to the login screen");
        expect(loginCancel(8, cs) == LoginCancel::LogOut && loginCancel(11, cs) == LoginCancel::LogOut,
               "a session, the region not reached: log it out, back to the login screen (as the viewer's own seed-cap give-up)");
        expect(loginCancel(12, cs) == LoginCancel::Quit && loginCancel(23, cs) == LoginCancel::Quit,
               "the region reached, the avatar and inventory loading: the viewer cannot back out, Cancel quits (and says so)");
        expect(!progressCard(true, false, false, false, false), "at the login screen: the card's fields");
        expect(near(worldFade(0.f), 1.f) && near(worldFade(0.5f), 0.5f) && near(worldFade(1.f), 0.f),
               "the card fades out as the progress view fades into the world");
    }

    // ---- the classic chrome under the card (owner, 2026-11-30: toolbars under "Connecting to region...") ----
    {
        // chrome(cardShown, fromCard, classicPanel, inWorld, newUi)
        expect(chrome(true, true, false, false, true) == Chrome::Held && chrome(true, true, false, false, false) == Chrome::Held,
               "the card's login screen and its progress: no classic chrome, Modern or Classic");
        expect(chrome(true, true, false, true, true) == Chrome::Held && chrome(true, true, false, true, false) == Chrome::Held,
               "in world, the card still fading into it: still none");
        expect(chrome(false, true, false, false, true) == Chrome::Held && chrome(false, true, false, false, false) == Chrome::Held,
               "a login from the card between two surfaces (a failed login on its way back to the card): still none");
        expect(chrome(false, true, false, true, true) == Chrome::NewUI,
               "Modern, the card faded into the world: the new interface takes the chrome in the same step");
        expect(chrome(false, true, false, true, false) == Chrome::AsLogin && chrome(false, false, false, true, false) == Chrome::AsLogin,
               "Classic in world: the classic chrome, once the card has faded");
        expect(chrome(false, false, true, false, true) == Chrome::AsLogin && chrome(false, true, true, false, true) == Chrome::AsLogin,
               "the classic panel's fallback: the chrome as the classic login screen has it");
        expect(chrome(false, false, false, false, true) == Chrome::AsLogin, "a login from the classic panel: as the classic viewer");
    }

    // ---- L5: the two-factor code in the card ----
    {
        expect(codeDigits("12a3 4") == "1234" && codeDigits("123456789") == "123456" && codeDigits("") == "",
               "the code keeps digits only (a paste with spaces too), at most six");
        expect(codeComplete("123456") && !codeComplete("12345"), "the sixth digit submits");
        const std::vector<std::string> boxes = codeBoxes("419");
        expect(boxes.size() == 6 && boxes[0] == "4" && boxes[2] == "9" && boxes[3].empty(), "six boxes, the digits in order");
        expect(codeFocus("419") == 3 && codeFocus("123456") == 5 && codeFocus("") == 0, "the next box has the focus ring");
        expect(codeAgain(true) && !codeAgain(false), "a challenge after a submitted code: the code was refused");
    }

    // ---- L6: the grids in the card ----
    {
        expect(!gridRemovable(true, false, true) && !gridRemovable(true, true, true), "the Second Life grids cannot be removed");
        expect(gridRemovable(false, false, true) && gridRemovable(false, true, true), "an added grid can, at the login screen");
        expect(!gridRemovable(false, true, false), "not the grid of a running session");
        expect(gridAddable("grid.example:8002", false) && !gridAddable("  ", false) && !gridAddable("grid.example", true),
               "Add needs an address, and not while one is being checked");
    }

    // ---- classic prompts over the card: it dims behind them ----
    {
        expect(dimmed(true, false) && dimmed(false, true) && !dimmed(false, false),
               "a modal dialog (a certificate, an alert) or a prompt window (the terms, a critical message): the card dims");
    }

    // ---- the grid status pill (the grid status feed: Atom, newest first) ----
    {
        const std::string resolved = "<feed><entry><title>Login issues</title><updated>2026-11-28T10:00:00Z</updated>"
                                     "<content type=\"html\">&lt;p&gt;&lt;small&gt;Nov 28&lt;/small&gt;&lt;br&gt;&lt;strong&gt;Resolved"
                                     "&lt;/strong&gt; - all good.&lt;/p&gt;&lt;p&gt;&lt;strong&gt;Investigating&lt;/strong&gt; - old"
                                     "&lt;/p&gt;</content></entry><entry><title>Older</title><content>&lt;strong&gt;Resolved"
                                     "&lt;/strong&gt;</content></entry></feed>";
        expect(gridStatus(resolved) == GridState::Online, "the newest incident resolved: online");
        const std::string open = "<feed><entry><title>Inventory</title><content type=\"html\">&lt;strong&gt;Monitoring&lt;/strong&gt;"
                                 " - watching.</content></entry></feed>";
        expect(gridStatus(open) == GridState::Issues, "an incident under way: issues");
        const std::string upkeep = "<feed><entry><title>Rolling restarts</title><content>&lt;strong&gt;In progress&lt;/strong&gt;"
                                   "</content></entry></feed>";
        expect(gridStatus(upkeep) == GridState::Maintenance, "a scheduled maintenance under way: maintenance");
        expect(gridStatus("<feed></feed>") == GridState::Online, "a feed with no incidents: online");
        expect(gridStatus("<html>error</html>") == GridState::Unknown && gridStatus("") == GridState::Unknown,
               "nothing parseable: no pill");
        expect(statusPage("https://status.secondlifegrid.net/history.atom") == "https://status.secondlifegrid.net/" &&
                   statusPage("not a url").empty(),
               "the status page: the feed's site");
    }

    // ---- the grid status pill, from the live feed's real shape (status.secondlifegrid.net/history.atom, 2026-11-29) ----
    // Each entry's content is escaped HTML: (a scheduled event's "THIS IS A SCHEDULED EVENT ..." banner in <strong>, then)
    // the updates newest first, each "<small>date</small><br> <strong>Word</strong> - text". The word after the first
    // <small> is the entry's state now.
    {
        const std::string head = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<feed xml:lang=\"en-US\" xmlns=\"http://www.w3.org/2005/Atom\">"
                                 "<link rel=\"alternate\" type=\"text/html\" href=\"https://status.secondlifegrid.net\"/>"
                                 "<title>Second Life Status - Incident History</title>";
        const auto entry = [](const std::string& id, const std::string& title, const std::string& content)
        {
            return "<entry><id>tag:status.secondlifegrid.net,2005:Incident/" + id + "</id>"
                   "<link rel=\"alternate\" type=\"text/html\" href=\"https://status.secondlifegrid.net/incidents/" + id + "\"/>"
                   "<title>" + title + "</title><content type=\"html\">" + content + "</content></entry>";
        };
        const auto update = [](const std::string& word, const std::string& text)
        {
            return "&lt;p&gt; &lt;small&gt;Nov &lt;var data-var='date'&gt;29&lt;/var&gt;, &lt;var data-var='time'&gt;07:24&lt;/var&gt; "
                   "PST&lt;/small&gt;&lt;br&gt; &lt;strong&gt;" + word + "&lt;/strong&gt; - " + text + " &lt;/p&gt;";
        };
        const std::string banner = "&lt;p&gt;&lt;strong&gt;THIS IS A SCHEDULED EVENT Dec &lt;var data-var='date'&gt;2&lt;/var&gt;, "
                                   "&lt;var data-var='time'&gt;07:00&lt;/var&gt; - &lt;var data-var='time'&gt;12:00&lt;/var&gt; "
                                   "PST&lt;/strong&gt;&lt;/p&gt; ";
        const std::string restartsNextWeek = entry("zgfh9nw4sqrt", "Rolling Restarts for Second Life RC Channels",
                                                   banner + update("Scheduled", "We will be performing rolling restarts ..."));
        const std::string supportDone = entry("48hk55ffqpll", "Phone and Live Chat Support Maintenance",
                                              update("Completed", "The scheduled maintenance has been completed.") +
                                                  update("In progress", "Scheduled maintenance is currently in progress.") +
                                                  update("Scheduled", "Phone and chat support will be unavailable ..."));
        const std::string chatResolved = entry("gcresolved01", "Unscheduled Group Chat Maintenance",
                                               update("Resolved", "Group chat is working again.") + update("Update", "Still on it.") +
                                                   update("Investigating", "Group chat is down."));

        // The case that broke: the newest entries are next week's restarts (the banner first), the rest done.
        const std::string calm = head + restartsNextWeek + supportDone + chatResolved + "</feed>";
        const GridFeed c = readGridFeed(calm);
        expect(c.state == GridState::Online, "next week's scheduled restarts (the banner first) and done ones: online");
        expect(c.planned, "a scheduled maintenance is kept as planned (not shown as one)");
        expect(gridStatus(calm) == GridState::Online, "gridStatus agrees: online");
        expect(statusLink(c, "https://status.secondlifegrid.net/history.atom") == "https://status.secondlifegrid.net/",
               "nothing under way: the click opens the status site");

        // A resolved incident on its own (its older updates said Investigating): done.
        expect(readGridFeed(head + chatResolved + "</feed>").state == GridState::Online, "a resolved incident: online");

        // An incident under way, behind a newer scheduled entry: every entry counts, not just the newest.
        const std::string inventory = entry("inv0active01", "Inventory Fetch Issues",
                                            update("Identified", "We found the cause.") + update("Investigating", "Inventory is slow."));
        const GridFeed i = readGridFeed(head + restartsNextWeek + inventory + supportDone + "</feed>");
        expect(i.state == GridState::Issues, "an incident under way behind a newer scheduled entry: issues");
        expect(statusLink(i, "https://status.secondlifegrid.net/history.atom") == "https://status.secondlifegrid.net/incidents/inv0active01",
               "an incident under way: the click opens that incident's page");

        // Maintenance in progress now (its banner still first): maintenance.
        const std::string restartsNow = entry("restartsnow1", "Rolling Restarts for Second Life Main Channel",
                                              banner + update("In progress", "Restarts are under way.") +
                                                  update("Scheduled", "We will be performing rolling restarts ..."));
        const GridFeed m = readGridFeed(head + restartsNow + supportDone + "</feed>");
        expect(m.state == GridState::Maintenance, "a maintenance in progress (the banner first): maintenance");
        expect(statusLink(m, "https://status.secondlifegrid.net/history.atom") == "https://status.secondlifegrid.net/incidents/restartsnow1",
               "a maintenance under way: the click opens its page");
        expect(readGridFeed(head + entry("verify000001", "Billing", update("Verifying", "Checking.")) + "</feed>").state ==
                   GridState::Maintenance,
               "verifying (a maintenance finishing): maintenance");

        // Issues outrank maintenance; an "Update" keeps the state of the update before it.
        expect(readGridFeed(head + restartsNow + inventory + "</feed>").state == GridState::Issues, "an incident and a maintenance: issues");
        expect(readGridFeed(head + entry("billupd00001", "Billing Maintenance", update("Update", "Taking longer.") +
                                                                                     update("In progress", "Under way.")) + "</feed>")
                       .state == GridState::Maintenance,
               "an update to a maintenance in progress: maintenance");
        expect(readGridFeed(head + entry("billupd00002", "Billing Maintenance", update("Update", "Moved to Friday.") +
                                                                                     update("Scheduled", "Planned.")) + "</feed>")
                       .state == GridState::Online,
               "an update to a scheduled maintenance: still online");
        expect(readGridFeed(head + entry("chatupd00001", "Group Chat", update("Update", "Still on it.") +
                                                                            update("Investigating", "Down.")) + "</feed>")
                       .state == GridState::Issues,
               "an update to an incident: issues");
        expect(readGridFeed(head + entry("monitor00001", "Login", update("Monitoring", "A fix is out.")) + "</feed>").state ==
                   GridState::Issues,
               "monitoring a fix: still issues");
        expect(readGridFeed(head + entry("postmortem01", "Login", update("Postmortem", "What happened.") +
                                                                       update("Resolved", "Fixed.")) + "</feed>")
                       .state == GridState::Online,
               "a postmortem: done");

        // The click never leaves the status site: a link to another host (or not http) opens the site instead.
        GridFeed odd = i;
        odd.link = "https://example.com/phish";
        expect(statusLink(odd, "https://status.secondlifegrid.net/history.atom") == "https://status.secondlifegrid.net/",
               "an incident link to another host: the status site");
        odd.link = "javascript:alert(1)";
        expect(statusLink(odd, "https://status.secondlifegrid.net/history.atom") == "https://status.secondlifegrid.net/",
               "a link that is not the site's page: the status site");
        expect(readGridFeed("<html>error</html>").state == GridState::Unknown, "nothing parseable: no pill");
    }

    // ---- Task 5: the first-run choice ("Coming from another viewer?") is a card step after the chooser (L1) ----
    {
        expect(welcomeWaits(true, true), "the card shows and the choice is due: the card's step, not the window");
        expect(!welcomeWaits(false, true), "no card: the classic window, as before");
        expect(!welcomeWaits(true, false), "not due (seen before, or an upgrade): nothing");
        expect(!welcomeNow(true, true, true, true), "L1 up: the step waits for its answer");
        expect(welcomeNow(true, true, false, true), "L1 answered (or none), the card up at the login screen: the step");
        expect(!welcomeNow(true, false, false, true) && !welcomeNow(false, true, false, true) && !welcomeNow(true, true, false, false),
               "the card not up yet, nothing waiting, or past the login screen: not now");
        const std::vector<std::string> ids = { "fs", "al", "bd", "sl", "own" };
        expect(welcomePreselect(ids, { false, true, true, false, false }, "own", "") == 1,
               "a viewer found on this computer is chosen first (the first found)");
        expect(welcomePreselect(ids, { false, false, false, false, false }, "own", "sl") == 3, "none found: the last choice");
        expect(welcomePreselect(ids, { false, false, false, false, false }, "own", "") == -1 &&
                   welcomePreselect(ids, { false, false, false, false, false }, "own", "gone") == -1,
               "none found and no (valid) last choice: nothing chosen (Continue waits for one)");
        expect(welcomePreselect(ids, { false, false, false, false, true }, "own", "") == -1, "the defaults are never 'found'");
        expect(welcomeImport("al", true, "own") && !welcomeImport("al", false, "own") && !welcomeImport("own", true, "own") &&
                   !welcomeImport("", true, "own"),
               "the import switch only for a found viewer that is not the defaults (the window's import_check rule)");
        expect(welcomeContinue("al") && !welcomeContinue(""), "Continue needs a choice");
        expect(paneHeight(-1.f, 300.f, 400.f) == "auto" && paneHeight(kPaneSeconds, 300.f, 400.f) == "auto",
               "no pane change under way: the card's height is its content's");
        expect(paneHeight(0.f, 300.f, 0.f) == "300dp", "a pane change, the new pane not measured yet: the old height held");
        expect(paneHeight(0.05f, 300.f, 412.4f) == "413dp", "then the new pane's height (the transition runs to it)");
        expect(paneHeight(0.f, 0.f, 400.f) == "auto", "nothing measured before (the first pane): no animation");
        expect(paneMoving(0.1f) && !paneMoving(kPaneSeconds + 0.1f) && !paneMoving(-1.f), "laid out every frame while it moves");
    }

    // ---- quitting from the card fades it out, then quits ----
    {
        auto near = [](float a, float b) { return a > b - 0.002f && a < b + 0.002f; };
        expect(near(quitFade(0.f), 1.f) && quitFade(kCrossFade * 0.5f) < 0.5f && near(quitFade(kCrossFade), 0.f),
               "the card fades out over 300 ms (ease-out)");
        expect(!quitDone(kCrossFade * 0.9f) && quitDone(kCrossFade), "then the viewer quits");
    }

    // ---- Task 5: a certificate prompt at login is a card step: the same notification, answered with the same option ----
    {
        const int OPT_TRUST_CERT = 0, OPT_CANCEL_TRUST = 1; // llstartup.cpp's trust_cert_done (the source rule CERT pins them)
        expect(certKind("TrustCertificateError") == CertKind::Trust && certKind("GeneralCertificateError") == CertKind::General &&
                   certKind("GeneralCertificateErrorShort") == CertKind::GeneralShort && certKind("ErrorMessage") == CertKind::None,
               "the three certificate notifications are known; any other is not a card step");
        // TrustCertificateError's form (the okcancelbuttons template: yestext Trust, notext Cancel)
        const std::vector<CertButton> trustForm = { { "OK_okcancelbuttons", "Trust", 0 }, { "Cancel_okcancelbuttons", "Cancel", 1 } };
        const std::vector<CertChoice> trust = certChoices(CertKind::Trust, trustForm);
        expect(trust.size() == 2, "Trust: exactly the classic two choices");
        const CertChoice* yes = nullptr;
        const CertChoice* no  = nullptr;
        for (const CertChoice& c : trust)
            (c.label == "Trust" ? yes : no) = &c;
        expect(yes && yes->name == "OK_okcancelbuttons" && yes->option == OPT_TRUST_CERT && !yes->safe,
               "Trust answers with the classic Trust button (its form name, option 0 = trust the authority)");
        expect(no && no->label == "Cancel" && no->name == "Cancel_okcancelbuttons" && no->option == OPT_CANCEL_TRUST && no->safe,
               "Cancel answers with the classic Cancel button (option 1 = don't trust), the safe one");
        const int key = certKeyChoice(trust);
        expect(key >= 0 && trust[size_t(key)].option == OPT_CANCEL_TRUST,
               "Enter and Escape answer don't trust, and it has the default focus (never trust by default)");
        expect(trust.back().safe, "the safe choice is the filled one, last");
        // GeneralCertificateError(Short): one OK (okbutton), which resets the login
        const std::vector<CertChoice> general = certChoices(CertKind::General, { { "OK_okbutton", "OK", 0 } });
        expect(general.size() == 1 && general[0].name == "OK_okbutton" && general[0].option == 0 && general[0].safe &&
                   certKeyChoice(general) == 0,
               "a general certificate error: its one OK, also Enter and Escape");
        expect(certChoices(CertKind::GeneralShort, { { "OK_okbutton", "OK", 0 } }).size() == 1, "...the short one too");
        // a form the card does not know: no card step (the classic dialog shows it)
        expect(certChoices(CertKind::Trust, { { "OK_okcancelbuttons", "Trust", 0 } }).empty(), "Trust without its Cancel: classic");
        expect(certChoices(CertKind::Trust, { { "a", "Trust", 0 }, { "b", "Later", 2 } }).empty(), "Trust with another option: classic");
        expect(certChoices(CertKind::General, trustForm).empty(), "a general error offering trust: classic");
        expect(certChoices(CertKind::None, trustForm).empty() && certKeyChoice({}) < 0, "an unknown notification: classic");
        // what the step shows: the classic dialog's certificate lines, the long ones folded
        const std::vector<CertRow> rows = certRows(CertKind::Trust);
        expect(rows.size() == 9, "the classic dialog's nine certificate lines");
        auto rowFor = [&](const std::string& arg) -> const CertRow*
        {
            for (const CertRow& r : rows)
                if (arg == r.arg)
                    return &r;
            return nullptr;
        };
        // the quit question at login (the classic ConfirmQuit's choices as a card step): Don't Quit, then Quit laid out
        // last; Enter quits, Escape stays; neither is drawn as destructive
        {
            const QuitAsk q = quitAsk("Don't Quit", "Quit");
            expect(q.choices.size() == 2 && q.choices[0].label == "Don't Quit" && q.choices[1].label == "Quit",
                   "quit: Don't Quit, then the action (Quit) last");
            expect(q.enter == 1 && q.choices[1].name == "quit" && q.choices[1].option == 0, "quit: Enter quits (ConfirmQuit's option 0)");
            expect(q.esc == 0 && q.choices[0].name == "stay" && q.choices[0].option == 1, "quit: Escape stays");
            expect(q.choices[0].safe && q.choices[1].safe, "quit: nothing is lost at login, neither choice is drawn as bad");
        }
        expect(rowFor("SUBJECT_NAME_STRING") && rowFor("ISSUER_NAME_STRING") && rowFor("VALID_FROM") && rowFor("VALID_TO") &&
                   rowFor("SHA1_DIGEST") && rowFor("MD5_DIGEST") && rowFor("KEYUSAGE") && rowFor("EXTENDEDKEYUSAGE") &&
                   rowFor("SUBJECTKEYIDENTIFIER"),
               "every line is one of transform_cert_args' arguments");
        expect(std::string(rowFor("SHA1_DIGEST")->label) == "NewUILoginCertSha1" &&
                   std::string(rowFor("MD5_DIGEST")->label) == "NewUILoginCertMd5",
               "each fingerprint under its own name");
        expect(!rowFor("SUBJECT_NAME_STRING")->more && !rowFor("ISSUER_NAME_STRING")->more && !rowFor("VALID_FROM")->more &&
                   !rowFor("VALID_TO")->more && !rowFor("SHA1_DIGEST")->more && rowFor("MD5_DIGEST")->more && rowFor("KEYUSAGE")->more,
               "subject, issuer, validity and the SHA1 fingerprint show; the rest folds");
        expect(certRows(CertKind::General).size() == 9 && certRows(CertKind::GeneralShort).empty() && certRows(CertKind::None).empty(),
               "the general error shows the same lines; the short one has none");
        expect(std::string(certHeadline(CertKind::Trust)) == "NewUILoginCertUnknownCA" &&
                   std::string(certHeadline(CertKind::General)) == "NewUILoginCertNoConnect" &&
                   std::string(certHeadline(CertKind::GeneralShort)) == "NewUILoginCertNoConnect",
               "the classic first line");
        expect(certShowsReason(CertKind::General) && certShowsReason(CertKind::GeneralShort) && !certShowsReason(CertKind::Trust),
               "the reason where the classic dialog shows [REASON]");
        expect(std::string(certQuestion(CertKind::Trust)) == "NewUILoginCertQuestion" && std::string(certQuestion(CertKind::General)).empty(),
               "the question only where there is a choice");
    }

    // ---- Task 5: the terms of service and critical messages in a kit window over the dimmed card ----
    {
        expect(termsDraw(false, false) == TermsDraw::Classic && termsDraw(false, true) == TermsDraw::Classic,
               "no card: the classic floater, as before");
        expect(termsDraw(true, false) == TermsDraw::Hidden, "the card's window not laid out yet: nothing drawn (no classic flash)");
        expect(termsDraw(true, true) == TermsDraw::Page, "in the kit window: the floater draws its page only");
        expect(termsClose(false, true) && !termsClose(true, false) && !termsClose(false, false),
               "the header's close is the terms' Cancel (the same response); a critical message has no way out but Continue");
        const LLBox b = toBottomLeft(10.f, 20.f, 100.f, 50.f, 600.f);
        expect(b.left == 10 && b.right == 110 && b.top == 580 && b.bottom == 530, "the card's top-left rect in the window's bottom-left units");
        const LLBox r = toBottomLeft(10.4f, 20.6f, 99.8f, 49.5f, 600.f);
        expect(r.left == 10 && r.right == 110 && r.top == 579 && r.bottom == 530, "rounded to whole units, edges kept");
    }

    // ---- the splash's colour is the kit's token ----
    {
        float c[4] = {};
        expect(tokenColour({ { "text", "#ffffffff" }, { "solid", "#10151eff" } }, "solid", c) && c[0] > 0.0627f - 0.001f &&
                   c[0] < 0.0627f + 0.001f && c[2] > 0.1176f - 0.001f && c[2] < 0.1176f + 0.001f && c[3] > 0.999f,
               "a token's #rrggbbaa");
        expect(tokenColour({ { "solid", "#f5f6f8" } }, "solid", c) && c[3] > 0.999f, "#rrggbb is opaque");
        expect(!tokenColour({ { "solid", "rgb(1,2,3)" } }, "solid", c) && !tokenColour({}, "solid", c), "no hex, or no token: false");
    }

    if (gFailures)
    {
        std::printf("%d login rule test(s) failed\n", gFailures);
        return 1;
    }
    std::printf("login rule tests pass\n");
    return 0;
}
