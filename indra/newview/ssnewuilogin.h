// #703 The login card's rules. Pure, no viewer headers: the card's controller (ssnewuilogincard.cpp) asks them
// and drives the hidden LLPanelLogin through its own entry points; scripts/check/test_newui_login.cpp tests them.
//
// The card is an RmlUi document shown wherever the classic login panel would be. The panel stays the model (its
// fields, its saved accounts, its grid and start-location lists) and is shown only as the fallback, when the RmlUi
// host cannot run or the card's document never came up, so nobody is locked out.
#pragma once

#include "ssnewuidialogrules.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace sslogin
{
// ---- which surface shows ----
enum class Surface
{
    None,    // the panel would not show (connecting, in world)
    Card,    // the login card
    Classic, // the classic panel, the fallback
};

// panelWanted: the classic panel would be shown now. hostUsable: ssRmlUiLoginUsable(). docFailed: the card's
// document did not come up (the host retries in the background; the card does not wait for it).
inline Surface surface(bool panelWanted, bool hostUsable, bool docFailed)
{
    if (!panelWanted)
        return Surface::None;
    return hostUsable && !docFailed ? Surface::Card : Surface::Classic;
}

// Only the card holds the host's login reason (ssRmlUiRequestLogin); it lets go otherwise, so the host can close
// in classic mode once in world.
inline bool wantsHost(Surface s) { return s == Surface::Card; }

// The classic panel is seen (so the card stands in for it): on the login screen (STATE_LOGIN_SHOW / _WAIT), and in a
// later login step whose progress view is hidden (an MFA code or the terms asked over the login screen); never once in
// world or without a panel.
inline bool panelSeen(bool panelExists, bool loginScreen, bool inWorld, bool progressShown)
{
    return panelExists && !inWorld && (loginScreen || !progressShown);
}

// How long the card may take to come up before the classic panel shows instead: both a time (seconds the window is
// shown) and a number of frames drawn in it. A cold start compiles its pipelines for seconds with few, slow frames,
// and the card's own pipelines queue behind them; that wait is not a failure (2026-11-29: a 4 s limit gave up on the
// card at the owner's first launch). A card that is truly stuck is still given up once both have passed.
inline constexpr float    kCardWait   = 20.f;
inline constexpr unsigned kCardFrames = 240u;

// The card's document did not come up: the host said so (a failed start is not retried), or it is still not up after
// kCardWait seconds AND kCardFrames frames.
inline bool cardFailed(bool hostBroken, bool cameUp, float waitedVisible, unsigned framesVisible)
{
    return hostBroken || (!cameUp && waitedVisible > kCardWait && framesVisible > kCardFrames);
}

// ---- what the card shows ----
struct Shown
{
    bool chips = false;       // the saved-account chips
    bool optionsBody = false; // the Options fold, open
    bool grid = false;        // its Grid row
    bool vr = false;          // its Start in VR row
};

// hasSaved: the panel's account list has entries. optionsOpen: the fold is open. gridShown: the panel would show
// its grid chooser. vrAvailable: Start in VR can run here.
inline Shown shown(bool hasSaved, bool optionsOpen, bool gridShown, bool vrAvailable)
{
    Shown s;
    s.chips = hasSaved;
    s.optionsBody = optionsOpen;
    s.grid = optionsOpen && gridShown;
    s.vr = optionsOpen && vrAvailable;
    return s;
}

// ---- the password ----
// stored: the account has a stored hash and the panel holds its 16-character filler. modified: the user typed
// (the panel's mPasswordModified). text: what the user typed (never the filler).
struct Password
{
    bool stored = false;
    bool modified = false;
    std::string text;
};

// Typing replaces the filler: the field's whole text is now the user's.
inline Password typedInto(Password p, const std::string& text)
{
    p.modified = true;
    p.text = text;
    return p;
}

// Choosing a saved account: the panel shows the filler again when it has a hash, or an empty field.
inline Password accountChosen(Password, bool hasStoredHash)
{
    Password p;
    p.stored = hasStoredHash;
    return p;
}

// The card writes its text into the panel's password field only when the user typed; otherwise the panel keeps
// its filler and sends the stored hash (getFields).
inline bool sendTyped(const Password& p) { return p.modified || !p.stored; }

// Show reveals only what the user typed, never the filler.
inline bool canShow(const Password& p) { return p.modified && !p.text.empty(); }

inline bool capsWarning(bool passwordFocused, bool capsLock) { return passwordFocused && capsLock; }

// The name edited: a password the user typed stays (the card sends it again, as typed, for the new name); the stored
// filler goes with the account it belonged to (the panel empties its field: LLPanelLogin::onUserNameTextEnty).
inline Password afterNameTyped(Password p)
{
    if (p.modified)
        return p;
    return Password{};
}

// The panel's fields again (another account, grid or start location chosen, the list changed outside the card): the
// card keeps the password the user typed while the panel still holds it, otherwise it takes the panel's state (the
// filler of a stored hash, or empty).
inline Password afterRefresh(Password card, bool storedHash, bool panelKeepsTyped)
{
    if (panelKeepsTyped && card.modified)
        return card;
    return accountChosen(card, storedHash);
}

// The window's text input for the focused field. The password (and Show's plain copy of it) is a password text input:
// every character the layout types (Shift-symbols, AltGr, dead keys, compose) arrives, but no input method (IME)
// composes, learns or suggests. The username and the region are plain text input with the IME (committed text; inline
// composition is not shown). Never "no text input": without it the window passes bare keys (Shift+3 typed '3').
enum class FieldInput
{
    Text,
    Password,
};
inline FieldInput fieldInput(const std::string& fieldId)
{
    return fieldId == "lpass" || fieldId == "lpassv" ? FieldInput::Password : FieldInput::Text;
}

// ---- the local errors ----
enum class Error
{
    None,
    EmptyName,
    EmptyPassword,
};

inline bool blank(const std::string& s)
{
    for (char c : s)
        if (!std::isspace(static_cast<unsigned char>(c)))
            return false;
    return true;
}

// The name's error first; a stored password (the filler, untouched) is not empty.
inline Error check(const std::string& name, const Password& p)
{
    if (blank(name))
        return Error::EmptyName;
    if ((p.modified || !p.stored) && p.text.empty())
        return Error::EmptyPassword;
    return Error::None;
}

// The field that takes the keyboard when the card shows (as LLPanelLogin::giveFocus): a name without a password goes to
// the password, anything else to the name (a stored password: Log in is one key away).
enum class Focus
{
    Name,
    Password,
};

// failed: the last login of this account failed (failedFor): the password, to type again.
inline Focus firstFocus(const std::string& name, const Password& p, bool failed = false)
{
    if (blank(name))
        return Focus::Name;
    return failed || check(name, p) == Error::EmptyPassword ? Focus::Password : Focus::Name;
}

// ---- one button (L3): a saved account whose password is remembered ----
// The card shows the chips, "Logging in as <name>", Start at and Log in: no Username or Password. The fields show for
// a new name (the Add chip, or no saved accounts), an account without a stored password, a password the user typed,
// after this account's login failed, and once the user asked for them (the name, or Change). The stored-hash filler
// stays the panel's either way (sendTyped / canShow do not change).
// savedChosen: a saved account's chip is selected. revealed: the name or Change was clicked for this account.
inline bool oneButton(bool savedChosen, const Password& p, bool failed, bool revealed)
{
    return savedChosen && p.stored && !p.modified && !failed && !revealed;
}

// The last login's message is about the account the card shows now: the name at the failure is this one (without
// case, as the grid compares names). A name typed or chosen since is another account.
inline bool failedFor(const std::string& error, const std::string& failedName, const std::string& name)
{
    if (error.empty() || blank(failedName) || failedName.size() != name.size())
        return false;
    for (size_t i = 0; i < name.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(failedName[i])) != std::tolower(static_cast<unsigned char>(name[i])))
            return false;
    return true;
}

