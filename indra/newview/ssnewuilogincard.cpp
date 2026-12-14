// #703 The login card's controller (ssnewuilogincard.h): binds the "login" model of ssnewuilogindocs.h, keeps the
// card's own state (the password as typed, Options, the menus, the Modern / Classic choice) and asks sslogin
// (ssnewuilogin.h) what follows. The login itself goes through the Bridge the classic panel fills.
#include "llviewerprecompiledheaders.h"
#include "ssnewuilogincard.h"

#include "ssnewuilogindocs.h"
#include "ssnewuikitvalues.h" // sskit::kRowDp (the Menu's rows)
#include "ssnewuiimagegeometry.h" // llavatar()
#include "llfocusmgr.h"
#include "llframetimer.h"
#include "llkeyboard.h"
#include "llmenugl.h"
#include "llmodaldialog.h"
#include "llrender.h"
#include "llrender2dutils.h" // gl_rect_2d (the launch's splash)
#include "lluiimage.h"
#include "ssrmluihost.h"   // ssRmlUiCursorType
#include "lltrans.h"
#include "llui.h"
#include "llview.h"
#include "llviewermenu.h"  // gMenuHolder
#include "llwindow.h"
#include "vkgfx/vk_ui_texture_host.h" // slUIMarkExternalLayer

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Input.h>
#include <algorithm>
#include <cstdio>
#include <chrono>
#include <new>
#include <utility>

namespace
{
using Card = SSNewUILoginCard;

struct ViewAccount
{
    std::string label, initials;
    std::string pic = "none"; // the round picture's decorator (a style: never empty)
    bool        hasPic = false;
};

struct ViewGrid
{
    std::string name, uri;
    bool        on = false, removable = false;
};

struct ViewStep
{
    std::string label;
    int         state = 0; // 0 pending, 1 now, 2 done
};

// Task 5: a certificate's line, a choice of its prompt
struct ViewCertRow
{
    std::string label, value;
};

struct ViewWelcome
{
    std::string label, desc;
    bool        found = false;
};

struct ViewChoice
{
    std::string label;
    bool        safe = false;
};

struct ViewItem
{
    std::string label, keys;
    bool        sep = false, head = false, enabled = true, on = false, branch = false;
};

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    Card::Bridge          bridge;
    Card::Fields          fields;
    sslogin::Password     password;

    // the model
    bool                     chips = false, nameErr = false, passErr = false, passShown = false, caps = false, canShow = false;
    bool                     remember = true, optionsOpen = false, gridShown = false, regionShown = false, vrShown = false, startsShown = false;
    bool                     modern = true, menuOpen = false, chipMenu = false, snap = false;
    // the backdrop's motion (sslogin: the drift, the parallax, the Flow fields), moved by transforms from sync()
    bool                     moving = false;        // the backdrop's clock runs (Modern, focused, no reduce motion)
    bool                     parallax = false;      // the picture follows the pointer
    float                    flowStrength = -1.f;   // (the fields' decorators were made for it; none yet)
    float                    clock = sslogin::kFlowStart; // seconds of motion so far (paused while not moving)
    float                    parX = 0.f, parY = 0.f; // the parallax as it is now (px), easing to the pointer's target
    float                    mouseX = -1.f, mouseY = -1.f; // the pointer in context px (none yet: centred)
    float                    bdW = 0.f, bdH = 0.f;  // the context's size the fields' boxes were made for
    std::chrono::steady_clock::time_point bdTick{}; // the last backdrop step
    std::string              flL = "0px", flT = "0px", flW = "0px", flH = "0px"; // a field's box (all five the same)
    // each field's decorator, transform and opacity (bound one by one: fd0 .. fo4)
    std::string              fd0 = "none", fd1 = "none", fd2 = "none", fd3 = "none", fd4 = "none";
    std::string              ft0 = "none", ft1 = "none", ft2 = "none", ft3 = "none", ft4 = "none";
    std::string              fo0 = "1", fo1 = "1", fo2 = "1", fo3 = "1", fo4 = "1";
    std::string* fd[sslogin::kFlowFields] = { &fd0, &fd1, &fd2, &fd3, &fd4 };
    std::string* ft[sslogin::kFlowFields] = { &ft0, &ft1, &ft2, &ft3, &ft4 };
    std::string* fo[sslogin::kFlowFields] = { &fo0, &fo1, &fo2, &fo3, &fo4 };
    State() = default;
    State(const State&) = delete; // (the pointers above are into itself)
    State& operator=(const State&) = delete;
    std::string              camT = "none", parT = "none"; // the drift and the parallax
    std::string              dither = "none";       // the backdrop's dither tile (a decorator)
    std::chrono::steady_clock::time_point snapShownAt{}; // the last screen came in (its fade-in runs in the context's Update)
    // the folds (sslogin::foldMax): the one-button rows, the fields, Options; their max-heights as bound
    std::string              foldOne = "0dp", foldFields = "0dp", foldOpts = "0dp";
    bool                     foldReady = false;     // measured once: transitions from then on (no slide at the first frame)
    std::chrono::steady_clock::time_point foldMovedAt{};
    bool                     chooser = false;       // L1, the first-launch chooser, is up
    bool                     chooserDone = false;   // answered this session (it never comes back)
    bool                     choiceTouched = false; // the user picked Modern / Classic: a refresh keeps it
    bool                     one = false;           // one button (L3): a saved account with a stored password, no fields
    bool                     revealed = false;      // the fields asked for on that account (its name or Change)
    bool                     failedHere = false;    // the last login failed for the account shown (sslogin::failedFor)
    bool                     errShown = false;      // the grid's message shows (about the account shown)
    bool                     nameFocused = false;   // (the fields' focus ring)
    bool                     hasMark = false;       // the title's logo mark has its image
    bool                     clearPanelPass = false; // a failed login emptied a typed password: the panel's copy too (notice)
    int                      pendingFocus = 0;      // a field to focus once it is laid out: 1 the name, 2 the password
    std::string              failedName;            // the name the last failed login was for
    std::string              markSrc = "none";
    std::string              prevModern = "none", prevClassic = "none";
    std::vector<ViewAccount> accounts;
    std::vector<std::string> grids, starts;
    std::vector<ViewItem>    menu, fly;             // the Menu's rows, the open submenu's (Help, Develop)
    std::vector<Card::MenuItem> menuRows;           // what they run (the bridge's rows)
    int                      flyOf = -1;            // the top row whose submenu is open
    std::string              flyTop = "0dp", flyMax = "none"; // where it opens: beside its row, inside the window
    int                      account = -1, grid = 0, start = 0, chipFor = -1;
    std::string              name, pass, region, error, version, snapshot = "none";
    std::string              chipMenuX = "0dp", chipMenuY = "0dp";
    std::string              reveal = "0";          // the document's opacity: its fade-in (sslogin::launch), "0" until drawn
    std::string              showLabel, optionsLabel, passHint;
    // labels (strings.xml)
    std::string lTitle, lUsername, lPassword, lCaps, lNameErr, lPassErr, lRemember, lGrid, lManageGrids, lStartAt, lRegion, lVr,
        lVrHint, lLogIn, lCreate, lForgot, lModern, lClassic, lAdd, lForget, lMenu, lQuit, lShow, lHide, lOptions, lOptionsOpen,
        lContinue, lModernDesc, lClassicDesc, lChooseHint, lAs, lChange, lCancel;
    // L7: the login's progress (setProgress)
    bool                     progress = false, pCancel = false, pQuit = false, pHasPic = false;
    std::vector<ViewStep>    steps;
    std::string              pText, pMotd, pIface, pBar = "0%", pName, pInitials, pPic = "none";
    std::chrono::steady_clock::time_point progressAt{}; // the progress pane came in (its fade-in runs in the Update)
    // L5: the two-factor code
    bool                     mfa = false, mfaErr = false, mfaTrustShown = false, mfaTrust = true, mfaReady = false;
    std::string              mfaCode, seenCode, mfaMsg;
    std::vector<std::string> mfaBoxes = std::vector<std::string>(6);
    int                      mfaFocus = 0;
    std::function<void(bool, const std::string&, bool)> mfaAnswer;
    std::string              lCodeTitle, lTrust, lBack;
    bool                     dim = false;           // a classic prompt is over the card
    int                      paneShown = 0;         // the pane last laid out (its fade-in runs in the Update)
    bool                     statusShown = false, statusOk = true; // the grid status pill
    std::string              statusText;
    std::chrono::steady_clock::time_point dimAt{};  // (its scrim fades in the context's Update)
    // L6: the grids
    bool                     gridStep = false, gridBusy = false, gridErr = false, gridCanAdd = false;
    std::vector<Card::GridRow> gridData;
    std::vector<ViewGrid>    gridRows;
    std::string              gridUri, seenUri, gridMsg;
    std::string              lGrids, lAddGrid, lAddHint, lAdd2, lRemove;
    // Task 5: a certificate prompt (above every other step)
    bool                     cert = false, certMoreOpen = false;
    std::string              cHead, cReason, cQuestion, cHost, certMoreLabel;
    std::vector<ViewCertRow> cRows, cMore;
    std::vector<ViewChoice>  certChoices;
    std::vector<sslogin::CertChoice> certData;
    int                      certKey = -1, certEsc = -1; // Enter's choice (the filled one) and Escape's
    std::function<void(const std::string&)> certAnswer;
    std::string              lCertInfo, lCertMore, lCertLess, lCertServer;
    // Task 5: the terms / a critical message in the kit window
    Card::Terms              termsNow;
    bool                     terms = false, tCritical = false, tPage = false, tClose = false, tAgreeShown = false, tAgreeOn = false,
                             tChecked = false, tCancelShown = false, tGoOn = false;
    std::string              tTitle, tHeading, tMessage, tAgree, tCancel, tGo;
    int                      tHover = 0, tFocus = 0;
    // Task 5: the first-run choice
    bool                     welcome = false, wImportShown = false, wImportOn = true, wGoOn = false;
    int                      wChosen = -1;
    std::vector<ViewWelcome> wTiles;
    std::string              wImportText, lWTitle, lWFound, lWImport, lWHelp, lWSkip, lWGo;
    Card::WelcomeStep        welcomeData;
    // the card's height across a pane change (sslogin::paneHeight)
    std::string              panesH = "auto";
    float                    panesDp = 0.f, paneFromDp = 0.f, paneToDp = 0.f;
    std::chrono::steady_clock::time_point paneChangedAt{};
    bool                     paneChanging = false;

    // what the last sync saw (a change since is the user's)
    std::string seenName, seenPass, seenRegion;
    int         seenGrid = 0, seenStart = 0;
    bool        passFocused = false, reduceMotion = false, focused = true;
    bool        changed = true; // the model changed since the host last synced
};
State* gState = nullptr;

std::string tr(const char* key) { return LLTrans::getString(key); }

// The backdrop's motion, by transforms only (no layout, no decorator rebuilt): the drift (sslogin::driftPose) and the
// parallax (sslogin::parallaxTarget, eased by sslogin::follow) of the last screen, and the Flow fields
// (sslogin::flowField). Reduce motion: no drift, no parallax, the fields at the demo's first frame. Returns whether the
// parallax is still easing (a frame is needed).
bool stepBackdrop(State* s, float dt)
{
    if (!s->context)
        return false;
    const Rml::Vector2i dims = s->context->GetDimensions();
    const float w = float(std::max(1, dims.x)), h = float(std::max(1, dims.y));
    if (w != s->bdW || h != s->bdH)
    {
        s->bdW = w;
        s->bdH = h;
        const sslogin::Box b = sslogin::flowBox(w, h);
        s->flL = sslogin::boxPx(b.left);
        s->flT = sslogin::boxPx(b.top);
        s->flW = sslogin::boxPx(b.w);
        s->flH = sslogin::boxPx(b.h);
        for (const char* v : { "flL", "flT", "flW", "flH" })
            s->model.DirtyVariable(v);
    }
    if (s->moving)
        s->clock += std::clamp(dt, 0.f, 0.1f);
    const auto set = [s](std::string& var, const std::string& value, const char* name)
    {
        if (var != value)
        {
            var = value;
            s->model.DirtyVariable(name);
        }
    };
    static const char* kFt[] = { "ft0", "ft1", "ft2", "ft3", "ft4" };
    static const char* kFo[] = { "fo0", "fo1", "fo2", "fo3", "fo4" };
    for (int i = 0; i < sslogin::kFlowFields; ++i)
    {
        const sslogin::FlowField f = sslogin::flowField(i, s->clock, w, h);
        set(*s->ft[i], sslogin::flowTransform(f), kFt[i]);
        set(*s->fo[i], sslogin::fmtNum(f.opacity, 3), kFo[i]);
    }
    const bool drifts = s->snap && s->modern && !s->reduceMotion;
    set(s->camT, drifts ? sslogin::poseTransform(sslogin::driftPose(s->clock - sslogin::kFlowStart, w, h)) : std::string("none"), "camT");
    bool easing = false;
    if (s->parallax)
    {
        const sslogin::Pose target = s->mouseX < 0.f ? sslogin::Pose{ sslogin::kParallaxScale, 0.f, 0.f }
                                                     : sslogin::parallaxTarget(s->mouseX, s->mouseY, w, h);
        s->parX = sslogin::follow(s->parX, target.x, dt);
        s->parY = sslogin::follow(s->parY, target.y, dt);
        easing  = std::fabs(s->parX - target.x) > 0.05f || std::fabs(s->parY - target.y) > 0.05f;
        set(s->parT, sslogin::parallaxTransform({ sslogin::kParallaxScale, s->parX, s->parY }), "parT");
    }
    else
    {
        s->parX = s->parY = 0.f;
        set(s->parT, "none", "parT");
    }
    return easing;
}

// What follows from the state: chips, the Options rows, Show, the backdrop, the labels that change.
void derive(State* s)
{
    // (the Options fold's rows as if open: shut, the fold hides them, and they stay while it slides)
    const sslogin::Shown shown = sslogin::shown(!s->fields.accounts.empty(), true, s->fields.gridShown, s->fields.vrAvailable);
    s->chips       = shown.chips;
    s->gridShown   = shown.grid;
    s->vrShown     = shown.vr;
    s->regionShown = s->fields.regionAllowed && !s->starts.empty() && s->start == int(s->starts.size()) - 1;
    s->startsShown = !s->starts.empty(); // (the first-login panel has no start locations)
    // One button (L3): a saved account whose password is remembered shows no fields, unless its login failed or the
    // user asked for them; the grid's message shows with the account it is about.
    s->failedHere = sslogin::failedFor(s->error, s->failedName, s->name);
    s->one        = sslogin::oneButton(s->account >= 0 && !s->fields.accounts.empty(), s->password, s->failedHere, s->revealed);
    s->errShown   = !s->error.empty() && (s->failedHere || sslogin::blank(s->failedName));
    s->canShow     = sslogin::canShow(s->password);
    if (!s->canShow)
        s->passShown = false;
    s->showLabel    = s->passShown ? s->lHide : s->lShow;
    s->optionsLabel = s->optionsOpen ? s->lOptionsOpen : s->lOptions;
    // a stored password untouched: the field is empty (the filler stays in the panel), its placeholder says one is kept
    s->passHint = s->password.stored && !s->password.modified ? std::string("\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2") : s->lPassword;
    const sslogin::Choice choice = s->modern ? sslogin::Choice::Modern : sslogin::Choice::Classic;
    s->snap     = sslogin::backdrop(!s->fields.snapshot.empty()) == sslogin::Backdrop::Snapshot;
    const std::string snap = s->snap ? s->fields.snapshot : std::string("none");
    if (snap != s->snapshot && s->snap)
        s->snapShownAt = std::chrono::steady_clock::now();
    s->snapshot = snap.empty() ? std::string("none") : snap;
    s->moving   = sslogin::backdropRuns(choice, s->reduceMotion, s->focused);
    s->parallax = sslogin::parallaxOn(choice, s->snap, s->reduceMotion);
    const float strength = sslogin::flowStrength(s->snap);
    if (strength != s->flowStrength)
    {
        s->flowStrength = strength;
        for (int i = 0; i < sslogin::kFlowFields; ++i)
            *s->fd[i] = sslogin::flowDecorator(i, strength);
    }
    stepBackdrop(s, 0.f);
    s->dither   = s->fields.dither.empty() ? std::string("none") : "image(\"" + s->fields.dither + "\" repeat)";
    s->model.DirtyAllVariables();
    s->changed = true;
}

// The fields as the panel has them: the card's own edits start again from there.
void takeFields(State* s, const Card::Fields& f)
{
    s->fields = f;
    s->accounts.clear();
    for (const Card::Account& a : f.accounts)
    {
        ViewAccount v;
        v.label    = a.label;
        v.initials = sslogin::initials(a.label);
        v.pic      = sslogin::avatarDecorator(a.picture); // (none: the initials on the accent)
        v.hasPic   = v.pic != "none";
        s->accounts.push_back(v);
    }
    s->account  = f.account;
    s->name     = f.name;
    // the password the user typed stays while the panel still holds it; otherwise the panel's (a filler, or empty)
    s->password = sslogin::afterRefresh(s->password, f.storedPassword, f.keepTyped);
    if (!s->password.modified)
        s->pass.clear();
    s->remember = f.remember;
    s->grids    = f.grids;
    s->grid     = f.grid;
    s->starts   = f.starts;
    s->start    = f.start;
    s->region   = f.region;
    s->version  = f.version;
    s->chooser  = f.chooser && !s->chooserDone;
    if (!f.previewModern.empty())
        s->prevModern = f.previewModern;
    if (!f.previewClassic.empty())
        s->prevClassic = f.previewClassic;
    s->statusText  = f.status;
    s->statusShown = !f.status.empty();
    s->statusOk    = f.statusOk;
    s->hasMark = !f.mark.empty();
    s->markSrc = s->hasMark ? f.mark : std::string("none");
    // The saved choice, until the user picks one (a refresh, e.g. another account chosen, keeps the pick). The
    // chooser starts on Classic.
    if (!s->choiceTouched)
        s->modern = !s->chooser && sslogin::choiceFor(f.renderer) == sslogin::Choice::Modern;
    s->seenName = s->name;
    s->seenPass = s->pass;
    s->seenRegion = s->region;
    s->seenGrid   = s->grid;
    s->seenStart  = s->start;
    s->nameErr = s->passErr = false;
    derive(s);
}

// The panel's fields again, after the card changed them through the bridge. keepName: the user is typing the name
// (the panel may show a saved account's label in another case; the field keeps what was typed).
void refresh(State* s, bool keepName)
{
    if (!s->bridge.fields)
        return;
    Card::Fields f = s->bridge.fields();
    if (keepName)
        f.name = s->name;
    takeFields(s, f);
}

// A text field of the card has RmlUi's focus.
Rml::Element* focusedField(State* s)
{
    Rml::Element* f = s && s->context ? s->context->GetFocusElement() : nullptr;
    return f && f->GetTagName() == "input" ? f : nullptr;
}

// The user's edits since the last look, handed to the panel as they happen (what follows is derived again).
// L6: Add, by login address: the grid answers (its own name) or says why not, under the field.
void addGrid(State* s)
{
    if (!s || !sslogin::gridAddable(s->gridUri, s->gridBusy) || !s->bridge.addGrid)
        return;
    s->gridBusy   = true;
    s->gridCanAdd = false;
    s->gridErr    = false;
    s->gridMsg    = LLTrans::getString("GridManagerAdding");
    s->model.DirtyAllVariables();
    s->changed = true;
    const unsigned generation = SSNewUILoginCard::instance().generation();
    s->bridge.addGrid(s->gridUri, [generation](bool ok, const std::string& message)
    {
        State* st = gState;
        if (!st || SSNewUILoginCard::instance().generation() != generation)
            return; // (the card went meanwhile)
        st->gridBusy = false;
        st->gridErr  = !ok;
        st->gridMsg  = message;
        if (ok)
            st->gridUri.clear();
        st->seenUri = st->gridUri;
        SSNewUILoginCard::instance().openGrids(); // the list with it (selected)
    });
}

// Task 5: the first-run choice: the import switch and Continue follow the tile chosen (the window's own rules).
void deriveWelcome(State* s)
{
    const auto& tiles = s->welcomeData.tiles;
    const bool  valid = s->wChosen >= 0 && s->wChosen < int(tiles.size());
    const std::string id = valid ? tiles[size_t(s->wChosen)].id : std::string();
    s->wImportShown = sslogin::welcomeImport(id, valid && tiles[size_t(s->wChosen)].found, s->welcomeData.defaultsId);
    s->wImportText  = s->wImportShown ? tiles[size_t(s->wChosen)].importText : std::string();
    s->wGoOn        = sslogin::welcomeContinue(id);
    s->model.DirtyAllVariables();
    s->changed = true;
}

// The step answered: Continue (the chosen tile, the import switch), Skip (nothing applied), the step goes.
void answerWelcome(State* s, bool go)
{
    if (!s->welcome || (go && !s->wGoOn))
        return;
    Card::WelcomeStep step = std::move(s->welcomeData);
    const std::string id = s->wChosen >= 0 && s->wChosen < int(step.tiles.size()) ? step.tiles[size_t(s->wChosen)].id : std::string();
    const bool import = s->wImportShown && s->wImportOn;
    s->welcome     = false;
    s->welcomeData = Card::WelcomeStep();
    s->wTiles.clear();
    s->model.DirtyAllVariables();
    s->changed = true;
    if (go && step.answer)
        step.answer(id, import);
    else if (!go && step.skipped)
        step.skipped();
}

// Task 5: a certificate prompt answered with one of its choices (the button's name goes to the notification): the
// step goes. Only its own choices answer it; Enter and Escape are the safe one (sslogin::certKeyChoice).
void answerCert(State* s, int choice)
{
    if (!s->cert || choice < 0 || choice >= int(s->certData.size()))
        return;
    auto answer = std::move(s->certAnswer);
    const std::string button = s->certData[size_t(choice)].name;
    s->cert       = false;
    s->certAnswer = nullptr;
    s->certData.clear();
    s->certChoices.clear();
    s->model.DirtyAllVariables();
    s->changed = true;
    if (answer)
        answer(button);
}