// The password after a failed login: the field is empty. What the user typed goes (sendTyped: the panel's copy is
// emptied too, so Log in asks for it again); a stored hash is untouched: the panel keeps its filler and sends the hash
// again on Log in, as the classic panel does.
inline Password afterFailure(Password p)
{
    if (p.modified)
        p.text.clear();
    return p;
}

// ---- Remember me (LLPanelLogin::onRememberUserCheck) ----
enum class Remember
{
    On,
    Off,
    Refused, // un-ticking a listed account: stays on, the panel's notice LoginCantRemoveUsername
};

inline Remember rememberAfter(bool ticked, bool listedAccount, bool firstLoginThisInstall)
{
    if (ticked)
        return Remember::On;
    if (listedAccount && !firstLoginThisInstall)
        return Remember::Refused;
    return Remember::Off;
}

// The panel's "remember password" with Remember me: ticking it keeps the password too (a saved account is one click
// next time), un-ticking forgets it, a refused un-tick leaves it as it was.
inline bool rememberPasswordAfter(Remember r, bool before)
{
    if (r == Remember::On)
        return true;
    return r == Remember::Off ? false : before;
}

// ---- Modern / Classic (UIRenderer; written at Log in, applied with ssRmlUiSetMode) ----
enum class Choice
{
    Modern,
    Classic,
};

// As the host reads UIRenderer: 0 and 1 are classic, anything else the new interface.
inline Choice choiceFor(uint32_t renderer) { return renderer == 0 || renderer == 1 ? Choice::Classic : Choice::Modern; }

// Classic keeps the classic-on-RmlUi renderer when that is what was saved.
inline uint32_t rendererFor(Choice c, uint32_t saved)
{
    if (c == Choice::Modern)
        return 2;
    return saved == 1 ? 1 : 0;
}

// ---- the backdrop (owner, 2026-11-29: tuned in the browser demo Downloads/ui-v4/login/demo/index.html) ----
// Modern: the account's last screen (lightly blurred, full colour) under a darkening vignette, drifting slowly and
// shifting against the pointer, with "Flow" light over it: five soft colour fields stretched along the logo's diagonal,
// drifting along it. No last screen: the Flow light over the card's base, a little stronger. Classic: the same, standing
// still (owner, 2026-12-02: no duller than Modern; only no parallax and no Flow motion). Reduce motion: nothing moves
// (the fields stand still).
// The demo's values are CSS px at 1600 x 900; the card scales them to the window (kDemoWidth).
enum class Backdrop
{
    Flow,     // no last screen: the Flow light over the card's base
    Snapshot, // the chosen account's last screen (screen_last), prepared once (ssnewuiloginblur.h)
};

inline Backdrop backdrop(bool hasSnapshot) { return hasSnapshot ? Backdrop::Snapshot : Backdrop::Flow; }

inline constexpr float kDemoWidth = 1600.f; // the demo's px are CSS px at this width

// the last screen (Modern): the demo's blur 6 px and saturation 100 % (ssnewuiloginblur.h prepares it), then the shade:
// darkness 38 %, vignette 75 % -- radial-gradient(ellipse at 50% 45%, base at d(1-v) 0%, d 55%, d + (1-d) v 0.6 100%)
inline constexpr float kBlurCssPx   = 6.f;
inline constexpr float kSaturation  = 1.f;
inline constexpr float kDarkness    = 0.38f;
inline constexpr float kVignette    = 0.75f;
struct Shade
{
    float centre, mid, edge; // the base colour's alpha at 0 %, 55 % and 100 %
};
inline Shade shade(float dark, float vig) { return { dark * (1.f - vig), dark, dark + (1.f - dark) * vig * 0.6f }; }
// The shade as RCSS, over the kit's base colour ($base with an alpha suffix).
inline std::string shadeRcss()
{
    const Shade sh = shade(kDarkness, kVignette);
    const auto hex = [](float a)
    {
        static const char* d = "0123456789abcdef";
        const int v = std::clamp(int(std::lround(a * 255.f)), 0, 255);
        return std::string(1, d[v >> 4]) + d[v & 15];
    };
    return "radial-gradient(ellipse farthest-corner at 50% 45%, $base" + hex(sh.centre) + " 0%, $base" + hex(sh.mid) + " 55%, $base" +
           hex(sh.edge) + " 100%)";
}

// The backdrop moves (the drift, the Flow fields, the parallax) under Modern unless reduce motion; its clock pauses while
// the window is unfocused (no jump when it comes back). Classic is static.
inline bool backdropMoves(Choice c, bool reduceMotion) { return c == Choice::Modern && !reduceMotion; }
inline bool backdropRuns(Choice c, bool reduceMotion, bool focused) { return backdropMoves(c, reduceMotion) && focused; }
// The Flow light (Modern and Classic): 45 % over the last screen, 60 % over the bare base.
inline constexpr float kFlowOverPicture = 0.45f;
inline constexpr float kFlowBare        = 0.60f;
inline float flowStrength(bool hasSnapshot) { return hasSnapshot ? kFlowOverPicture : kFlowBare; }
// The parallax: Modern with a last screen, unless reduce motion.
inline bool parallaxOn(Choice c, bool hasSnapshot, bool reduceMotion) { return hasSnapshot && backdropMoves(c, reduceMotion); }

// CSS cubic-bezier(x1, y1, x2, y2) at progress p (0..1): y for the x = p (Newton, then bisection).
inline float cubicBezier(float x1, float y1, float x2, float y2, float p)
{
    p = std::clamp(p, 0.f, 1.f);
    const auto bz  = [](float a, float b, float t) { const float u = 1.f - t; return 3.f * u * u * t * a + 3.f * u * t * t * b + t * t * t; };
    const auto dbz = [](float a, float b, float t) { const float u = 1.f - t; return 3.f * u * u * a + 6.f * u * t * (b - a) + 3.f * t * t * (1.f - b); };
    float t = p;
    for (int i = 0; i < 8; ++i)
    {
        const float dx = bz(x1, x2, t) - p, d = dbz(x1, x2, t);
        if (std::fabs(dx) < 1e-6f)
            return bz(y1, y2, t);
        if (std::fabs(d) < 1e-6f)
            break;
        t = std::clamp(t - dx / d, 0.f, 1.f);
    }
    float lo = 0.f, hi = 1.f;
    t = p;
    for (int i = 0; i < 40; ++i)
    {
        if (bz(x1, x2, t) < p)
            lo = t;
        else
            hi = t;
        t = 0.5f * (lo + hi);
    }
    return bz(y1, y2, t);
}

// The slow drift (the demo's #cam: kb 46 s ease-in-out infinite alternate, scale(1.04) translate(0,0) ->
// scale(1.14) translate(-2.5%, -1.5%)); its translation in px of a w x h window, inside the scale (as CSS composes it).
inline constexpr float kDriftSeconds = 46.f;
inline constexpr float kDriftScale0 = 1.04f, kDriftScale1 = 1.14f;
inline constexpr float kDriftX = -0.025f, kDriftY = -0.015f; // of the window's width / height
struct Pose
{
    float scale = 1.f, x = 0.f, y = 0.f;
};
inline Pose driftPose(float seconds, float w, float h)
{
    const float cycle = std::fmod(std::max(0.f, seconds), 2.f * kDriftSeconds);
    const float p     = cycle < kDriftSeconds ? cycle / kDriftSeconds : 2.f - cycle / kDriftSeconds; // alternate
    const float e     = cubicBezier(0.42f, 0.f, 0.58f, 1.f, p);                                      // ease-in-out
    return { kDriftScale0 + (kDriftScale1 - kDriftScale0) * e, kDriftX * e * w, kDriftY * e * h };
}