// L5: the code answered (submitted, or Back): the step goes, the progress shows again.
void answerCode(State* s, bool submitted)
{
    if (!s->mfa)
        return;
    auto answer = std::move(s->mfaAnswer);
    const std::string code = s->mfaCode;
    s->mfa      = false;
    s->mfaAnswer = nullptr;
    s->model.DirtyAllVariables();
    s->changed = true;
    if (answer)
        answer(submitted, code, s->mfaTrustShown && s->mfaTrust);
}

void notice(State* s)
{
    // L6: the address typed: Add follows it
    if (s->gridStep && s->gridUri != s->seenUri)
    {
        s->seenUri    = s->gridUri;
        s->gridCanAdd = sslogin::gridAddable(s->gridUri, s->gridBusy);
        s->gridErr    = false;
        s->model.DirtyVariable("gridCanAdd");
        s->changed = true;
    }
    // L5: the code's digits only (a paste with spaces too), at most six; the sixth submits.
    if (s->mfa && s->mfaCode != s->seenCode)
    {
        const std::string digits = sslogin::codeDigits(s->mfaCode);
        s->mfaCode  = digits;
        s->seenCode = digits;
        s->mfaBoxes = sslogin::codeBoxes(digits);
        s->mfaFocus = sslogin::codeFocus(digits);
        s->mfaReady = sslogin::codeComplete(digits);
        s->mfaErr   = false;
        s->model.DirtyAllVariables();
        s->changed = true;
        if (sslogin::codeComplete(digits))
        {
            answerCode(s, true);
            return;
        }
    }
    const bool edited = s->name != s->seenName || s->pass != s->seenPass || s->grid != s->seenGrid || s->start != s->seenStart ||
                        s->region != s->seenRegion;
    // A failed login emptied the password the user typed: the panel's copy goes too (sslogin::afterFailure).
    if (std::exchange(s->clearPanelPass, false) && sslogin::sendTyped(s->password) && s->bridge.password)
        s->bridge.password(s->pass, true);
    // The password first: a name edited in the same breath sends it again below.
    if (s->pass != s->seenPass)
    {
        s->seenPass = s->pass;
        s->password = sslogin::typedInto(s->password, s->pass);
        s->passErr  = false;
        if (sslogin::sendTyped(s->password) && s->bridge.password)
            s->bridge.password(s->pass, true); // what the user typed (never the filler: it never enters the card)
    }
    if (s->name != s->seenName)
    {
        s->seenName = s->name;
        s->nameErr  = false;
        s->revealed = true; // typing in the fields keeps them, even when the name turns out to be a saved account's
        const sslogin::Password kept = sslogin::afterNameTyped(s->password);
        if (s->bridge.nameTyped)
            s->bridge.nameTyped(s->name); // the panel empties its password field (onUserNameTextEnty)
        s->password = kept;
        if (!kept.modified)
            s->pass.clear(); // the stored filler went with its account
        else if (sslogin::sendTyped(kept) && s->bridge.password)
            s->bridge.password(s->pass, true); // the typed password again, as typed, for the new name
        s->seenPass = s->pass;
        refresh(s, true); // the account the name is (its chip), its start locations
    }
    if (s->grid != s->seenGrid)
    {
        s->seenGrid = s->grid;
        if (s->bridge.grid)
            s->bridge.grid(s->grid);
        refresh(s, false); // that grid's accounts (a typed name and password carry over, as in the panel)
    }
    if (s->start != s->seenStart || s->region != s->seenRegion)
    {
        s->seenStart  = s->start;
        s->seenRegion = s->region;
        if (s->bridge.start)
            s->bridge.start(s->start, s->region);
    }
    if (edited)
        derive(s);
}

// A field asked to take focus (a failed login: the password; Change: the name), once its element is laid out.
void applyPendingFocus(State* s);

std::vector<ViewItem> viewRows(const std::vector<Card::MenuItem>& rows)
{
    std::vector<ViewItem> out;
    for (const Card::MenuItem& m : rows)
    {
        ViewItem v;
        v.label = m.label; v.keys = m.keys; v.sep = m.sep; v.head = m.head; v.enabled = m.enabled; v.on = m.checked; v.branch = m.branch;
        out.push_back(v);
    }
    return out;
}

void openMenu(State* s)
{
    s->menuRows = s->bridge.menu ? s->bridge.menu() : std::vector<Card::MenuItem>();
    s->menu     = viewRows(s->menuRows);
    s->fly.clear();
    s->flyOf    = -1;
    s->menuOpen = !s->menu.empty();
    s->chipMenu = false;
}

// The submenu of top row `i` (or none): beside it, its first row level with it, kept inside the window (the kit's menu
// metrics: a row $rowH, a line 1 dp with 4 dp above and below, the popover's 1 dp border and 6 dp padding).
void openFly(State* s, int i)
{
    const bool branch = i >= 0 && i < int(s->menuRows.size()) && s->menuRows[size_t(i)].branch;
    const int  was    = s->flyOf;
    s->flyOf          = branch ? i : -1;
    if (s->flyOf == was)
        return;
    s->fly.clear();
    if (branch)
    {
        constexpr float kMenuTop = 46.f, kInset = 7.f, kRow = float(sskit::kRowDp), kLine = 9.f, kHead = 24.f;
        float y = kMenuTop + kInset;
        for (int j = 0; j < i; ++j)
            y += s->menuRows[size_t(j)].sep ? kLine : kRow;
        float h = 2.f * kInset;
        for (const Card::MenuItem& m : s->menuRows[size_t(i)].sub)
            h += m.sep ? kLine : m.head ? kHead : kRow;
        const float ratio  = s->context ? s->context->GetDensityIndependentPixelRatio() : 1.f;
        const float screen = s->context ? float(s->context->GetDimensions().y) / (ratio > 0.f ? ratio : 1.f) : 720.f;
        const float top    = std::max(8.f, std::min(y - kInset, screen - 8.f - h));
        s->flyTop          = std::to_string(int(top)) + "dp";
        s->flyMax          = std::to_string(int(std::max(80.f, screen - 8.f - top))) + "dp";
        s->fly             = viewRows(s->menuRows[size_t(i)].sub);
    }
    s->model.DirtyAllVariables();
    s->changed = true;
}

void runMenuRow(State* s, const Card::MenuItem& m)
{
    if (m.sep || m.head || m.branch || !m.enabled || m.id < 0)
        return;
    s->menuOpen = false;
    s->flyOf    = -1;
    s->model.DirtyAllVariables();
    s->changed  = true;
    if (m.step == "grids" && !s->progress && !s->mfa)
    {
        SSNewUILoginCard::instance().openGrids(); // (the card's own grid step, not the classic window)
        return;
    }
    if (s->bridge.menuPick)
        s->bridge.menuPick(m.id); // the menu item's own handler
}
} // namespace

SSNewUILoginCard& SSNewUILoginCard::instance()
{
    static SSNewUILoginCard card;
    return card;
}

bool SSNewUILoginCard::running() const { return gState != nullptr; }

namespace
{
unsigned gGeneration = 0; // documents started this session
}

unsigned SSNewUILoginCard::generation() const { return gGeneration; }

bool SSNewUILoginCard::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    s->lTitle = tr("NewUILoginTitle");       s->lUsername = tr("NewUILoginUsername"); s->lPassword = tr("NewUILoginPassword");
    s->lShow = tr("NewUILoginShow");         s->lHide = tr("NewUILoginHide");         s->lCaps = tr("NewUILoginCaps");
    s->lNameErr = tr("NewUILoginNameErr");   s->lPassErr = tr("NewUILoginPassErr");   s->lRemember = tr("NewUILoginRemember");
    s->lGrid = tr("NewUILoginGrid");         s->lManageGrids = tr("NewUILoginManageGrids");
    s->lStartAt = tr("NewUILoginStartAt");   s->lRegion = tr("NewUILoginRegion");     s->lVr = tr("NewUILoginVr");
    s->lVrHint = tr("NewUILoginVrHint");     s->lLogIn = tr("NewUILoginLogIn");       s->lCreate = tr("NewUILoginCreate");
    s->lForgot = tr("NewUILoginForgot");     s->lModern = tr("NewUILoginModern");     s->lClassic = tr("NewUILoginClassic");
    s->lOptions = tr("NewUILoginOptions");   s->lOptionsOpen = tr("NewUILoginOptionsOpen");
    s->lAdd = tr("NewUILoginAdd");           s->lForget = tr("NewUILoginForget");     s->lMenu = tr("NewUILoginMenu");
    s->lQuit = tr("NewUILoginQuit");
    s->lContinue = tr("NewUILoginContinue"); s->lModernDesc = tr("NewUILoginModernDesc"); s->lClassicDesc = tr("NewUILoginClassicDesc");
    s->lChooseHint = tr("NewUILoginChooseHint");
    s->lAs = tr("NewUILoginAs");             s->lChange = tr("NewUILoginChange");     s->lCancel = tr("NewUILoginCancel");
    s->lCodeTitle = tr("NewUILoginCodeTitle"); s->lTrust = tr("NewUILoginTrust");     s->lBack = tr("NewUILoginBack");
    s->lGrids = tr("NewUILoginGrids");       s->lAddGrid = tr("NewUILoginAddGrid");   s->lAddHint = tr("NewUILoginAddGridHint");
    s->lAdd2 = tr("NewUILoginAddGridButton"); s->lRemove = tr("NewUILoginRemoveGrid");
    s->lCertInfo = tr("NewUILoginCertInfo"); s->lCertMore = tr("NewUILoginCertMore"); s->lCertLess = tr("NewUILoginCertLess");
    s->lCertServer = tr("NewUILoginCertServer");
    try
    {
        s->context = context;
        Rml::DataModelConstructor m = context->CreateDataModel("login");
        if (!m)
            throw std::bad_alloc();
        m.RegisterArray<std::vector<std::string>>();
        if (auto a = m.RegisterStruct<ViewAccount>())
        {
            a.RegisterMember("label", &ViewAccount::label);
            a.RegisterMember("initials", &ViewAccount::initials);
            a.RegisterMember("pic", &ViewAccount::pic);
            a.RegisterMember("hasPic", &ViewAccount::hasPic);
        }
        m.RegisterArray<std::vector<ViewAccount>>();
        if (auto st = m.RegisterStruct<ViewStep>())
        {
            st.RegisterMember("label", &ViewStep::label);
            st.RegisterMember("state", &ViewStep::state);
        }
        m.RegisterArray<std::vector<ViewStep>>();
        m.Bind("progress", &s->progress);
        m.Bind("steps", &s->steps);
        m.Bind("pText", &s->pText);
        m.Bind("pMotd", &s->pMotd);
        m.Bind("pIface", &s->pIface);
        m.Bind("pBar", &s->pBar);
        m.Bind("pCancel", &s->pCancel);
        m.Bind("pQuit", &s->pQuit);
        m.Bind("pName", &s->pName);
        m.Bind("pInitials", &s->pInitials);
        m.Bind("pPic", &s->pPic);
        m.Bind("pHasPic", &s->pHasPic);
        m.Bind("lCancel", &s->lCancel);
        if (auto g = m.RegisterStruct<ViewGrid>())
        {
            g.RegisterMember("name", &ViewGrid::name);
            g.RegisterMember("uri", &ViewGrid::uri);
            g.RegisterMember("on", &ViewGrid::on);
            g.RegisterMember("removable", &ViewGrid::removable);
        }
        m.RegisterArray<std::vector<ViewGrid>>();
        m.Bind("dim", &s->dim);
        m.Bind("statusShown", &s->statusShown);
        m.Bind("statusOk", &s->statusOk);
        m.Bind("statusText", &s->statusText);
        m.BindEventCallback("openStatus", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState && gState->bridge.openStatus) gState->bridge.openStatus(); });
        m.Bind("gridStep", &s->gridStep);
        m.Bind("gridBusy", &s->gridBusy);
        m.Bind("gridErr", &s->gridErr);
        m.Bind("gridCanAdd", &s->gridCanAdd);
        m.Bind("gridRows", &s->gridRows);
        m.Bind("gridUri", &s->gridUri);
        m.Bind("gridMsg", &s->gridMsg);
        m.Bind("lGrids", &s->lGrids);
        m.Bind("lAddGrid", &s->lAddGrid);
        m.Bind("lAddHint", &s->lAddHint);
        m.Bind("lAdd2", &s->lAdd2);
        m.Bind("lRemove", &s->lRemove);
        m.BindEventCallback("gridsBack", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { SSNewUILoginCard::instance().backFromStep(); });
        m.BindEventCallback("gridPick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                State* s = gState;
                                if (!s || a.empty()) return;
                                const int i = a[0].Get<int>();
                                if (i < 0 || i >= int(s->gridData.size()) || !s->bridge.pickGrid) return;
                                const std::string id = s->gridData[size_t(i)].id;
                                s->gridStep = false; // picking one returns to the login with it selected
                                s->model.DirtyAllVariables();
                                s->changed = true;
                                s->bridge.pickGrid(id);
                            });
        m.BindEventCallback("gridRemove", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& a)
                            {
                                State* s = gState;
                                ev.StopPropagation(); // (not also a pick)
                                if (!s || a.empty()) return;
                                const int i = a[0].Get<int>();
                                if (i < 0 || i >= int(s->gridData.size()) || !s->gridData[size_t(i)].removable || !s->bridge.removeGrid)
                                    return;
                                s->bridge.removeGrid(s->gridData[size_t(i)].id);
                                SSNewUILoginCard::instance().openGrids(); // (the list again)
                            });
        m.BindEventCallback("gridAdd", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { addGrid(gState); });
        if (auto r = m.RegisterStruct<ViewCertRow>())
        {
            r.RegisterMember("label", &ViewCertRow::label);
            r.RegisterMember("value", &ViewCertRow::value);
        }
        m.RegisterArray<std::vector<ViewCertRow>>();
        if (auto c = m.RegisterStruct<ViewChoice>())
        {
            c.RegisterMember("label", &ViewChoice::label);
            c.RegisterMember("safe", &ViewChoice::safe);
        }
        m.RegisterArray<std::vector<ViewChoice>>();
        m.Bind("cert", &s->cert);
        m.Bind("certMoreOpen", &s->certMoreOpen);
        m.Bind("cHead", &s->cHead);
        m.Bind("cReason", &s->cReason);
        m.Bind("cQuestion", &s->cQuestion);
        m.Bind("cHost", &s->cHost);
        m.Bind("cRows", &s->cRows);
        m.Bind("cMore", &s->cMore);
        m.Bind("certChoices", &s->certChoices);
        m.Bind("certKey", &s->certKey);
        m.Bind("certMoreLabel", &s->certMoreLabel);
        m.Bind("lCertInfo", &s->lCertInfo);
        m.Bind("lCertServer", &s->lCertServer);
        m.BindEventCallback("certPick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (gState && !a.empty()) answerCert(gState, a[0].Get<int>()); });
        m.BindEventCallback("certMore", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                State* s = gState;
                                if (!s) return;
                                s->certMoreOpen  = !s->certMoreOpen;
                                s->certMoreLabel = s->certMoreOpen ? s->lCertLess : s->lCertMore;
                                s->model.DirtyVariable("certMoreOpen");
                                s->model.DirtyVariable("certMoreLabel");
                                s->changed = true;
                            });
        if (auto w = m.RegisterStruct<ViewWelcome>())
        {
            w.RegisterMember("label", &ViewWelcome::label);
            w.RegisterMember("desc", &ViewWelcome::desc);
            w.RegisterMember("found", &ViewWelcome::found);
        }
        m.RegisterArray<std::vector<ViewWelcome>>();
        m.Bind("welcome", &s->welcome);
        m.Bind("wTiles", &s->wTiles);
        m.Bind("wChosen", &s->wChosen);
        m.Bind("wImportShown", &s->wImportShown);
        m.Bind("wImportOn", &s->wImportOn);
        m.Bind("wImportText", &s->wImportText);
        m.Bind("wGoOn", &s->wGoOn);
        m.Bind("lWTitle", &s->lWTitle);
        m.Bind("lWFound", &s->lWFound);
        m.Bind("lWImport", &s->lWImport);
        m.Bind("lWHelp", &s->lWHelp);
        m.Bind("lWSkip", &s->lWSkip);
        m.Bind("lWGo", &s->lWGo);
        m.Bind("panesH", &s->panesH);
        m.BindEventCallback("wPick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                State* s = gState;
                                if (!s || a.empty()) return;
                                const int i = a[0].Get<int>();
                                if (i < 0 || i >= int(s->welcomeData.tiles.size())) return;
                                s->wChosen = i;
                                deriveWelcome(s);
                            });
        m.BindEventCallback("wImport", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState) return;
                                gState->wImportOn = !gState->wImportOn;
                                gState->model.DirtyVariable("wImportOn");
                                gState->changed = true;
                            });
        m.BindEventCallback("wGo", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState) answerWelcome(gState, true); });
        m.BindEventCallback("wSkip", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState) answerWelcome(gState, false); });
        m.BindEventCallback("wHelp", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState && gState->welcomeData.openHelp) gState->welcomeData.openHelp(); });
        m.Bind("terms", &s->terms);
        m.Bind("tCritical", &s->tCritical);
        m.Bind("tPage", &s->tPage);
        m.Bind("tClose", &s->tClose);
        m.Bind("tAgreeShown", &s->tAgreeShown);
        m.Bind("tAgreeOn", &s->tAgreeOn);
        m.Bind("tChecked", &s->tChecked);
        m.Bind("tCancelShown", &s->tCancelShown);
        m.Bind("tGoOn", &s->tGoOn);
        m.Bind("tTitle", &s->tTitle);
        m.Bind("tHeading", &s->tHeading);
        m.Bind("tMessage", &s->tMessage);
        m.Bind("tAgree", &s->tAgree);
        m.Bind("tCancel", &s->tCancel);
        m.Bind("tGo", &s->tGo);
        m.Bind("tHover", &s->tHover);
        m.Bind("tFocus", &s->tFocus);
        m.Bind("mfa", &s->mfa);
        m.Bind("mfaErr", &s->mfaErr);
        m.Bind("mfaTrustShown", &s->mfaTrustShown);
        m.Bind("mfaTrust", &s->mfaTrust);
        m.Bind("mfaReady", &s->mfaReady);
        m.Bind("mfaCode", &s->mfaCode);
        m.Bind("mfaMsg", &s->mfaMsg);
        m.Bind("mfaBoxes", &s->mfaBoxes);
        m.Bind("mfaFocus", &s->mfaFocus);
        m.Bind("lCodeTitle", &s->lCodeTitle);
        m.Bind("lTrust", &s->lTrust);
        m.Bind("lBack", &s->lBack);
        m.BindEventCallback("codeBack", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState) answerCode(gState, false); });
        m.BindEventCallback("codeGo", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState && gState->mfaReady) answerCode(gState, true); });
        m.BindEventCallback("codeTrust", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState) return;
                                gState->mfaTrust = !gState->mfaTrust;
                                gState->model.DirtyVariable("mfaTrust");
                                gState->changed = true;
                            });
        m.BindEventCallback("cancel", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState && gState->progress && gState->bridge.cancel) gState->bridge.cancel(); });
        if (auto i = m.RegisterStruct<ViewItem>())
        {
            i.RegisterMember("label", &ViewItem::label);
            i.RegisterMember("keys", &ViewItem::keys);
            i.RegisterMember("sep", &ViewItem::sep);
            i.RegisterMember("head", &ViewItem::head);
            i.RegisterMember("enabled", &ViewItem::enabled);
            i.RegisterMember("on", &ViewItem::on);
            i.RegisterMember("branch", &ViewItem::branch);
        }
        m.RegisterArray<std::vector<ViewItem>>();
        m.Bind("chips", &s->chips);
        m.Bind("nameErr", &s->nameErr);
        m.Bind("passErr", &s->passErr);
        m.Bind("passShown", &s->passShown);
        m.Bind("caps", &s->caps);
        m.Bind("canShow", &s->canShow);
        m.Bind("remember", &s->remember);
        m.Bind("optionsOpen", &s->optionsOpen);
        m.Bind("gridShown", &s->gridShown);
        m.Bind("regionShown", &s->regionShown);
        m.Bind("vrShown", &s->vrShown);
        m.Bind("startsShown", &s->startsShown);
        m.Bind("modern", &s->modern);
        m.Bind("menuOpen", &s->menuOpen);
        m.Bind("chipMenu", &s->chipMenu);
        m.Bind("snap", &s->snap);
        m.Bind("flL", &s->flL);
        m.Bind("flT", &s->flT);
        m.Bind("flW", &s->flW);
        m.Bind("flH", &s->flH);
        m.Bind("camT", &s->camT);
        m.Bind("parT", &s->parT);
        m.Bind("fd0", &s->fd0);
        m.Bind("fd1", &s->fd1);
        m.Bind("fd2", &s->fd2);
        m.Bind("fd3", &s->fd3);
        m.Bind("fd4", &s->fd4);
        m.Bind("ft0", &s->ft0);
        m.Bind("ft1", &s->ft1);
        m.Bind("ft2", &s->ft2);
        m.Bind("ft3", &s->ft3);
        m.Bind("ft4", &s->ft4);
        m.Bind("fo0", &s->fo0);
        m.Bind("fo1", &s->fo1);
        m.Bind("fo2", &s->fo2);
        m.Bind("fo3", &s->fo3);
        m.Bind("fo4", &s->fo4);
        m.Bind("foldOne", &s->foldOne);
        m.Bind("foldFields", &s->foldFields);
        m.Bind("foldOpts", &s->foldOpts);
        m.Bind("foldReady", &s->foldReady);
        m.Bind("dither", &s->dither);
        m.Bind("chooser", &s->chooser);
        m.Bind("prevModern", &s->prevModern);
        m.Bind("prevClassic", &s->prevClassic);
        m.Bind("lContinue", &s->lContinue);
        m.Bind("lModernDesc", &s->lModernDesc);
        m.Bind("lClassicDesc", &s->lClassicDesc);
        m.Bind("lChooseHint", &s->lChooseHint);
        m.Bind("lAs", &s->lAs);
        m.Bind("lChange", &s->lChange);
        m.Bind("one", &s->one);
        m.Bind("errShown", &s->errShown);
        m.Bind("hasMark", &s->hasMark);
        m.Bind("markSrc", &s->markSrc);
        m.Bind("nameFocused", &s->nameFocused);
        m.Bind("passFocused", &s->passFocused);
        m.Bind("name", &s->name);
        m.Bind("pass", &s->pass);
        m.Bind("region", &s->region);
        m.Bind("error", &s->error);
        m.Bind("version", &s->version);
        m.Bind("snapshot", &s->snapshot);
        m.Bind("reveal", &s->reveal);
        m.Bind("chipMenuX", &s->chipMenuX);
        m.Bind("chipMenuY", &s->chipMenuY);
        m.Bind("showLabel", &s->showLabel);
        m.Bind("optionsLabel", &s->optionsLabel);
        m.Bind("lTitle", &s->lTitle);
        m.Bind("lUsername", &s->lUsername);
        m.Bind("lPassword", &s->lPassword);
        m.Bind("lCaps", &s->lCaps);
        m.Bind("lNameErr", &s->lNameErr);
        m.Bind("lPassErr", &s->lPassErr);
        m.Bind("lRemember", &s->lRemember);
        m.Bind("lGrid", &s->lGrid);
        m.Bind("lManageGrids", &s->lManageGrids);
        m.Bind("lStartAt", &s->lStartAt);
        m.Bind("lRegion", &s->lRegion);
        m.Bind("lVr", &s->lVr);
        m.Bind("lVrHint", &s->lVrHint);
        m.Bind("lLogIn", &s->lLogIn);
        m.Bind("lCreate", &s->lCreate);
        m.Bind("lForgot", &s->lForgot);
        m.Bind("lModern", &s->lModern);
        m.Bind("lClassic", &s->lClassic);
        m.Bind("lAdd", &s->lAdd);
        m.Bind("lForget", &s->lForget);
        m.Bind("lMenu", &s->lMenu);
        m.Bind("lQuit", &s->lQuit);
        m.Bind("passHint", &s->passHint);
        m.Bind("accounts", &s->accounts);
        m.Bind("account", &s->account);
        m.Bind("grids", &s->grids);
        m.Bind("grid", &s->grid);
        m.Bind("starts", &s->starts);
        m.Bind("start", &s->start);
        m.Bind("menu", &s->menu);
        m.Bind("fly", &s->fly);
        m.Bind("flyOf", &s->flyOf);
        m.Bind("flyTop", &s->flyTop);
        m.Bind("flyMax", &s->flyMax);

        m.BindEventCallback("pickAccount", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (!gState || a.empty()) return;
                                const int i = a[0].Get<int>();
                                gState->account  = i;
                                gState->revealed = false; // (each saved account is one button again)
                                if (gState->bridge.accountChosen)
                                    gState->bridge.accountChosen(i); // the panel's own selection (onUserListCommit)
                                refresh(gState, false);              // its name, its filler or none, its last screen
                                if (i < 0)
                                {
                                    gState->name.clear();
                                    gState->pass.clear();
                                    gState->password = sslogin::Password{};
                                    gState->fields.snapshot.clear();
                                }
                                derive(gState);
                            });
        m.BindEventCallback("accountDown", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& a)
                            {
                                if (!gState || a.empty() || ev.GetParameter<int>("button", 0) != 1) return;
                                gState->chipFor   = a[0].Get<int>();
                                gState->chipMenu  = true;
                                gState->menuOpen  = false;
                                const float dp    = gState->context ? gState->context->GetDensityIndependentPixelRatio() : 1.f;
                                gState->chipMenuX = std::to_string(int(ev.GetParameter<float>("mouse_x", 0.f) / (dp > 0.f ? dp : 1.f))) + "dp";
                                gState->chipMenuY = std::to_string(int(ev.GetParameter<float>("mouse_y", 0.f) / (dp > 0.f ? dp : 1.f))) + "dp";
                                gState->model.DirtyAllVariables();
                                gState->changed = true;
                            });
        m.BindEventCallback("forgetAccount", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState) return;
                                gState->chipMenu = false;
                                if (gState->chipFor >= 0 && gState->bridge.forget)
                                    gState->bridge.forget(gState->chipFor); // the existing path, its confirmation included
                                gState->model.DirtyAllVariables();
                                gState->changed = true;
                            });
        m.BindEventCallback("key", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList&)
                            {
                                const int key = ev.GetParameter<int>("key_identifier", 0);
                                if (key == Rml::Input::KI_RETURN || key == Rml::Input::KI_NUMPADENTER)
                                    SSNewUILoginCard::instance().submit();
                            });
        m.BindEventCallback("passFocus", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (!gState || a.empty()) return;
                                gState->passFocused = a[0].Get<bool>();
                                gState->model.DirtyVariable("passFocused");
                                gState->changed = true;
                            });
        m.BindEventCallback("nameFocus", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (!gState || a.empty()) return;
                                gState->nameFocused = a[0].Get<bool>();
                                gState->model.DirtyVariable("nameFocused");
                                gState->changed = true;
                            });
        m.BindEventCallback("reveal", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState) return;
                                gState->revealed     = true; // the fields, for this account (another chip: one button again)
                                gState->pendingFocus = 1;    // the name: Change is about the account
                                derive(gState);
                            });
        m.BindEventCallback("toggleShow", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState) return;
                                gState->passShown = !gState->passShown && sslogin::canShow(gState->password);
                                derive(gState);
                            });
        m.BindEventCallback("toggleRemember", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState) return;
                                const bool want = !gState->remember;
                                const sslogin::Remember r = sslogin::rememberAfter(want, gState->fields.listedAccount,
                                                                                   gState->fields.firstLoginThisInstall);
                                gState->remember = r != sslogin::Remember::Off;
                                if (gState->bridge.remember)
                                    gState->bridge.remember(want); // a refusal shows the panel's own notice
                                derive(gState);
                            });
        m.BindEventCallback("gridChanged", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState) { notice(gState); derive(gState); } });
        m.BindEventCallback("startChanged", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState) { notice(gState); derive(gState); } });
        m.BindEventCallback("startVr", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState && gState->bridge.vr) gState->bridge.vr(); }); // the classic button's relaunch
        m.BindEventCallback("toggleOptions", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState) return;
                                gState->optionsOpen = !gState->optionsOpen;
                                derive(gState);
                            });
        m.BindEventCallback("choose", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (!gState || a.empty()) return;
                                gState->modern = a[0].Get<int>() == 0; // the backdrop follows at once
                                gState->choiceTouched = true;
                                derive(gState);
                            });
        m.BindEventCallback("chooserDone", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { SSNewUILoginCard::instance().answerChooser(false); });
        m.BindEventCallback("submit", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { SSNewUILoginCard::instance().submit(); });
        m.BindEventCallback("manageGrids", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { SSNewUILoginCard::instance().openGrids(); }); // L6: the card's own grid step
        m.BindEventCallback("createAccount", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState && gState->bridge.createAccount) gState->bridge.createAccount(); });
        m.BindEventCallback("forgot", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState && gState->bridge.forgotPassword) gState->bridge.forgotPassword(); });
        m.BindEventCallback("quit", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            { if (gState && gState->bridge.quit) gState->bridge.quit(); });
        m.BindEventCallback("toggleMenu", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState) return;
                                if (gState->menuOpen)
                                    gState->menuOpen = false;
                                else
                                    openMenu(gState);
                                gState->model.DirtyAllVariables();
                                gState->changed = true;
                            });
        m.BindEventCallback("closeMenus", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState) return;
                                gState->menuOpen = gState->chipMenu = false;
                                gState->model.DirtyAllVariables();
                                gState->changed = true;
                            });
        m.BindEventCallback("menuHover", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (gState && !a.empty())
                                    openFly(gState, a[0].Get<int>()); // a submenu's row opens it; another row closes it
                            });
        m.BindEventCallback("menuPick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (!gState || a.empty()) return;
                                const int i = a[0].Get<int>();
                                if (i < 0 || i >= int(gState->menuRows.size())) return;
                                if (gState->menuRows[size_t(i)].branch)
                                    openFly(gState, i);
                                else
                                    runMenuRow(gState, gState->menuRows[size_t(i)]);
                            });
        m.BindEventCallback("flyPick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (!gState || a.empty() || gState->flyOf < 0) return;
                                const auto& sub = gState->menuRows[size_t(gState->flyOf)].sub;
                                const int   i   = a[0].Get<int>();
                                if (i >= 0 && i < int(sub.size()))
                                    runMenuRow(gState, sub[size_t(i)]);
                            });
        s->model = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        delete s;
        return false;
    }
    gState = s;
    derive(s);
    ssnewui::registerNativeImageDecorators(); // llavatar(): the chips' round pictures (idempotent per session)
    s->doc = load(SSNewUILoginDocs::kLoginRml, "newui-login.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    s->doc->Show();
    ++gGeneration;
    return true;
}