// The parallax (the demo's #par: translate(-x 18px, -y 12px) scale(1.03), x and y the pointer's -0.5..0.5 across the
// window; a 0.9 s cubic-bezier(.2,.7,.2,1) transition on every move): the target in px of a w-wide window, and the
// follow (an exponential approach, ~90 % in 0.45 s as that curve).
inline constexpr float kParallaxX = 18.f, kParallaxY = 12.f, kParallaxScale = 1.03f;
inline constexpr float kParallaxTau = 0.2f; // seconds
inline Pose parallaxTarget(float mx, float my, float w, float h)
{
    if (w <= 0.f || h <= 0.f)
        return { kParallaxScale, 0.f, 0.f };
    const float x = std::clamp(mx / w, 0.f, 1.f) - 0.5f, y = std::clamp(my / h, 0.f, 1.f) - 0.5f, k = w / kDemoWidth;
    return { kParallaxScale, -x * kParallaxX * k, -y * kParallaxY * k };
}
inline float follow(float now, float target, float dt)
{
    return target + (now - target) * std::exp(-std::max(0.f, dt) / kParallaxTau);
}

// ---- the Flow light (the demo's draw() 'flow' branch) ----
// Five fields in the kit's colours (accent purple, deep blue, the logo's light blue, deep purple, teal-blue), each a
// radial gradient stretched along the logo's sweep (rotated -0.42 rad: bottom-left to upper-right), drifting that way
// at its own speed and wrapping, with a slow perpendicular sway. In the demo each is a canvas gradient from the colour at
// alpha 0.5 to transparent black -- interpolated unpremultiplied, so the light it adds falls off as (1 - r)^2 -- blurred
// 36 px and screen-blended at the strength. Here each is one element whose gradient's stops are that falloff already
// blurred (kFlowProfile: no RmlUi filter, no per-frame blur), moved by transforms only, alpha-blended (RmlUi has no
// screen blend; over the dark shade the two differ by a few percent). The demo pops a field from one end to the other
// at the wrap; here a field fades over the last and first kFlowFade of its path.
inline constexpr int   kFlowFields = 5;
inline constexpr unsigned kFlowColours[kFlowFields] = { 0xa579d6, 0x3a5bb0, 0x99baea, 0x6e48a8, 0x5aaad2 };
inline constexpr float kFlowAngle = -0.42f;  // radians
inline constexpr float kFlowAlpha = 0.5f;    // a field's centre before the blur
inline constexpr float kFlowReach = 1.3f;    // the element's radius / the field's (room for the blur's tail)
inline constexpr float kFlowBlur  = 0.25f;   // the demo's 36 px blur / a field's 0.16 x 900 px half height
inline constexpr float kFlowStart = 8.f;     // the demo's first frame (draw(now + 8 s)); reduce motion keeps it
inline constexpr float kFlowFade  = 0.15f;   // of the path's 1.4, at each end
inline constexpr float kFlowRx = 0.55f, kFlowRy = 0.16f; // a field's mean radii: of the window's diagonal / height
// The falloff (1 - r)^2 (r in a field's radii) blurred by kFlowBlur, at r = k kFlowReach / 8 (the stops at k / 8 of the
// element; the last, 0.003, is nothing).
inline constexpr int   kFlowStops = 9;
inline constexpr float kFlowProfile[kFlowStops] = { 0.6636f, 0.6085f, 0.4726f, 0.3151f, 0.1817f, 0.0895f, 0.0365f, 0.0119f, 0.f };

struct FlowField
{
    float x = 0.f, y = 0.f;   // px from the window's centre, in the rotated frame
    float sx = 1.f, sy = 1.f; // the radii now / the mean radii
    float opacity = 1.f;      // the wrap's fade
};
// Field i at `seconds` in a w x h window (the demo's formulas; its canvas units are the window's).
inline FlowField flowField(int i, float seconds, float w, float h)
{
    const float t = seconds, L = std::hypot(w, h), fi = float(i);
    const float speed = 0.018f + 0.006f * fi;
    const float u     = std::fmod(t * speed + fi * 0.23f, 1.4f) - 0.7f;
    FlowField f;
    f.x  = u * L;
    f.y  = (std::sin(t * 0.07f + fi * 1.7f) * 0.28f + (fi - 2.f) * 0.12f) * h;
    f.sx = (0.55f + 0.15f * std::sin(t * 0.11f + fi)) / kFlowRx;
    f.sy = (0.16f + 0.05f * std::cos(t * 0.13f + fi * 2.f)) / kFlowRy;
    const float edge = std::clamp((0.7f - std::fabs(u)) / kFlowFade, 0.f, 1.f);
    f.opacity = edge * edge * (3.f - 2.f * edge);
    return f;
}
// A field's element: centred on the window, kFlowReach times its mean radii.
struct Box
{
    float left = 0.f, top = 0.f, w = 0.f, h = 0.f;
};
inline Box flowBox(float w, float h)
{
    Box b;
    b.w    = 2.f * kFlowReach * kFlowRx * std::hypot(w, h);
    b.h    = 2.f * kFlowReach * kFlowRy * h;
    b.left = 0.5f * (w - b.w);
    b.top  = 0.5f * (h - b.h);
    return b;
}
inline std::string fmtNum(float v, int decimals)
{
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, double(v));
    return buf;
}
// Field i's gradient at `strength` (#rrggbbaa stops: the blurred falloff, the centre kFlowAlpha x strength).
inline std::string flowDecorator(int i, float strength)
{
    static const char* d = "0123456789abcdef";
    const unsigned c = kFlowColours[std::clamp(i, 0, kFlowFields - 1)];
    std::string out = "radial-gradient(ellipse closest-side";
    for (int k = 0; k < kFlowStops; ++k)
    {
        const int a = std::clamp(int(std::lround(kFlowProfile[k] * kFlowAlpha * strength * 255.f)), 0, 255);
        char hex[10] = { '#', d[(c >> 20) & 15], d[(c >> 16) & 15], d[(c >> 12) & 15], d[(c >> 8) & 15], d[(c >> 4) & 15], d[c & 15],
                         d[a >> 4], d[a & 15], 0 };
        out += std::string(", ") + hex + " " + fmtNum(100.f * float(k) / float(kFlowStops - 1), 1) + "%";
    }
    return out + ")";
}
inline std::string flowTransform(const FlowField& f)
{
    return "rotate(" + fmtNum(kFlowAngle * 57.29578f, 3) + "deg) translate(" + fmtNum(f.x, 1) + "px, " + fmtNum(f.y, 1) + "px) scale(" +
           fmtNum(f.sx, 4) + ", " + fmtNum(f.sy, 4) + ")";
}
inline std::string poseTransform(const Pose& p)
{
    return "scale(" + fmtNum(p.scale, 4) + ") translate(" + fmtNum(p.x, 2) + "px, " + fmtNum(p.y, 2) + "px)";
}
inline std::string parallaxTransform(const Pose& p)
{
    return "translate(" + fmtNum(p.x, 2) + "px, " + fmtNum(p.y, 2) + "px) scale(" + fmtNum(p.scale, 4) + ")";
}
inline std::string boxPx(float v) { return fmtNum(v, 1) + "px"; }