bool SSNewUILoginCard::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    Rml::ElementDocument* fresh = load(SSNewUILoginDocs::kLoginRml, "newui-login.rml");
    if (!fresh)
        return false;
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    s->doc->Show();
    s->model.DirtyAllVariables();
    return true;
}

void SSNewUILoginCard::stop()
{
    State* s = gState;
    if (!s)
        return;
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("login");
    delete s;
    gState = nullptr;
}

void SSNewUILoginCard::release() noexcept
{
    delete gState; // (its document and model went with the session, or stay inert in a poisoned one)
    gState = nullptr;
}

void SSNewUILoginCard::setBridge(const Bridge& bridge)
{
    if (gState)
        gState->bridge = bridge;
}

void SSNewUILoginCard::setFields(const Fields& fields)
{
    if (gState)
        takeFields(gState, fields);
}

void SSNewUILoginCard::setError(const std::string& text)
{
    State* s = gState;
    if (!s)
        return;
    if (text != s->error)
    {
        // A new message: it is about the account shown now. Its fields come back with the password empty and focused
        // (sslogin::afterFailure: a typed one goes, from the panel too; a stored hash stays the panel's).
        s->failedName = text.empty() ? std::string() : s->name;
        if (!text.empty())
        {
            s->password       = sslogin::afterFailure(s->password);
            s->clearPanelPass = s->password.modified;
            s->pass           = s->password.text;
            s->seenPass       = s->pass;
            s->passShown      = false;
            s->pendingFocus   = 2;
        }
    }
    s->error = text;
    derive(s);
}

namespace
{
// The launch as the bridge last computed it (sslogin::launch), for the view's splash: kept without a document too (the
// splash shows before the card has started).
sslogin::Launch gLaunch;
float           gBase[4] = { 0.f, 0.f, 0.f, 1.f };
bool            gLight   = false;
} // namespace

void SSNewUILoginCard::setLaunch(const sslogin::Launch& launch, const float base[4], bool lightTheme)
{
    gLaunch = launch;
    std::copy(base, base + 4, gBase);
    gLight = lightTheme;
    State* s = gState;
    if (!s)
        return;
    char text[16];
    std::snprintf(text, sizeof(text), "%.3f", double(sslogin::clamp01(launch.card)));
    if (s->reveal != text)
    {
        s->reveal = text;
        s->model.DirtyVariable("reveal");
        s->changed = true; // laid out again: the fade runs frame by frame
    }
}