// ---- the chosen account's last screen (LLAppViewer::saveFinalSnapshot, get_screen_filename) ----
inline std::string lowerAscii(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// <user app dir>/<user id in lower case, spaces as _ (LLDir::setLindenUserDir)>/<stem>.<ext> on the production grid,
// <stem>.<grid id in lower case>.<ext> elsewhere (a same-named account on another grid shares the folder). Empty
// without an account.
// (In world the folder is LLDir::getLindenUserDir(), the file's name accountFileName.)
inline std::string accountFileName(bool productionGrid, const std::string& gridId, const std::string& stem, const std::string& ext)
{
    return stem + (productionGrid ? std::string() : "." + lowerAscii(gridId)) + "." + ext;
}

inline std::string accountFile(const std::string& appDir, const std::string& delim, const std::string& userId, bool productionGrid,
                               const std::string& gridId, const std::string& stem, const std::string& ext)
{
    if (userId.empty())
        return std::string();
    std::string dir = lowerAscii(userId);
    for (char& c : dir)
        if (c == ' ')
            c = '_';
    return appDir + delim + dir + delim + accountFileName(productionGrid, gridId, stem, ext);
}

// The account's last screen (LLAppViewer::saveFinalSnapshot, get_screen_filename).
inline std::string screenLastPath(const std::string& appDir, const std::string& delim, const std::string& userId, bool productionGrid,
                                  const std::string& gridId)
{
    return accountFile(appDir, delim, userId, productionGrid, gridId, "screen_last", "png");
}

// ---- the first-launch chooser (L1: Modern or Classic, before the first L2) ----
// chosen: SLLoginInterfaceChosen (answered once, Continue or Escape). An existing install has already chosen: it logged
// in before (FirstLoginThisInstall off), it has saved accounts, or its UIRenderer was set by hand (not the default).
inline bool chooserShows(bool chosen, bool firstLoginThisInstall, bool hasSavedAccounts, bool rendererSet)
{
    return !chosen && firstLoginThisInstall && !hasSavedAccounts && !rendererSet;
}

// Continue saves the selected tile; Escape keeps the default, Modern.
inline Choice chooserAnswer(Choice selected, bool escaped) { return escaped ? Choice::Modern : selected; }

// ---- the account's cached picture (login_picture.png, ~128 px, and login_picture.json beside it) ----
inline std::string picturePath(const std::string& appDir, const std::string& delim, const std::string& userId, bool productionGrid,
                               const std::string& gridId)
{
    return accountFile(appDir, delim, userId, productionGrid, gridId, "login_picture", "png");
}

inline std::string pictureInfoPath(const std::string& appDir, const std::string& delim, const std::string& userId, bool productionGrid,
                                   const std::string& gridId)
{
    return accountFile(appDir, delim, userId, productionGrid, gridId, "login_picture", "json");
}

inline constexpr int kPictureSize = 128;

// The centre square of a w x h picture, and the size it is saved at (never scaled up).
struct Crop
{
    int x = 0, y = 0, side = 0, out = 0;
};

inline Crop pictureCrop(int w, int h)
{
    Crop c;
    if (w <= 0 || h <= 0)
        return c;
    c.side = w < h ? w : h;
    c.x    = (w - c.side) / 2;
    c.y    = (h - c.side) / 2;
    c.out  = c.side < kPictureSize ? c.side : kPictureSize;
    return c;
}

// The decoded texture is used once it is 128 px across, or at its last (best) level: no need for the full size.
inline bool pictureReady(int w, int h, bool final) { return final || (w < h ? w : h) >= kPictureSize; }

inline bool isUuid(const std::string& s)
{
    if (s.size() != 36)
        return false;
    for (size_t i = 0; i < s.size(); ++i)
    {
        const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
        if (dash ? s[i] != '-' : !std::isxdigit(static_cast<unsigned char>(s[i])))
            return false;
    }
    return true;
}

inline bool isNullId(const std::string& s) { return s.empty() || s == "00000000-0000-0000-0000-000000000000"; }

// In world, the profile's picture id known: what happens to the cache (once a login).
enum class PictureStep
{
    Keep,   // the same picture is cached, or there is none and nothing is cached
    Write,  // a new picture, or the file went
    Remove, // the profile has no picture now: the chips show initials
};

inline PictureStep pictureStep(const std::string& imageId, const std::string& cachedImageId, bool pngExists)
{
    if (isNullId(imageId))
        return pngExists ? PictureStep::Remove : PictureStep::Keep;
    return lowerAscii(imageId) != lowerAscii(cachedImageId) || !pngExists ? PictureStep::Write : PictureStep::Keep;
}

// In world, the agent's own profile is asked for through the region's AgentProfile capability when it has one (as the
// profile itself asks), else with the UDP request; a capability that never answers is followed by the UDP request once.
enum class ProfileAsk
{
    None,
    Cap,
    Legacy,
};
inline ProfileAsk profileAsk(bool capAvailable) { return capAvailable ? ProfileAsk::Cap : ProfileAsk::Legacy; }
inline ProfileAsk profileAskAgain(ProfileAsk first, bool answered)
{
    return !answered && first == ProfileAsk::Cap ? ProfileAsk::Legacy : ProfileAsk::None;
}
inline constexpr float kProfileWaitSeconds = 20.f; // no answer by then: ask again (or warn)
inline constexpr float kPictureWaitSeconds = 90.f; // the picture not written by then: warn (what the texture is doing)

// login_picture.json: the account's agent id (for the web refresh before login), the picture's id, when it was last
// checked (seconds since 1970) and the picture's own aspect (width / height; the web serves every picture at 4:3).
struct PictureInfo
{
    std::string agentId, imageId;
    int64_t     fetched = 0;
    float       aspect  = 1.f;
};

inline std::string pictureInfoJson(const PictureInfo& i)
{
    return "{\"agent_id\":\"" + (isUuid(i.agentId) ? lowerAscii(i.agentId) : std::string()) + "\",\"image_id\":\"" +
           (isUuid(i.imageId) ? lowerAscii(i.imageId) : std::string()) + "\",\"fetched\":" + std::to_string(i.fetched) +
           ",\"aspect\":" + std::to_string(i.aspect) + "}\n";
}

// The raw text after "key": (a quoted string's inside, or a number's characters); empty when absent.
inline std::string jsonField(const std::string& text, const std::string& key)
{
    const std::string k = "\"" + key + "\"";
    size_t at = text.find(k);
    if (at == std::string::npos)
        return std::string();
    at = text.find(':', at + k.size());
    if (at == std::string::npos)
        return std::string();
    ++at;
    while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at])))
        ++at;
    if (at < text.size() && text[at] == '"')
    {
        const size_t end = text.find('"', at + 1);
        return end == std::string::npos ? std::string() : text.substr(at + 1, end - at - 1);
    }
    size_t end = at;
    while (end < text.size() && (std::isdigit(static_cast<unsigned char>(text[end])) || text[end] == '.' || text[end] == '-'))
        ++end;
    return text.substr(at, end - at);
}

// A damaged or foreign file reads as nothing known: no ids, never checked, square.
inline PictureInfo parsePictureInfo(const std::string& text)
{
    PictureInfo i;
    const std::string agent = jsonField(text, "agent_id"), image = jsonField(text, "image_id");
    i.agentId = isUuid(agent) ? lowerAscii(agent) : std::string();
    i.imageId = isUuid(image) ? lowerAscii(image) : std::string();
    const std::string fetched = jsonField(text, "fetched");
    if (!fetched.empty() && fetched.size() < 19 && fetched.find_first_not_of("0123456789") == std::string::npos)
        i.fetched = static_cast<int64_t>(std::stoll(fetched));
    const std::string aspect = jsonField(text, "aspect");
    if (!aspect.empty() && aspect.size() < 16 && aspect.find_first_not_of("0123456789.") == std::string::npos &&
        std::count(aspect.begin(), aspect.end(), '.') <= 1 && aspect != ".")
    {
        const float a = std::stof(aspect);
        if (a >= 0.25f && a <= 4.f)
            i.aspect = a;
    }
    return i;
}

// ---- the web refresh on the login card: Second Life's public resident page, in the background ----
inline constexpr int64_t kPictureStale = 3 * 24 * 3600; // seconds: a cached picture is checked again after 3 days

// Only on Second Life's own grids (never OpenSim), only for an account whose agent id a login saved (a first login on
// this PC shows initials until then), and only when the picture is missing or stale. The request runs in a coroutine;
// any failure keeps the cache (or the initials).
inline bool webRefresh(bool secondLifeGrid, const PictureInfo& info, bool pngExists, int64_t now)
{
    if (!secondLifeGrid || !isUuid(info.agentId) || isNullId(info.agentId))
        return false;
    const bool stale = info.fetched <= 0 || now - info.fetched > kPictureStale || now < info.fetched;
    const bool knownNone = isNullId(info.imageId) && info.fetched > 0;
    return stale || (!pngExists && !knownNone);
}

inline std::string residentUrl(const std::string& agentId)
{
    return isUuid(agentId) && !isNullId(agentId) ? "https://world.secondlife.com/resident/" + lowerAscii(agentId) : std::string();
}

inline std::string pictureUrl(const std::string& imageId)
{
    return isUuid(imageId) && !isNullId(lowerAscii(imageId))
               ? "https://picture-service.secondlife.com/" + lowerAscii(imageId) + "/256x192.jpg"
               : std::string();
}

enum class WebPage
{
    Unknown,   // not the page we asked for, or no picture id on it: the cache stays
    NoPicture, // the resident has no profile picture
    Picture,
};

struct WebAnswer
{
    WebPage     kind = WebPage::Unknown;
    std::string imageId;
};

// The content="..." of the first <meta> naming `name` (name="..." or property="...").
inline std::string metaContent(const std::string& html, const std::string& name)
{
    for (const char* attr : { "name=\"", "property=\"" })
    {
        const std::string needle = std::string(attr) + name + "\"";
        const size_t at = html.find(needle);
        if (at == std::string::npos)
            continue;
        const size_t close = html.find('>', at);
        const size_t content = html.find("content=\"", at);
        if (content == std::string::npos || (close != std::string::npos && content > close))
            continue;
        const size_t end = html.find('"', content + 9);
        if (end != std::string::npos)
            return html.substr(content + 9, end - content - 9);
    }
    return std::string();
}

// world.secondlife.com/resident/<agent>: <meta name="agentid"> must be the account's own; the picture is its
// <meta name="imageid">, else an og:image on the picture service.
inline WebAnswer parseResidentPage(const std::string& html, const std::string& agentId)
{
    WebAnswer w;
    if (lowerAscii(metaContent(html, "agentid")) != lowerAscii(agentId) || !isUuid(agentId))
        return w;
    std::string image = metaContent(html, "imageid");
    if (!isUuid(image))
    {
        const std::string og = metaContent(html, "og:image");
        const std::string host = "https://picture-service.secondlife.com/";
        image = og.compare(0, host.size(), host) == 0 ? og.substr(host.size(), 36) : std::string();
    }
    if (!isUuid(image))
        return w;
    w.kind    = isNullId(lowerAscii(image)) ? WebPage::NoPicture : WebPage::Picture;
    w.imageId = w.kind == WebPage::Picture ? lowerAscii(image) : std::string();
    return w;
}

// The service's 4:3 image back to the picture's own shape (aspect = its width / height), before the centre square.
struct Size
{
    int w = 0, h = 0;
};

inline Size webFullFrame(int w, int h, float aspect)
{
    Size s{ w, h };
    if (w <= 0 || h <= 0 || !(aspect >= 0.25f && aspect <= 4.f))
        return s;
    s.h = static_cast<int>(static_cast<float>(w) / aspect + 0.5f);
    return s;
}

// A chip's picture as the kit's round picture decorator (llavatar, centre-cropped), quoted so the path survives RCSS;
// "none" (the initials show) when there is no file or no safe quote.
inline std::string avatarDecorator(const std::string& path)
{
    if (path.empty())
        return "none";
    const bool single = path.find('\'') != std::string::npos, dbl = path.find('"') != std::string::npos;
    if (single && dbl)
        return "none";
    const char q = single ? '"' : '\'';
    return std::string("llavatar(") + q + path + q + ")";
}

// ---- a chip's initials (no picture) ----
inline std::string initials(const std::string& name)
{
    std::string out;
    bool start = true;
    for (char c : name)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isspace(u) || c == '.' || c == '_')
        {
            start = true;
            continue;
        }
        if (start && out.size() < 2)
            out += static_cast<char>(std::toupper(u));
        start = false;
    }
    return out.empty() ? "?" : out;
}
// ---- the launch: a splash until the card can draw, then a cross-fade (owner, 2026-11-29: "fade in nicely") ----
// Until the card's document can draw (its interface pipelines may still compile at a cold start), the login screen is
// the card's own base colour with the Slipstream mark centred, breathing; the card then fades in over it while the mark
// fades out. A card that draws within the grace never shows the mark (a warm start: the card's fade-in only). A card
// given up (the classic panel) fades the splash out over the panel.
inline constexpr float kSplashGrace  = 0.25f; // s before the mark starts to appear
inline constexpr float kMarkIn       = 0.6f;  // its own fade-in
inline constexpr float kBreathPeriod = 2.4f;  // the breath: low -> high -> low
inline constexpr float kBreathLow    = 0.55f;
inline constexpr float kBreathHigh   = 0.85f;
inline constexpr float kCrossFade    = 0.3f;  // the card in, the splash out (ease-out)

inline float clamp01(float t) { return t < 0.f ? 0.f : t > 1.f ? 1.f : t; }
// Cubic ease-out: fast at first, settling at the end.
inline float easeOut(float t)
{
    const float u = 1.f - clamp01(t);
    return 1.f - u * u * u;
}
// The mark's opacity `t` seconds after it started breathing: a cosine (eased at both ends) from low to high and back;
// still, half way, with reduce motion.
inline float breath(float t, bool reduceMotion)
{
    if (reduceMotion)
        return (kBreathLow + kBreathHigh) * 0.5f;
    const float k = 0.5f - 0.5f * std::cos(6.28318531f * t / kBreathPeriod);
    return kBreathLow + (kBreathHigh - kBreathLow) * k;
}
inline float markLevel(float shown, bool reduceMotion)
{
    if (shown < kSplashGrace)
        return 0.f;
    const float since = shown - kSplashGrace;
    return easeOut(since / kMarkIn) * breath(since, reduceMotion);
}

struct Launch
{
    bool  drawn = true; // the splash is drawn this frame
    float base  = 1.f;  // its base colour's opacity
    float mark  = 0.f;  // the mark's opacity
    float card  = 0.f;  // the card document's opacity
};
// shown: seconds since the card was asked for (the login screen). drewAt: when the card first drew (-1: not yet).
// gaveUpAt: when the classic panel took over (-1: not). The mark's clock stops at the hand-over, so the cross-fade
// starts from exactly what was on screen.
inline Launch launch(float shown, float drewAt, float gaveUpAt, bool reduceMotion)
{
    Launch      l;
    const bool  drew = drewAt >= 0.f;
    const float end  = drew ? drewAt : gaveUpAt;
    if (end < 0.f)
    {
        l.mark = markLevel(shown, reduceMotion);
        return l;
    }
    const float since = shown - end;
    const float f     = easeOut(since / kCrossFade);
    // (the mark goes in the first half: centred, it would show through the card's middle as the card comes in)
    l.mark            = markLevel(std::min(shown, end), reduceMotion) * (1.f - easeOut(2.f * since / kCrossFade));
    l.card            = drew ? f : 0.f;
    l.base            = drew ? 1.f : 1.f - f; // under the card until it is opaque; over the classic panel, out
    l.drawn           = since < kCrossFade;
    if (!l.drawn)
    {
        l.base = l.mark = 0.f;
        l.card          = drew ? 1.f : 0.f;
    }
    return l;
}

// ---- L7: the card turns into the login's progress (LLProgressView stays the hidden model) ----
// The startup states the steps change at (EStartupState values, passed by the bridge).
// The progress's Cancel (the owner, 2026-12-01: back to the login screen rather than quit), by how far the login got:
// no session yet (the login server's answer pending) -> drop the request; a session but the region not reached ->
// log it out (the viewer's own give-up when the region does not answer does this); past that the viewer cannot back
// out (the agent, the inventory, the avatar are under way) -> quit, and the card says Quit.
enum class LoginCancel { Abandon, LogOut, Quit };
struct CancelStates
{
    int worldInit, seedGrantedWait;
};
inline LoginCancel loginCancel(int state, const CancelStates& s)
{
    if (state < s.worldInit)
        return LoginCancel::Abandon;
    return state <= s.seedGrantedWait ? LoginCancel::LogOut : LoginCancel::Quit;
}
struct ProgressStates
{
    int cleanup, processResponse, worldInit, inventorySend, started;
};
// The step under way: 0 connecting, 1 signing in, 2 the world and the region, 3 your avatar (inventory, textures,
// wearables), 4 every step done (in world).
inline int progressPhase(int state, const ProgressStates& s)
{
    return state >= s.started ? 4 : state >= s.inventorySend ? 3 : state >= s.worldInit ? 2 : state >= s.processResponse ? 1 : 0;
}
enum class StepState
{
    Pending,
    Now,
    Done,
};
inline StepState stepState(int step, int phase) { return step < phase ? StepState::Done : step == phase ? StepState::Now : StepState::Pending; }
// A step that is slow says how long it has taken, after 10 s (whole seconds; 0: not yet).
inline int slowSeconds(float seconds) { return seconds >= 10.f ? int(seconds) : 0; }
// The card is the login's progress: the login was started from the card and is under way (STATE_LOGIN_CLEANUP up to the
// world; also while the progress view is hidden for a prompt: a code, the terms, a certificate, which then sit over the
// card), or the world is fading in (the progress view's own fade). A teleport's progress in world stays classic.
inline bool progressCard(bool fromCard, bool loggingIn, bool progressShown, bool inWorld, bool fadingToWorld)
{
    return fromCard && (loggingIn || (inWorld && progressShown && fadingToWorld));
}
// The card's opacity as the progress view fades into the world (its own 1 s fade: 0 just started .. 1 done).
inline float worldFade(float faded) { return 1.f - clamp01(faded); }