namespace
{
// A field inside a shut fold (the fields under one button, a closed Options): laid out, but not for the keys.
bool inShutFold(Rml::Element* e)
{
    for (; e; e = e->GetParentNode())
        if (e->IsClassSet("fold") && e->IsClassSet("shut"))
            return true;
    return false;
}

// Each fold's content measured as laid out (in dp), its max-height bound open or shut (sslogin::foldMax).
// The card's height across a pane change: #panes at its content's height (auto) is measured every frame; on a change
// it is held at the old height, the new pane is measured once laid out, and the transition runs to it (RmlUi cannot
// transition height: auto). True while it moves.
bool measurePanes(State* s, std::chrono::steady_clock::time_point now)
{
    if (!s->doc || !s->context)
        return false;
    const float ratio = std::max(0.01f, s->context->GetDensityIndependentPixelRatio());
    Rml::Element* panes = s->doc->GetElementById("panes");
    if (!panes)
        return false;
    const float since = s->paneChanging ? std::chrono::duration<float>(now - s->paneChangedAt).count() : -1.f;
    if (s->paneChanging && s->paneToDp <= 0.f && since > 0.f)
        for (int i = 0; i < panes->GetNumChildren(); ++i)
            if (Rml::Element* c = panes->GetChild(i); c && c->IsVisible())
            {
                s->paneToDp = c->GetOffsetHeight() / ratio; // (the new pane, laid out inside the held height)
                break;
            }
    const std::string h = sslogin::paneHeight(since, s->paneFromDp, s->paneToDp);
    if (h == "auto")
    {
        s->paneChanging = false;
        s->panesDp      = panes->GetOffsetHeight() / ratio;
    }
    if (h != s->panesH)
    {
        s->panesH = h;
        s->model.DirtyVariable("panesH");
        s->changed = true;
    }
    return s->paneChanging && sslogin::paneMoving(since);
}

void measureFolds(State* s)
{
    if (!s->doc || !s->context)
        return;
    const float ratio = std::max(0.01f, s->context->GetDensityIndependentPixelRatio());
    auto        height = [&](const char* id)
    {
        Rml::Element* e = s->doc->GetElementById(id);
        return e ? e->GetOffsetHeight() / ratio : 0.f;
    };
    const std::string one = sslogin::foldMax(s->one, height("fold1in")), fields = sslogin::foldMax(!s->one, height("fold2in")),
                      opts = sslogin::foldMax(s->optionsOpen, height("fold3in"));
    if (one == s->foldOne && fields == s->foldFields && opts == s->foldOpts)
    {
        if (!s->foldReady && s->doc->GetElementById("fold2in"))
        {
            s->foldReady = true; // laid out at its heights: changes slide from now on
            s->model.DirtyVariable("foldReady");
            s->changed = true;
        }
        return;
    }
    s->foldOne    = one;
    s->foldFields = fields;
    s->foldOpts   = opts;
    s->foldMovedAt = std::chrono::steady_clock::now();
    s->model.DirtyVariable("foldOne");
    s->model.DirtyVariable("foldFields");
    s->model.DirtyVariable("foldOpts");
    s->changed = true;
}
} // namespace

void SSNewUILoginCard::askCode(const CodePrompt& p)
{
    State* s = gState;
    if (!s)
        return;
    s->mfa           = true;
    s->mfaAnswer     = p.answer;
    s->mfaMsg        = p.message;
    s->mfaErr        = p.again;
    s->mfaTrustShown = p.trustOffered;
    s->mfaCode.clear();
    s->seenCode.clear();
    s->mfaBoxes      = sslogin::codeBoxes(std::string());
    s->mfaFocus      = 0;
    s->mfaReady      = false;
    s->menuOpen = s->chipMenu = false;
    s->pendingFocus  = 3; // the code's input, once laid out
    s->model.DirtyAllVariables();
    s->changed = true;
}

void SSNewUILoginCard::askCert(const CertPrompt& p)
{
    State* s = gState;
    if (!s)
        return;
    s->cert       = true;
    s->certAnswer = p.answer;
    s->certData   = p.choices;
    s->certKey    = sslogin::certKeyChoice(p.choices);
    s->certEsc    = s->certKey; // (a certificate: Enter and Escape both answer the safe one)
    s->certChoices.clear();
    for (const sslogin::CertChoice& c : p.choices)
        s->certChoices.push_back({ c.label, c.safe });
    s->cHead     = p.headline;
    s->cReason   = p.reason;
    s->cQuestion = p.question;
    s->cHost     = p.host;
    s->cRows.clear();
    s->cMore.clear();
    for (const auto& r : p.rows)
        s->cRows.push_back({ r.first, r.second });
    for (const auto& r : p.more)
        s->cMore.push_back({ r.first, r.second });
    s->certMoreOpen  = false;
    s->certMoreLabel = s->lCertMore;
    s->menuOpen = s->chipMenu = false;
    s->gridStep     = false;
    s->pendingFocus = 0;
    if (Rml::Element* f = focusedField(s))
        f->Blur(); // (no field types under the step: its keys are Enter and Escape)
    s->model.DirtyAllVariables();
    s->changed = true;
}

void SSNewUILoginCard::setTerms(const Terms& t)
{
    State* s = gState;
    if (!s)
        return;
    const Terms& o = s->termsNow;
    if (t.shown == o.shown && t.critical == o.critical && t.page == o.page && t.close == o.close && t.agreeShown == o.agreeShown &&
        t.agreeOn == o.agreeOn && t.checked == o.checked && t.cancelShown == o.cancelShown && t.goOn == o.goOn && t.title == o.title &&
        t.heading == o.heading && t.message == o.message && t.agree == o.agree && t.cancel == o.cancel && t.go == o.go &&
        t.hover == o.hover && t.focus == o.focus)
        return;
    s->termsNow     = t;
    s->terms        = t.shown;
    s->tCritical    = t.critical;
    s->tPage        = t.page;
    s->tClose       = t.close;
    s->tAgreeShown  = t.agreeShown;
    s->tAgreeOn     = t.agreeOn;
    s->tChecked     = t.checked;
    s->tCancelShown = t.cancelShown;
    s->tGoOn        = t.goOn;
    s->tTitle       = t.title;
    s->tHeading     = t.heading;
    s->tMessage     = t.message;
    s->tAgree       = t.agree;
    s->tCancel      = t.cancel;
    s->tGo          = t.go;
    s->tHover       = t.hover;
    s->tFocus       = t.focus;
    if (t.shown)
        s->menuOpen = s->chipMenu = false;
    s->model.DirtyAllVariables();
    s->changed = true;
}

bool SSNewUILoginCard::termsRects(TermsRects& out) const
{
    State* s = gState;
    if (!s || !s->doc || !s->context || !s->terms)
        return false;
    const float d = s->context->GetDensityIndependentPixelRatio() > 0.f ? s->context->GetDensityIndependentPixelRatio() : 1.f;
    auto rectOf = [&](const char* id, float r[4]) -> bool
    {
        Rml::Element* e = s->doc->GetElementById(id);
        if (!e || !e->IsVisible())
            return false;
        r[0] = e->GetAbsoluteLeft() / d;
        r[1] = e->GetAbsoluteTop() / d;
        r[2] = e->GetOffsetWidth() / d;
        r[3] = e->GetOffsetHeight() / d;
        return r[2] >= 1.f && r[3] >= 1.f;
    };
    if (!rectOf("twin", out.win) || !rectOf("tgo", out.go))
        return false; // (not laid out yet)
    out.hasPage   = s->tPage && rectOf("tpagein", out.page);
    out.hasAgree  = s->tAgreeShown && rectOf("tchk", out.agree);
    out.hasCancel = s->tCancelShown && rectOf("tcancel", out.cancel);
    out.hasClose  = s->tClose && rectOf("tclose", out.close);
    return true;
}

void SSNewUILoginCard::scrollTerms(int clicks)
{
    State* s = gState;
    if (!s || !s->doc || !s->tCritical)
        return;
    if (Rml::Element* e = s->doc->GetElementById("tmsg"))
    {
        const float d = s->context && s->context->GetDensityIndependentPixelRatio() > 0.f ? s->context->GetDensityIndependentPixelRatio() : 1.f;
        e->SetScrollTop(e->GetScrollTop() + float(clicks) * 3.f * 19.f * d); // three lines a click
        s->changed = true;
    }
}

void SSNewUILoginCard::askWelcome(const WelcomeStep& step)
{
    State* s = gState;
    if (!s)
        return;
    s->welcome     = true;
    s->welcomeData = step;
    s->wTiles.clear();
    for (const WelcomeStep::Tile& t : step.tiles)
        s->wTiles.push_back({ t.label, t.desc, t.found });
    s->wChosen   = step.chosen;
    s->wImportOn = true; // (the window's import_check starts ticked)
    s->lWTitle = step.title;  s->lWFound = step.foundTag; s->lWImport = step.importLabel;
    s->lWHelp  = step.help;   s->lWSkip  = step.skip;     s->lWGo     = step.go;
    s->menuOpen = s->chipMenu = false;
    s->pendingFocus = 0;
    if (Rml::Element* f = focusedField(s))
        f->Blur(); // (its keys are Enter: Continue, and Escape: Skip)
    deriveWelcome(s);
}

bool SSNewUILoginCard::welcomeShown() const
{
    return gState && gState->welcome;
}

bool SSNewUILoginCard::certShown() const
{
    return gState && gState->cert;
}

void SSNewUILoginCard::setDim(bool dim)
{
    State* s = gState;
    if (!s || s->dim == dim)
        return;
    s->dim   = dim;
    s->dimAt = std::chrono::steady_clock::now();
    s->model.DirtyVariable("dim");
    s->changed = true;
}

void SSNewUILoginCard::openGrids()
{
    State* s = gState;
    if (!s || s->progress || s->mfa)
        return;
    s->gridData = s->bridge.gridRows ? s->bridge.gridRows() : std::vector<GridRow>();
    s->gridRows.clear();
    for (const GridRow& g : s->gridData)
        s->gridRows.push_back({ g.name, g.uri, g.current, g.removable });
    if (!s->gridStep)
    {
        s->gridMsg.clear();
        s->gridErr = false;
    }
    s->gridStep  = true;
    s->menuOpen = s->chipMenu = false;
    s->gridCanAdd = sslogin::gridAddable(s->gridUri, s->gridBusy);
    s->model.DirtyAllVariables();
    s->changed = true;
}

bool SSNewUILoginCard::codeShown() const
{
    return gState && gState->mfa;
}

bool SSNewUILoginCard::backFromStep()
{
    if (gState && gState->cert)
    {
        answerCert(gState, gState->certEsc); // Escape: a certificate's safe choice (never trust), the quit question's stay
        return true;
    }
    if (gState && gState->welcome && !gState->gridStep)
    {
        answerWelcome(gState, false); // Escape: Skip
        return true;
    }
    if (gState && gState->gridStep)
    {
        gState->gridStep = false;
        gState->model.DirtyAllVariables();
        gState->changed = true;
        return true;
    }
    if (!gState || !gState->mfa)
        return false;
    answerCode(gState, false);
    return true;
}

void SSNewUILoginCard::setProgress(const Progress& p)
{
    State* s = gState;
    if (!s)
        return;
    std::vector<ViewStep> steps;
    for (const auto& st : p.steps)
        steps.push_back({ st.first, st.second });
    char bar[16];
    std::snprintf(bar, sizeof(bar), "%.1f%%", double(std::clamp(p.percent, 0.f, 100.f)));
    // the account it logs in as: the chosen chip's picture, or the initials
    std::string pic = "none";
    if (s->account >= 0 && s->account < int(s->accounts.size()))
        pic = s->accounts[size_t(s->account)].pic;
    const bool same = p.shown == s->progress && p.text == s->pText && p.motd == s->pMotd && p.iface == s->pIface && bar == s->pBar &&
                      p.cancel == s->pCancel && p.quits == s->pQuit && pic == s->pPic && s->pName == s->name && steps.size() == s->steps.size() &&
                      std::equal(steps.begin(), steps.end(), s->steps.begin(),
                                 [](const ViewStep& a, const ViewStep& b) { return a.label == b.label && a.state == b.state; });
    if (same)
        return;
    if (p.shown && !s->progress)
    {
        s->progressAt = std::chrono::steady_clock::now();
        s->menuOpen = s->chipMenu = false;
    }
    s->progress  = p.shown;
    s->steps     = std::move(steps);
    s->pText     = p.text;
    s->pMotd     = p.motd;
    s->pIface    = p.iface;
    s->pBar      = bar;
    s->pCancel   = p.cancel;
    s->pQuit     = p.quits;
    s->pName     = s->name;
    s->pInitials = sslogin::initials(s->name);
    s->pPic      = pic;
    s->pHasPic   = pic != "none";
    s->model.DirtyAllVariables();
    s->changed = true;
}

bool SSNewUILoginCard::sync(bool capsLock, bool reduceMotion, bool windowFocused)
{
    State* s = gState;
    if (!s)
        return false;
    measureFolds(s);
    const bool caps = sslogin::capsWarning(s->passFocused, capsLock);
    if (caps != s->caps || reduceMotion != s->reduceMotion || windowFocused != s->focused || s->canShow != sslogin::canShow(s->password))
    {
        s->caps         = caps;
        s->reduceMotion = reduceMotion;
        s->focused      = windowFocused;
        derive(s);
    }
    const bool changed = s->changed;
    s->changed = false;
    // The backdrop's motion steps here (transforms); the last screen's fade-in and a focused field's caret run in the
    // context's Update: laid out every frame meanwhile.
    const auto now    = std::chrono::steady_clock::now();
    const float bdDt  = s->bdTick == std::chrono::steady_clock::time_point{} ? 0.f : std::chrono::duration<float>(now - s->bdTick).count();
    s->bdTick         = now;
    const bool easing = stepBackdrop(s, bdDt);
    const bool snapIn = now - s->snapShownAt < std::chrono::milliseconds(600);
    const bool folds  = sslogin::foldMoving(std::chrono::duration<float>(now - s->foldMovedAt).count());
    // the pane showing (code, grids, progress, chooser, fields): a change fades the new one in (its animation)
    const int pane = s->cert ? 6 : s->mfa ? 1 : s->gridStep ? 2 : s->progress ? 3 : s->welcome ? 7 : s->chooser ? 4 : 5;
    if (pane != s->paneShown)
    {
        const bool first = s->paneShown == 0;
        s->paneShown  = pane;
        s->progressAt = now;
        // the card's height: held at the old pane's, then to the new one's as soon as it is measured (sslogin::paneHeight)
        s->paneChanging  = !first && !s->reduceMotion; // (reduce motion: the new height at once)
        s->paneChangedAt = now;
        s->paneFromDp    = s->panesDp;
        s->paneToDp      = 0.f;
    }
    const bool panesMove = measurePanes(s, now);
    const bool paneIn = now - s->progressAt < std::chrono::milliseconds(400) || now - s->dimAt < std::chrono::milliseconds(300);
    return changed || s->moving || easing || snapIn || folds || paneIn || panesMove || s->progress || focusedField(s) != nullptr;
}

void SSNewUILoginCard::poll()
{
    if (!gState)
        return;
    notice(gState);
    applyPendingFocus(gState);
}

bool SSNewUILoginCard::closeMenus()
{
    State* s = gState;
    if (!s || (!s->menuOpen && !s->chipMenu))
        return false;
    s->menuOpen = s->chipMenu = false;
    s->model.DirtyAllVariables();
    s->changed = true;
    return true;
}

bool SSNewUILoginCard::chooserShown() const
{
    return gState && gState->chooser;
}

void SSNewUILoginCard::answerChooser(bool escaped)
{
    State* s = gState;
    if (!s || !s->chooser)
        return;
    const sslogin::Choice choice = sslogin::chooserAnswer(s->modern ? sslogin::Choice::Modern : sslogin::Choice::Classic, escaped);
    s->modern        = choice == sslogin::Choice::Modern;
    s->choiceTouched = true;
    s->chooser       = false;
    s->chooserDone   = true;
    if (s->bridge.chose)
        s->bridge.chose(sslogin::rendererFor(choice, s->fields.renderer)); // saved now: the chooser never comes back
    derive(s);
    focusInput(); // L2: the keys to its first field
}

void SSNewUILoginCard::submit()
{
    State* s = gState;
    if (s && s->cert)
    {
        answerCert(s, s->certKey); // Enter: a certificate's safe choice (never trust), the quit question's Quit
        return;
    }
    if (s && s->welcome && !s->gridStep)
    {
        answerWelcome(s, true); // Enter: Continue (once a choice is made)
        return;
    }
    if (s && s->gridStep)
    {
        addGrid(s); // (Enter in the address)
        return;
    }
    if (s && s->mfa)
    {
        if (s->mfaReady)
            answerCode(s, true); // (Enter in the code: Continue)
        return;
    }
    if (!s || s->chooser)
        return;
    notice(s);
    const sslogin::Error e = sslogin::check(s->name, s->password);
    s->nameErr = e == sslogin::Error::EmptyName;
    s->passErr = e == sslogin::Error::EmptyPassword;
    s->model.DirtyAllVariables();
    s->changed = true;
    if (e != sslogin::Error::None)
        return;
    s->error.clear();
    const sslogin::Choice choice = s->modern ? sslogin::Choice::Modern : sslogin::Choice::Classic;
    if (s->bridge.logIn)
        s->bridge.logIn(sslogin::rendererFor(choice, s->fields.renderer));
}

// ---- the card's own LLView: its z slot, the pointer and the keys ----
namespace
{
LLHandle<LLView> gInputHandle;
bool             gInteractive = false;

int rmlModifiers(MASK mask)
{
    int m = 0;
    if (mask & MASK_CONTROL)
        m |= Rml::Input::KM_CTRL;
    if (mask & MASK_SHIFT)
        m |= Rml::Input::KM_SHIFT;
    if (mask & MASK_ALT)
        m |= Rml::Input::KM_ALT;
    return m;
}

// The RmlUi layer goes in where this view is drawn (once a frame): after the classic panel in login_panel_holder,
// before the debug view, the floaters (toasts, Preferences, the grid manager), the popups (modal dialogs: MFA,
// certificates, errors), the progress view and the menus, all of which stay above the card.
void markLayer()
{
    static U32 marked = U32_MAX;
    const U32 frame = LLFrameTimer::getFrameCount();
    if (marked == frame)
        return;
    marked = frame;
    gGL.flush();
    slUIMarkExternalLayer();
}

class InputView final : public LLView
{
public:
    explicit InputView(const LLView::Params& p) : LLView(p) {}

    static bool live() { return gState && gState->context && gState->doc; }
    // The pointer and keys are the card's: it is up, on the login screen, and no classic menu or modal dialog (drawn
    // above it) is open. (While the new interface runs, modal dialogs do not capture the mouse: this keeps them first.)
    static bool takes()
    {
        if (!live() || !gInteractive)
            return false;
        if (gMenuHolder && gMenuHolder->hasVisibleMenu())
            return false;
        return !LLModalDialog::anyShown();
    }
    static float density()
    {
        const float d = gState->context->GetDensityIndependentPixelRatio();
        return d > 0.f ? d : 1.f;
    }
    void moveTo(S32 x, S32 y, MASK mask)
    {
        S32 sx = 0, sy = 0;
        localPointToScreen(x, y, &sx, &sy);
        if (sx != mLastX || sy != mLastY)
        {
            mLastX = sx;
            mLastY = sy;
            const S32 rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
            gState->context->ProcessMouseMove(int(float(sx) * density()), int(float(rootH - sy) * density()), rmlModifiers(mask));
            gState->mouseX = float(sx) * density(); // (the backdrop's parallax)
            gState->mouseY = float(rootH - sy) * density();
        }
        Rml::Element* hover = gState->context->GetHoverElement();
        if (hover != mLastHover)
        {
            mLastHover = hover;
            gState->changed = true; // :hover styles
        }
    }
    // The window's text input follows the focused field: password text input (no IME) for the password
    // (sslogin::fieldInput), plain text input for the others. A change restarts the window's text input.
    void applyIme()
    {
        if (gFocusMgr.getKeyboardFocus() != this || !getWindow())
            return;
        Rml::Element* f = focusedField(gState);
        const bool password = sslogin::fieldInput(f ? f->GetId() : std::string()) == sslogin::FieldInput::Password;
        getWindow()->setTextInputMode(nullptr, password ? LLWindow::ETextInputMode::Password : LLWindow::ETextInputMode::Text);
    }
    void takeKeyboard()
    {
        if (gFocusMgr.getKeyboardFocus() != this)
            gFocusMgr.setKeyboardFocus(this);
        applyIme();
    }
    // Tab and Shift+Tab: the card's fields in order (Username, Password, the region when shown).
    void tabField(bool back)
    {
        static const char* const kOrder[] = { "lname", "lpass", "lpassv", "lregion" };
        std::vector<Rml::Element*> fields;
        for (const char* id : kOrder)
            if (Rml::Element* e = gState->doc->GetElementById(id); e && e->IsVisible() && !inShutFold(e))
                fields.push_back(e);
        if (fields.empty())
            return;
        Rml::Element* now = focusedField(gState);
        size_t at = fields.size();
        for (size_t i = 0; i < fields.size(); ++i)
            if (fields[i] == now)
                at = i;
        const size_t n = fields.size();
        const size_t next = at == n ? (back ? n - 1 : 0) : (back ? (at + n - 1) % n : (at + 1) % n);
        fields[next]->Focus();
        gState->changed = true;
        applyIme();
    }