// ---- the classic chrome under the card (owner, 2026-11-30: the toolbars showed under "Connecting to region...") ----
// The classic chrome: the toolbars (and the chiclets with them), the top row (the menu bar, the status bar, the nav bar)
// and the mini location bar. Login builds and shows it partway through (initWorldUI, STATE_WORLD_INIT), over the card's
// backdrop. While the card shows (L2..L7: its fields and prompts, the progress, the fade into the world) the card
// holds it hidden, in any mode; when it lets go it gives back exactly what it hid.
enum class Chrome
{
    Held,    // hidden under the card
    AsLogin, // given back: as login, the classic panel or (Classic) the world has it
    NewUI,   // given back and taken by the new interface in the same step (no frame of classic chrome before the bar)
};
// cardShown: the card shows (its fields, a prompt, or the login's progress and its fade into the world). fromCard: the
// login under way was started from the card. classicPanel: the classic panel is the login screen (the fallback).
// newUi: the new interface runs (Modern, its RmlUi host not failed).
inline Chrome chrome(bool cardShown, bool fromCard, bool classicPanel, bool inWorld, bool newUi)
{
    if (cardShown || (fromCard && !classicPanel && !inWorld))
        return Chrome::Held; // (a login from the card between two surfaces: on its way back to the card after a failure)
    return inWorld && newUi ? Chrome::NewUI : Chrome::AsLogin;
}

// A kit token's colour ("#rrggbb" or "#rrggbbaa", as ssnewuikitstyle's table writes them) in 0..1: the splash and the
// login screen's clear colour are the card's base, $solid, read from the kit's table (no colour of their own).
inline bool tokenColour(const std::vector<std::pair<std::string, std::string>>& tokens, const char* name, float out[4])
{
    for (const auto& t : tokens)
    {
        if (t.first != name)
            continue;
        const std::string& v = t.second;
        if ((v.size() != 7 && v.size() != 9) || v[0] != '#')
            return false;
        float c[4] = { 0.f, 0.f, 0.f, 1.f };
        for (size_t i = 1, k = 0; i + 2 <= v.size() && k < 4; i += 2, ++k)
        {
            int byte = 0;
            for (size_t j = i; j < i + 2; ++j)
            {
                const char ch = char(std::tolower(static_cast<unsigned char>(v[j])));
                const int  d  = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1;
                if (d < 0)
                    return false;
                byte = byte * 16 + d;
            }
            c[k] = float(byte) / 255.f;
        }
        std::copy(c, c + 4, out);
        return true;
    }
    return false;
}

// ---- the Menu (owner, 2026-11-29: "like the interface's", not a dump of menu_login.xml) ----
// The login menu's items by their XUI names, in the card's order; each row runs the classic item (its own handler,
// keys, check and availability). Help and Develop are submenus; Develop holds every debug / developer item and shows
// only while the classic debug menu is shown (Ctrl+Alt+D, UseDebugMenus), as in the classic login menu.
struct MenuSlot
{
    enum Kind { Item, Sep, Help, Develop } kind;
    const char* name;
};
inline std::vector<MenuSlot> menuTop()
{
    return { { MenuSlot::Item, "Preferences..." }, { MenuSlot::Item, "Grid Manager" }, { MenuSlot::Item, "Fullscreen" },
             { MenuSlot::Sep, "" },                { MenuSlot::Help, "Help" },          { MenuSlot::Item, "First Run Chooser" },
             { MenuSlot::Item, "Report Bug" },     { MenuSlot::Item, "Check For Updates" },
             { MenuSlot::Item, "About Second Life" }, { MenuSlot::Sep, "" },          { MenuSlot::Item, "Quit" },
             { MenuSlot::Develop, "Debug" } };
}
// Help's rows ("-" a line): Slipstream's help and website, then Second Life's help items.
inline std::vector<std::string> menuHelp()
{
    return { "Slipstream Help", "Slipstream Website", "-", "How To", "Knowledge Base", "Wiki", "Community Forums", "Support portal",
             "Second Life Blogs" };
}
inline bool developShown(bool debugMenuShown) { return debugMenuShown; }

// ---- folds (owner: Options and the one-button <-> fields change slide, no jump) ----
// A fold's max-height is its content's measured height when open and 0 shut; RCSS transitions it (and its opacity).
inline constexpr float kFoldSeconds = 0.2f;
inline std::string foldMax(bool open, float measuredDp)
{
    if (!open || measuredDp <= 0.f)
        return "0dp";
    return std::to_string(int(std::ceil(measuredDp))) + "dp";
}
// The card is laid out every frame while a fold moves (the transition runs in the context's Update).
inline bool foldMoving(float sinceChange) { return sinceChange >= 0.f && sinceChange < kFoldSeconds + 0.05f; }

// ---- L5: the two-factor code (owner: a card step, 6 boxes, the 6th digit submits) ----
// The code as typed or pasted: its digits only, at most six (an authenticator's code; spaces and dashes dropped).
inline std::string codeDigits(const std::string& typed)
{
    std::string out;
    for (char c : typed)
        if (c >= '0' && c <= '9' && out.size() < 6)
            out += c;
    return out;
}
inline bool codeComplete(const std::string& digits) { return digits.size() == 6; }
// The six boxes, each a digit or empty.
inline std::vector<std::string> codeBoxes(const std::string& digits)
{
    std::vector<std::string> boxes(6);
    for (size_t i = 0; i < digits.size() && i < 6; ++i)
        boxes[i] = std::string(1, digits[i]);
    return boxes;
}
// The box with the focus ring: the next one to fill (the last when full).
inline int codeFocus(const std::string& digits) { return int(std::min<size_t>(digits.size(), 5)); }
// The grid asks again after a code was sent in this login: that code was refused (the boxes clear, the message is the error).
inline bool codeAgain(bool codeSent) { return codeSent; }

// ---- L6: the grids in the card (the classic grid manager's rules) ----
// A grid can be removed unless it is one of Second Life's, or the grid of a running session (not at the login screen).
inline bool gridRemovable(bool systemGrid, bool current, bool atLoginScreen) { return !systemGrid && (!current || atLoginScreen); }
// Add: an address typed, and no other being checked (the grid's get_grid_info answers, then it is added under its name).
inline bool gridAddable(const std::string& uri, bool busy) { return !busy && !blank(uri); }

// ---- classic prompts over the card (owner: a prompt too big for a card step stays classic, over a dimmed card) ----
// A modal dialog (a certificate, an alert) or a prompt window (the terms of service, a critical message) is up.
inline bool dimmed(bool modalShown, bool promptWindowShown) { return modalShown || promptWindowShown; }