    bool handleHover(S32 x, S32 y, MASK mask) override
    {
        if (!takes())
            return false;
        moveTo(x, y, mask);
        if (mPressed)
            gState->changed = true; // (a selection dragged in a field)
        getWindow()->setCursor(ssRmlUiCursorType());
        return true;
    }
    bool handleMouseDown(S32 x, S32 y, MASK mask) override
    {
        if (!takes())
            return false;
        moveTo(x, y, mask);
        mPressed = true;
        gFocusMgr.setMouseCapture(this);
        gState->context->ProcessMouseButtonDown(0, rmlModifiers(mask));
        if (gState)
        {
            gState->changed = true;
            takeKeyboard();
        }
        return true;
    }
    bool handleDoubleClick(S32 x, S32 y, MASK mask) override { return handleMouseDown(x, y, mask); }
    bool handleMouseUp(S32 x, S32 y, MASK mask) override
    {
        if (!mPressed)
            return false;
        mPressed = false;
        if (hasMouseCapture())
            gFocusMgr.setMouseCapture(nullptr);
        if (live())
        {
            moveTo(x, y, mask);
            // (a click runs the card's handlers: Log in, a chip, the Menu's items; none ends the card from inside)
            gState->context->ProcessMouseButtonUp(0, rmlModifiers(mask));
            if (gState)
                gState->changed = true;
        }
        return true;
    }
    // The right button: a chip's menu (Forget). The middle button does nothing through the card.
    bool other(S32 x, S32 y, MASK mask, int button, bool down)
    {
        if (down)
        {
            if (!takes())
                return false;
            moveTo(x, y, mask);
            mOtherPressed = true;
            if (button >= 0)
                gState->context->ProcessMouseButtonDown(button, rmlModifiers(mask));
            gState->changed = true;
            return true;
        }
        if (!std::exchange(mOtherPressed, false))
            return false;
        if (live() && button >= 0)
        {
            gState->context->ProcessMouseButtonUp(button, rmlModifiers(mask));
            gState->changed = true;
        }
        return true;
    }
    bool handleRightMouseDown(S32 x, S32 y, MASK mask) override { return other(x, y, mask, 1, true); }
    bool handleRightMouseUp(S32 x, S32 y, MASK mask) override { return other(x, y, mask, 1, false); }
    bool handleMiddleMouseDown(S32 x, S32 y, MASK mask) override { return other(x, y, mask, -1, true); }
    bool handleMiddleMouseUp(S32 x, S32 y, MASK mask) override { return other(x, y, mask, -1, false); }
    bool handleScrollWheel(S32 x, S32 y, S32 clicks) override
    {
        if (!takes())
            return false;
        const MASK mask = gKeyboard ? gKeyboard->currentMask(false) : MASK_NONE;
        moveTo(x, y, mask);
        gState->context->ProcessMouseWheel(float(clicks), rmlModifiers(mask));
        gState->changed = true;
        return true;
    }
    bool handleToolTip(S32 x, S32 y, MASK mask) override { return takes(); } // (no classic tooltip through the card)
    void onMouseCaptureLost() override
    {
        if (mPressed && live())
            gState->context->ProcessMouseButtonUp(0, 0);
        mPressed = false;
    }

    // ---- the keys: Enter logs in from any field, Tab walks the fields, Esc closes a menu ----
    bool handleKeyHere(KEY key, MASK mask) override
    {
        if (!live() || !gInteractive)
            return false;
        SSNewUILoginCard& card = SSNewUILoginCard::instance();
        const bool plain = !(mask & (MASK_CONTROL | MASK_ALT));
        if ((key == KEY_RETURN || key == KEY_PAD_RETURN) && plain)
        {
            if (!card.closeMenus())
            {
                if (card.chooserShown())
                    card.answerChooser(false); // Continue
                else
                    card.submit();
            }
            return true;
        }
        if (key == KEY_ESCAPE && plain)
        {
            if (card.closeMenus() || card.backFromStep())
                return true;
            if (!card.chooserShown())
                return false;
            card.answerChooser(true); // Escape keeps Modern
            return true;
        }
        if (key == KEY_TAB && plain)
        {
            tabField(mask & MASK_SHIFT);
            return true;
        }
        if (!focusedField(gState))
            return false;
        Rml::Input::KeyIdentifier ki = Rml::Input::KI_UNKNOWN;
        switch (key)
        {
            case KEY_BACKSPACE: ki = Rml::Input::KI_BACK; break;
            case KEY_DELETE: ki = Rml::Input::KI_DELETE; break;
            case KEY_LEFT: ki = Rml::Input::KI_LEFT; break;
            case KEY_RIGHT: ki = Rml::Input::KI_RIGHT; break;
            case KEY_HOME: ki = Rml::Input::KI_HOME; break;
            case KEY_END: ki = Rml::Input::KI_END; break;
            default: break;
        }
        // The standard editing keys: select all, copy, cut, paste (the viewer's clipboard, ssrmluihost.cpp).
        static const std::pair<KEY, Rml::Input::KeyIdentifier> kEditKeys[] = {
            { 'A', Rml::Input::KI_A }, { 'C', Rml::Input::KI_C }, { 'X', Rml::Input::KI_X }, { 'V', Rml::Input::KI_V } };
        if (ki == Rml::Input::KI_UNKNOWN && (mask & MASK_CONTROL) && !(mask & MASK_ALT))
            for (const auto& [letter, id] : kEditKeys)
                if (key == letter)
                    ki = id;
        if (ki == Rml::Input::KI_UNKNOWN)
            return false; // (another shortcut: the viewer's, e.g. the login menu's Ctrl+Alt+D, Ctrl+P)
        gState->context->ProcessKeyDown(ki, rmlModifiers(mask));
        gState->changed = true;
        return true;
    }
    bool handleUnicodeCharHere(llwchar uni_char) override
    {
        if (!live() || !gInteractive || uni_char < 0x20 || !focusedField(gState))
            return false;
        gState->context->ProcessTextInput(static_cast<Rml::Character>(uni_char));
        gState->changed = true;
        return true;
    }
    // The default keyboard focus while the card shows (LLPanelLogin): a released focus comes back to a field.
    void setFocus(bool b) override
    {
        if (b)
            SSNewUILoginCard::instance().focusInput();
    }
    void onFocusReceived() override
    {
        applyIme();
        LLView::onFocusReceived();
    }
    void onFocusLost() override
    {
        if (getWindow())
            getWindow()->allowLanguageTextInput(nullptr, false);
        LLView::onFocusLost();
    }
    void draw() override
    {
        drawSplash(); // until the card can draw, and during its fade-in: under it (the layer is marked after)
        if (live())
            markLayer(); // the card is the RmlUi layer, here in the z order
    }
    // The launch's splash (sslogin::launch): the card's base colour over the window, the Slipstream mark centred. Classic
    // UI drawing only: it shows while the card's own (RmlUi) pipelines may still compile.
    void drawSplash()
    {
        const sslogin::Launch l = gLaunch;
        if (!l.drawn || (l.base <= 0.f && l.mark <= 0.f))
            return;
        const LLRect r = getLocalRect();
        if (l.base > 0.f)
            gl_rect_2d(r, LLColor4(gBase[0], gBase[1], gBase[2], gBase[3] * l.base), true);
        if (l.mark > 0.f)
        {
            const LLUIImagePtr mark = LLUI::getUIImage(gLight ? "SlipstreamLoginSplashMarkLight" : "SlipstreamLoginSplashMark");
            if (mark.notNull())
            {
                constexpr S32 kW = 66, kH = 48; // UI units: three times the card title's mark (its PNG is 2x again)
                mark->draw(r.getCenterX() - kW / 2, r.getCenterY() - kH / 2, kW, kH, LLColor4(1.f, 1.f, 1.f, l.mark));
            }
        }
    }

private:
    S32           mLastX = S32_MIN, mLastY = S32_MIN;
    Rml::Element* mLastHover = nullptr;
    bool          mPressed = false, mOtherPressed = false;
};

InputView* input() { return static_cast<InputView*>(gInputHandle.get()); }

// RmlUi's focus only (inside the card): the window's keyboard reaches the card as before (a classic alert over it
// keeps its keys), and the field then has it. Kept until the field exists (data-if lays it out on the next update).
void applyPendingFocus(State* s)
{
    if (!s->pendingFocus || !s->doc)
        return;
    if (s->pendingFocus == 3 || s->mfa)
    {
        Rml::Element* e = s->mfa ? s->doc->GetElementById("lmfa") : nullptr;
        if (s->mfa && !e)
            return; // (laid out on the next update)
        s->pendingFocus = 0;
        if (e)
        {
            e->Focus();
            s->changed = true;
            if (InputView* v = input())
                v->applyIme();
        }
        return;
    }
    if (s->one || s->chooser)
    {
        s->pendingFocus = 0; // (no fields to focus)
        return;
    }
    const char* id = s->pendingFocus == 2 ? (s->passShown ? "lpassv" : "lpass") : "lname";
    Rml::Element* e = s->doc->GetElementById(id);
    if (!e)
        return;
    s->pendingFocus = 0;
    e->Focus();
    s->changed = true;
    if (InputView* v = input())
        v->applyIme();
}
} // namespace

void SSNewUILoginCard::attachInput(LLView* holder)
{
    if (!holder || input())
        return;
    LLView::Params p;
    p.name = "sl_login_card_input";
    p.rect = holder->getLocalRect();
    p.follows.flags = FOLLOWS_ALL;
    p.mouse_opaque = false;
    p.visible = false;
    InputView* v = new (std::nothrow) InputView(p);
    if (!v)
        return;
    holder->addChild(v); // in front of the panel (the holder's other child)
    gInputHandle = v->getHandle();
}

LLView* SSNewUILoginCard::inputView() const
{
    return input();
}

void SSNewUILoginCard::showInput(bool shown, bool interactive)
{
    InputView* v = input();
    if (!v)
        return;
    // Shown (the splash, then the card's z slot) without a document too; the pointer and keys only to a card that is up.
    gInteractive = shown && interactive && running();
    if (!shown || !gInteractive)
    {
        if (v->hasMouseCapture())
            gFocusMgr.setMouseCapture(nullptr);
        if (gFocusMgr.getKeyboardFocus() == v)
        {
            gFocusMgr.removeKeyboardFocusWithoutCallback(v);
            if (v->getWindow())
                v->getWindow()->allowLanguageTextInput(nullptr, false);
        }
    }
    if (v->getVisible() != shown)
    {
        v->setVisible(shown);
        if (LLView* parent = v->getParent())
            v->setShape(parent->getLocalRect()); // (the holder may have been resized while it was hidden)
    }
}

void SSNewUILoginCard::focusInput()
{
    State*     s = gState;
    InputView* v = input();
    // (never from a modal dialog up over the card: an error, an MFA code, a certificate keep their keys)
    if (!s || !s->doc || !v || !v->getVisible() || !gInteractive || LLModalDialog::anyShown())
        return;
    if (s->mfa)
    {
        if (Rml::Element* e = s->doc->GetElementById("lmfa"); e && focusedField(s) != e)
            e->Focus();
        s->changed = true;
    }
    else if (!focusedField(s) && !s->chooser && !s->cert && !s->welcome) // (no field there: Enter and Escape)
    {
        const bool password = sslogin::firstFocus(s->name, s->password, s->failedHere) == sslogin::Focus::Password;
        if (Rml::Element* e = s->doc->GetElementById(password ? (s->passShown ? "lpassv" : "lpass") : "lname"); e && !inShutFold(e))
            e->Focus();
        s->changed = true;
    }
    v->takeKeyboard();
}

bool SSNewUILoginCard::askQuit(const std::function<void()>& quit)
{
    State* s = gState;
    InputView* v = input();
    // (only over the login screen itself: another step, the terms or a classic dialog up keep the classic question)
    if (!s || !s->doc || !v || !v->getVisible() || !gInteractive || LLModalDialog::anyShown() || s->cert || s->terms ||
        s->mfa || s->progress)
        return false;
    const sslogin::QuitAsk q = sslogin::quitAsk(tr("NewUILoginQuitStay"), s->lQuit);
    CertPrompt p;
    p.headline = tr("NewUILoginQuitAsk");
    p.choices  = q.choices;
    p.answer   = [quit](const std::string& button)
    {
        if (button == "quit")
        {
            if (quit)
                quit();
        }
        else
            SSNewUILoginCard::instance().focusInput(); // stay: the keys back to the card's field
    };
    askCert(p);
    s->certKey = q.enter;
    s->certEsc = q.esc;
    s->model.DirtyVariable("certKey");
    return true;
}