// ---- the grid status pill (top left: "Second Life · online"; the grid status feed, Second Life's grids only) ----
enum class GridState
{
    Unknown,     // nothing parseable: no pill
    Online,      // no incident under way
    Issues,      // an incident under way (investigating, identified, monitoring ...)
    Maintenance, // a scheduled maintenance under way
};
// The feed (Atom, newest first): each entry is an incident or a maintenance; its content is escaped HTML with its updates
// newest first, each "<small>date</small><br> <strong>Word</strong> - text", and a scheduled event's content starts
// with a "<strong>THIS IS A SCHEDULED EVENT ...</strong>" banner (2026-11-29: that banner read as "having issues").
// An entry's state now is the word after its first <small> (its latest update); "Update" keeps the state of the update
// before it. Every entry counts: an incident under way anywhere -> issues, else a maintenance under way -> maintenance,
// else online (a maintenance only scheduled is online: kept as `planned`, never alarming about next week).
struct GridFeed
{
    GridState   state   = GridState::Unknown;
    std::string link;            // the page of the incident (or maintenance) the state comes from
    bool        planned = false; // a maintenance is scheduled (not under way)
};
namespace detail
{
// The escaped HTML of an entry's content, unescaped (only what statuspage escapes: &lt; &gt; &quot; &#39; &amp;).
inline std::string unescapeHtml(const std::string& s)
{
    static const std::pair<const char*, char> kEntities[] = { { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&#39;", '\'' },
                                                              { "&amp;", '&' } };
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();)
    {
        bool done = false;
        if (s[i] == '&')
            for (const auto& e : kEntities)
            {
                const size_t n = std::char_traits<char>::length(e.first);
                if (s.compare(i, n, e.first) == 0)
                {
                    out += e.second;
                    i += n;
                    done = true;
                    break;
                }
            }
        if (!done)
            out += s[i++];
    }
    return out;
}
inline std::string trimmed(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return std::string();
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
enum class Step
{
    None,    // no status found
    Done,    // resolved, completed, postmortem
    Planned, // scheduled
    Upkeep,  // in progress, verifying
    Issue,   // investigating, identified, monitoring, anything else
};
inline Step stepOf(const std::string& word)
{
    const std::string w = lowerAscii(trimmed(word));
    if (w == "resolved" || w == "completed" || w == "postmortem")
        return Step::Done;
    if (w == "scheduled")
        return Step::Planned;
    if (w == "in progress" || w == "verifying")
        return Step::Upkeep;
    return Step::Issue;
}
// The entry's state now: its updates' words in order (newest first), each the first <strong> after a <small>; an
// entry with no <small> (an older layout) has its first <strong> that is not the scheduled-event banner.
inline Step entryStep(const std::string& html)
{
    std::vector<std::string> words;
    for (size_t at = html.find("<small"); at != std::string::npos; at = html.find("<small", at + 1))
    {
        const size_t open = html.find("<strong>", at);
        const size_t close = open == std::string::npos ? std::string::npos : html.find("</strong>", open + 8);
        if (close == std::string::npos)
            break;
        words.push_back(html.substr(open + 8, close - open - 8));
        at = close;
    }
    if (words.empty())
        for (size_t open = html.find("<strong>"); open != std::string::npos; open = html.find("<strong>", open + 8))
        {
            const size_t close = html.find("</strong>", open + 8);
            if (close == std::string::npos)
                break;
            const std::string w = html.substr(open + 8, close - open - 8);
            if (lowerAscii(trimmed(w)).compare(0, 18, "this is a schedule") != 0)
            {
                words.push_back(w);
                break;
            }
        }
    for (const std::string& w : words)
        if (lowerAscii(trimmed(w)) != "update")
            return stepOf(w);
    return words.empty() ? Step::None : Step::Issue; // only "Update"s: something is going on
}
// The entry's page: its <link rel="alternate" ... href="...">.
inline std::string entryLink(const std::string& entry)
{
    for (size_t at = entry.find("<link"); at != std::string::npos; at = entry.find("<link", at + 5))
    {
        const size_t end = entry.find('>', at);
        const std::string tag = entry.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (tag.find("rel=\"alternate\"") == std::string::npos)
            continue;
        const size_t href = tag.find("href=\"");
        if (href == std::string::npos)
            continue;
        const size_t q = tag.find('"', href + 6);
        return q == std::string::npos ? std::string() : unescapeHtml(tag.substr(href + 6, q - href - 6));
    }
    return std::string();
}
} // namespace detail
inline GridFeed readGridFeed(const std::string& atom)
{
    GridFeed feed;
    if (atom.find("<feed") == std::string::npos)
        return feed; // nothing parseable: no pill
    feed.state = GridState::Online;
    std::string upkeepLink;
    bool        upkeep = false;
    for (size_t at = atom.find("<entry"); at != std::string::npos; at = atom.find("<entry", at + 6))
    {
        const size_t end = atom.find("</entry>", at);
        const std::string e = atom.substr(at, end == std::string::npos ? std::string::npos : end - at);
        const size_t c = e.find("<content");
        const size_t body = c == std::string::npos ? std::string::npos : e.find('>', c);
        const std::string html = detail::unescapeHtml(body == std::string::npos ? std::string() : e.substr(body + 1));
        switch (detail::entryStep(html))
        {
            case detail::Step::Issue:
                feed.state = GridState::Issues;
                feed.link  = detail::entryLink(e);
                return feed; // (the newest incident under way: its page)
            case detail::Step::Upkeep:
                if (!upkeep)
                    upkeepLink = detail::entryLink(e);
                upkeep = true;
                break;
            case detail::Step::Planned:
                feed.planned = true;
                break;
            case detail::Step::Done:
            case detail::Step::None:
                break;
        }
        if (end == std::string::npos)
            break;
        at = end;
    }
    if (upkeep)
    {
        feed.state = GridState::Maintenance;
        feed.link  = upkeepLink;
    }
    return feed;
}
inline GridState gridStatus(const std::string& atom) { return readGridFeed(atom).state; }
// The status page: the feed's site ("https://host/").
inline std::string statusPage(const std::string& feedUrl)
{
    const size_t scheme = feedUrl.find("://");
    if (scheme == std::string::npos || (feedUrl.compare(0, scheme, "https") != 0 && feedUrl.compare(0, scheme, "http") != 0))
        return std::string();
    const size_t slash = feedUrl.find('/', scheme + 3);
    return (slash == std::string::npos ? feedUrl : feedUrl.substr(0, slash)) + "/";
}
// Where a click on the pill goes (in the browser): the page of the incident or maintenance under way, when it is on the
// status site itself; otherwise (online, no link, a link elsewhere) the status site.
inline std::string statusLink(const GridFeed& feed, const std::string& feedUrl)
{
    const std::string site = statusPage(feedUrl);
    if (feed.state == GridState::Issues || feed.state == GridState::Maintenance)
        if (!site.empty() && feed.link.size() > site.size() && feed.link.compare(0, site.size(), site) == 0)
            return feed.link;
    return site;
}

// ---- Task 5: the first-run choice ("Coming from another viewer?") as a card step, after L1 ----
// The card will ask it (the window waits): the card shows and the choice is due (a fresh install that has not seen it).
inline bool welcomeWaits(bool cardShows, bool due) { return cardShows && due; }
// Ask it now: waiting, the card up, L1 not showing (answered, or none), on the login screen.
inline bool welcomeNow(bool waiting, bool cardUp, bool chooserShown, bool loginScreen)
{
    return waiting && cardUp && !chooserShown && loginScreen;
}
// The choice made at first: the first viewer found on this computer (never the defaults), else the last choice made
// there (when it is still one), else none (Continue waits for one).
inline int welcomePreselect(const std::vector<std::string>& ids, const std::vector<bool>& found, const std::string& defaultsId,
                            const std::string& last)
{
    for (size_t i = 0; i < ids.size() && i < found.size(); ++i)
        if (found[i] && ids[i] != defaultsId)
            return int(i);
    for (size_t i = 0; i < ids.size(); ++i)
        if (!last.empty() && ids[i] == last)
            return int(i);
    return -1;
}
// The import is offered for a found viewer that is not the defaults (the window's import_check asks the same).
inline bool welcomeImport(const std::string& choice, bool found, const std::string& defaultsId)
{
    return !choice.empty() && choice != defaultsId && found;
}
inline bool welcomeContinue(const std::string& choice) { return !choice.empty(); }

// ---- the card's height across a pane change (owner: it animates; RmlUi cannot transition height: auto) ----
// Since the change (< 0: none): the old pane's height held until the new one is measured, then the new one's (the
// transition runs to it), then auto again after kPaneSeconds. Nothing measured before: no animation.
inline constexpr float kPaneSeconds = 0.25f;
inline std::string paneHeight(float since, float fromDp, float toDp)
{
    if (since < 0.f || since >= kPaneSeconds || fromDp <= 0.f)
        return "auto";
    const float h = toDp > 0.f ? toDp : fromDp;
    return std::to_string(int(std::ceil(h))) + "dp";
}
inline bool paneMoving(float since) { return since >= 0.f && since < kPaneSeconds + 0.05f; }

// ---- quitting from the card (owner: no cut to black): the card fades out, then the viewer quits ----
inline float quitFade(float since) { return 1.f - easeOut(since / kCrossFade); }
inline bool  quitDone(float since) { return since >= kCrossFade; }

// ---- Task 5: a certificate prompt at login as a card step (owner) ----
// The notification is made as before but not shown classic; the card shows its information and answers it with the
// form's own button (as the classic alert's button does), so trust_cert_done / general_cert_done run unchanged.
enum class CertKind
{
    None,         // not a certificate prompt the card knows: the classic dialog
    Trust,        // TrustCertificateError: an unknown authority; Trust or Cancel
    General,      // GeneralCertificateError: the reason and the certificate; OK
    GeneralShort, // GeneralCertificateErrorShort: the reason; OK
};
inline CertKind certKind(const std::string& notification)
{
    if (notification == "TrustCertificateError")
        return CertKind::Trust;
    if (notification == "GeneralCertificateError")
        return CertKind::General;
    if (notification == "GeneralCertificateErrorShort")
        return CertKind::GeneralShort;
    return CertKind::None;
}
// A button of the notification's form: its name (the response's key), its label and its option (the form's index,
// what LLNotification::getSelectedOption returns for it).
struct CertButton
{
    std::string name, label;
    int         option = -1;
};
// A choice on the card: the button it presses; `safe` = the one that never trusts (filled, focused, Enter and Escape).
struct CertChoice
{
    std::string name, label;
    int         option = -1;
    bool        safe   = false;
};
// The card's choices, the risky one first and the safe one last; empty when the form is not the one the card knows
// (the classic dialog then). Trust: exactly option 0 (trust the authority) and 1 (don't); the general errors: one OK (0).
inline std::vector<CertChoice> certChoices(CertKind kind, const std::vector<CertButton>& form)
{
    std::vector<CertChoice> out;
    if (kind == CertKind::Trust)
    {
        if (form.size() != 2)
            return out;
        const CertButton* yes = nullptr;
        const CertButton* no  = nullptr;
        for (const CertButton& b : form)
        {
            if (b.option == 0)
                yes = &b;
            else if (b.option == 1)
                no = &b;
        }
        if (!yes || !no)
            return out;
        out.push_back({ yes->name, yes->label, 0, false });
        out.push_back({ no->name, no->label, 1, true });
    }
    else if (kind == CertKind::General || kind == CertKind::GeneralShort)
    {
        if (form.size() != 1 || form[0].option != 0)
            return out;
        out.push_back({ form[0].name, form[0].label, 0, true });
    }
    return out;
}
// The choice Enter and Escape answer: the safe one (never trust), by the dialog rules (ssdialog::plan): the risky Trust
// is a destructive answer, so never the default; the safe one is the default and the cancel, so Enter and Escape both
// answer it (as the classic dialog's security rule); -1 for none.
inline int certKeyChoice(const std::vector<CertChoice>& choices)
{
    std::vector<ssdialog::Button> buttons;
    for (const CertChoice& c : choices)
        buttons.push_back({ c.name, c.label, c.safe, c.safe, !c.safe });
    const ssdialog::Plan p = ssdialog::plan(buttons, false);
    return p.enter >= 0 && p.enter == p.esc ? p.enter : -1;
}
// The quit question at login (the classic ConfirmQuit, okcancelignore: Quit is option 0) as a card step on the certificate
// step's layout: laid out by the dialog rules (ssdialog::plan): Don't Quit, then the action, Quit, last; Enter quits, Escape
// stays. Nothing is lost at login, so neither is drawn as destructive (`safe` both).
struct QuitAsk
{
    std::vector<CertChoice> choices;
    int                     enter = -1, esc = -1;
};
inline QuitAsk quitAsk(const std::string& stay, const std::string& quit)
{
    const std::vector<ssdialog::Button> form = { { "stay", stay, false, true, false }, { "quit", quit, true, false, false } };
    const ssdialog::Plan p = ssdialog::plan(form, false);
    QuitAsk out;
    for (int i : p.order)
    {
        out.choices.push_back({ form[size_t(i)].name, form[size_t(i)].label, i == 1 ? 0 : 1, true });
        if (i == p.enter)
            out.enter = int(out.choices.size()) - 1;
        if (i == p.esc)
            out.esc = int(out.choices.size()) - 1;
    }
    return out;
}
// The classic dialog's certificate lines (notifications.xml), each a strings.xml label and transform_cert_args'
// argument; `more` folds it under "Certificate Information" (subject, issuer, validity and the SHA1 fingerprint show).
struct CertRow
{
    const char* label;
    const char* arg;
    bool        more;
};
inline std::vector<CertRow> certRows(CertKind kind)
{
    if (kind != CertKind::Trust && kind != CertKind::General)
        return {};
    return { { "NewUILoginCertSubject", "SUBJECT_NAME_STRING", false }, { "NewUILoginCertIssuer", "ISSUER_NAME_STRING", false },
             { "NewUILoginCertValidFrom", "VALID_FROM", false },         { "NewUILoginCertValidTo", "VALID_TO", false },
             { "NewUILoginCertSha1", "SHA1_DIGEST", false },             { "NewUILoginCertMd5", "MD5_DIGEST", true },
             { "NewUILoginCertKeyUsage", "KEYUSAGE", true },             { "NewUILoginCertExtKeyUsage", "EXTENDEDKEYUSAGE", true },
             { "NewUILoginCertKeyId", "SUBJECTKEYIDENTIFIER", true } };
}
// The classic first line, whether [REASON] follows it, and the question (only where there is a choice): strings.xml keys.
inline const char* certHeadline(CertKind kind) { return kind == CertKind::Trust ? "NewUILoginCertUnknownCA" : "NewUILoginCertNoConnect"; }
inline bool        certShowsReason(CertKind kind) { return kind == CertKind::General || kind == CertKind::GeneralShort; }
inline const char* certQuestion(CertKind kind) { return kind == CertKind::Trust ? "NewUILoginCertQuestion" : ""; }

// ---- Task 5: the terms of service and critical messages in a kit window over the dimmed card (owner) ----
// LLFloaterTOS stays the model with every control: the card draws the kit window (header, heading, the page's place,
// the agreement, the buttons) and the floater's own controls lie, undrawn, where the card drew theirs.
enum class TermsDraw
{
    Classic, // no card: the classic floater as before
    Hidden,  // the card's window is not laid out yet: the floater draws nothing (no classic frame for a frame)
    Page,    // in the kit window: the floater draws only its page (the browser)
};
inline TermsDraw termsDraw(bool cardUp, bool laidOut) { return !cardUp ? TermsDraw::Classic : laidOut ? TermsDraw::Page : TermsDraw::Hidden; }
// The header's close: the terms' Cancel (the same response); a critical message offers only Continue, so none.
inline bool termsClose(bool critical, bool hasCancel) { return !critical && hasCancel; }
// A rect of the card (UI units from the window's top left) in the classic views' units (from the bottom left), whole.
struct LLBox
{
    int left = 0, bottom = 0, right = 0, top = 0;
};
inline LLBox toBottomLeft(float x, float y, float w, float h, float rootHeight)
{
    LLBox b;
    b.left   = int(std::lround(x));
    b.right  = int(std::lround(x + w));
    b.top    = int(std::lround(rootHeight - y));
    b.bottom = int(std::lround(rootHeight - y - h));
    return b;
}

} // namespace sslogin
