// #703 The login card's bridge to the classic login panel (sspanellogincard.h). The panel stays the model: the
// card's edits go into its controls and through its own handlers (the stored-hash filler and mPasswordModified, the
// remember rules, the grid manager, the start location's SLURL, onClickConnect's checks), and Log in is the panel's
// own onClickConnect, so autologin, SLURLs, LLPanelLoginListener and the classic fallback see the same panel.
#include "llviewerprecompiledheaders.h"
#include "sspanellogincard.h"

#include "llappviewer.h"
#include "llbutton.h"
#include "llcheckboxctrl.h"
#include "llcombobox.h"
#include "lldate.h"
#include "llfloaterreg.h"
#include "llfloatertos.h"
#include "lltextbase.h"
#include "lluictrlfactory.h"
#include "llfocusmgr.h"
#include "lllineeditor.h"
#include "ssnewui.h"         // the classic chrome taken by the new interface as the card lets go
#include "ssnewuikitstyle.h" // the card's base colour ($solid): the splash, the login screen's clear colour
#include "ssnewuiloginbackdrop.h"
#include "ssnewuiloginmenu.h"
#include "ssnewuiloginpicture.h"
#include "llpanellogin.h"
#include "llprogressview.h"
#include "llgridinfo.h"
#include "slfloaterfirstrun.h"
#include "slviewerpresets.h"
#include "llcorehttputil.h"
#include "llcoros.h"
#include "llweb.h"
#include "llmodaldialog.h"
#include "llnotifications.h"
#include "lluri.h"
#include "llcallbacklist.h"
#include "llslurl.h"
#include "ssrmluihost.h"
#include "llscrolllistitem.h"
#include "llsecapi.h"
#include "llstartup.h"
#include "lltimer.h"
#include "lltrans.h"
#include "llversioninfo.h"
#include "llviewercontrol.h"
#include "llviewernetwork.h"
#include "llviewerwindow.h"
#include "llwindow.h"
#include "vkgfx/llvulkancontext.h" // the login screen's clear colour

#include <algorithm>
#include <vector>

namespace
{
using Card = SSNewUILoginCard;

bool             sGaveUp     = false; // the card did not come up: the classic panel for the rest of the session
bool             sRequested  = false; // the host's login reason is held
bool             sCameUp     = false; // ...and the card came up since
float            sWaited     = 0.f;   // seconds the window was shown while the card was not up
unsigned         sWaitedFrames = 0u;  // frames drawn in that time (a startup compile has few, slow ones)
F64              sLastTick   = 0.0;
bool             sDirty      = true;  // the card's fields are behind the panel's
unsigned         sFed        = 0;     // the card document (generation) that has the bridge and fields
bool             sPanelHidden = false;
int              sFromCard   = 0;     // the card is changing the panel (it reads the fields again itself)
std::string      sError;              // the last failed login's message
std::vector<S32> sStartItems;         // the card's start entries -> the panel's start_location_combo items
// The launch (sslogin::launch): the splash until the card draws, then its fade-in; after Log in the card stays under the
// progress view's fade (sslogin::leaving).
F64              sLaunchT0   = -1.0;  // when the card was asked for (this showing); < 0: no launch
float            sDrewAt     = -1.f;  // seconds into it when the card first drew
float            sGaveUpAt   = -1.f;  // ...when the classic panel took over instead
bool             sWasCard    = false; // last frame the card showed (or showed the login's progress)
bool             sLoginFromCard = false; // the login screen was the card's (its progress shows in the card, L7)
bool             sCodeSent   = false; // L5: a code was sent in this login (another challenge: it was refused)
bool             sWelcomeWaiting = false; // the first-run choice waits for the card (its step, after L1)
bool             sWelcomeAsked   = false; // ...the card is asking it (the window if the card goes meanwhile)
F64              sQuitAt     = -1.0;  // a quit: the card fades out from here, then the viewer quits
int              sPhase      = -1;    // L7: the step under way (sslogin::progressPhase) ...
F64              sPhaseAt    = 0.0;   // ... since

struct FromCard
{
    FromCard() { ++sFromCard; }
    ~FromCard() { --sFromCard; }
};

// The classic chrome under the card (sslogin::chrome): login shows it partway through (initWorldUI), over the card's
// backdrop. Held hidden while the card shows, each part given back only if the card hid it:
// - the toolbars' holder (the toolbars, the chiclets; nobody else shows or hides it, so the toolbars' own visibility
//   stays login's and the new interface's);
// - the top row (the menu bars, the status bar, the nav bar): its height goes to the world panel, so the card's view
//   covers the window and nothing along the top takes the clicks; the menu bar stays enabled, so its shortcuts
//   (Ctrl+Alt+D, Ctrl+P, ...) still work;
// - the mini location bar.
struct HeldView
{
    const char*      name;
    LLHandle<LLView> view;
    bool             hidden = false;
};
HeldView sHeld[] = { { "toolbar_view_holder", {}, false }, { "status_bar_container", {}, false }, { "topinfo_bar_container", {}, false } };
sslogin::Chrome sChrome = sslogin::Chrome::AsLogin; // the last decision (SSPanelLoginCard::holdChrome holds again)

void holdClassicChrome(sslogin::Chrome chrome)
{
    sChrome             = chrome;
    const bool hold     = chrome == sslogin::Chrome::Held;
    bool       gaveBack = false;
    for (HeldView& h : sHeld)
    {
        if (h.view.isDead() && hold)
            if (LLView* root = LLUI::getInstance()->getRootView())
                if (LLView* v = root->findChildView(h.name, true))
                    h.view = v->getHandle();
        LLView* v = h.view.get();
        if (!v)
            continue;
        if (hold && v->getVisible())
        {
            v->setVisible(false);
            h.hidden = true;
        }
        else if (!hold && h.hidden)
        {
            v->setVisible(true);
            h.hidden = false;
            gaveBack = true;
        }
    }
    // Modern in world: the new interface takes its part now, before this frame draws (no frame of classic chrome).
    if (gaveBack && chrome == sslogin::Chrome::NewUI)
        SSNewUI::instance().takeClassicChrome();
}

// The path as the card's images take it (RmlUi's JoinPath keeps a drive path, and strips one leading '/'); forward
// slashes on Windows too, so a path survives inside an RCSS string (the chips' llavatar('...')).
std::string imageSource(const std::string& path)
{
#if LL_WINDOWS
    std::string out = path;
    std::replace(out.begin(), out.end(), '\\', '/');
    return out;
#else
    return "/" + path;
#endif
}

// The card's accounts changed on disk (a picture arrived from the web): it reads them again.
void pictureArrived() { SSPanelLoginCard::dirty(); }

// The card's base colour: the kit's $solid in the current theme (UIKitTheme), read from the kit's table once a theme.
bool cardBase(float out[4], bool& light)
{
    static int   theme = -1;
    static bool  ok    = false;
    static float base[4] = { 0.f, 0.f, 0.f, 1.f };
    const SSNewUIKit::Theme kitTheme = SSNewUIKit::themeFromSetting(gSavedSettings.getU32("UIKitTheme"));
    const int themeId = int(SSNewUIKit::themeSetting(kitTheme));
    light = SSNewUIKit::isLightTheme(kitTheme);
    if (theme != themeId)
    {
        theme = themeId;
        ok    = sslogin::tokenColour(SSNewUIKit::tokens(kitTheme, false), "solid", base);
    }
    std::copy(base, base + 4, out);
    return ok;
}

// L7 after STATE_STARTED: idle_startup no longer runs, so the card's fade into the world is synced from an idle callback.
void progressIdle(void*) { SSPanelLoginCard::sync(); }
void progressTicks(bool on)
{
    static bool ticking = false;
    if (on == ticking)
        return;
    ticking = on;
    if (on)
        gIdleCallbacks.addFunction(progressIdle, nullptr);
    else
        gIdleCallbacks.deleteFunction(progressIdle, nullptr);
}

// L7: what the card's progress shows now: the steps (sslogin::progressPhase, a slow one with its time), the progress
// view's status text and percent, its message of the day and Cancel, and the interface it starts.
SSNewUILoginCard::Progress progressNow(bool shown, EStartupState state, LLProgressView* pv)
{
    SSNewUILoginCard::Progress p;
    p.shown = shown && pv;
    if (!p.shown)
    {
        sPhase = -1;
        return p;
    }
    const sslogin::ProgressStates states{ STATE_LOGIN_CLEANUP, STATE_LOGIN_PROCESS_RESPONSE, STATE_WORLD_INIT, STATE_INVENTORY_SEND,
                                          STATE_STARTED };
    const int phase = sslogin::progressPhase(int(state), states);
    const F64 now   = LLTimer::getTotalSeconds();
    if (phase != sPhase)
    {
        sPhase   = phase;
        sPhaseAt = now;
    }
    const std::string grid = LLGridManager::getInstance()->getGridLabel();
    const LLSLURL&    start = LLStartUp::getStartSLURL();
    const std::string region = start.getType() == LLSLURL::LOCATION ? start.getRegion() : std::string();
    LLStringUtil::format_map_t args;
    args["[GRID]"]   = grid;
    args["[REGION]"] = region;
    const char* const nowKeys[] = { "NewUILoginStepConnect", "NewUILoginStepSignIn", region.empty() ? "NewUILoginStepWorld" : "NewUILoginStepRegion",
                                "NewUILoginStepAvatar" };
    const char* const doneKeys[] = { "NewUILoginStepConnected", "NewUILoginStepSignedIn",
                                 region.empty() ? "NewUILoginStepWorldDone" : "NewUILoginStepRegionDone", "NewUILoginStepAvatarDone" };
    for (int i = 0; i < 4; ++i)
    {
        const sslogin::StepState st = sslogin::stepState(i, phase);
        std::string label = LLTrans::getString(st == sslogin::StepState::Done ? doneKeys[i] : nowKeys[i], args);
        if (st == sslogin::StepState::Now)
            if (const int slow = sslogin::slowSeconds(float(now - sPhaseAt)))
            {
                LLStringUtil::format_map_t a;
                a["[STEP]"]    = label;
                a["[SECONDS]"] = std::to_string(slow);
                label          = LLTrans::getString("NewUILoginStepSlow", a);
            }
        p.steps.emplace_back(label, st == sslogin::StepState::Done ? 2 : st == sslogin::StepState::Now ? 1 : 0);
    }
    p.text    = pv->progressText();
    if (p.text.empty() && phase < 4)
        p.text = p.steps[size_t(phase)].first;
    p.motd    = pv->message();
    p.percent = pv->percent();
    p.cancel  = pv->cancelShown() && state < STATE_STARTED;
    p.quits   = sslogin::loginCancel(int(state), { int(STATE_WORLD_INIT), int(STATE_SEED_GRANTED_WAIT) }) == sslogin::LoginCancel::Quit;
    p.iface   = LLTrans::getString(gSavedSettings.getU32("UIRenderer") == 2 ? "NewUILoginIfaceModern" : "NewUILoginIfaceClassic");
    return p;
}

// The grid status pill: the grid status feed fetched once a session at the login screen (Second Life's grids only), in
// a coroutine; the card's fields read the answer (sslogin::readGridFeed: every entry's latest update; nothing
// parseable: no pill), and a click opens the incident under way (else the site) in the browser.
sslogin::GridFeed  sGridFeed;
bool               sStatusAsked = false;

void gridStatusCoro(std::string url)
{
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t adapter(
        new LLCoreHttpUtil::HttpCoroutineAdapter("LoginGridStatus", LLCore::HttpRequest::DEFAULT_POLICY_ID));
    LLCore::HttpRequest::ptr_t request(new LLCore::HttpRequest);
    LLCore::HttpOptions::ptr_t options(new LLCore::HttpOptions);
    LLCore::HttpHeaders::ptr_t headers(new LLCore::HttpHeaders);
    options->setRetries(0);
    options->setTimeout(15);
    options->setTransferTimeout(15);
    options->setFollowRedirects(true);
    options->setMaxBodyBytes(1024 * 1024);
    headers->append(HTTP_OUT_HEADER_ACCEPT, "application/atom+xml, application/xml, text/xml");
    const LLSD result = adapter->getRawAndSuspend(request, url, options, headers);
    if (LLApp::isExiting())
        return;
    const LLCore::HttpStatus status =
        LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS]);
    const LLSD& raw = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_RAW];
    if (!status || !raw.isBinary())
        return; // (no pill)
    const LLSD::Binary& body = raw.asBinary();
    sGridFeed = sslogin::readGridFeed(std::string(body.begin(), body.end()));
    SSPanelLoginCard::dirty();
}

void askGridStatus()
{
    if (sStatusAsked || !LLGridManager::getInstance()->isSystemGrid())
        return;
    sStatusAsked = true;
    const std::string url = gSavedSettings.getString("GridStatusRSS");
    if (sslogin::statusPage(url).empty())
        return;
    LLCoros::instance().launch("SSPanelLoginCard::gridStatus", [url]() { gridStatusCoro(url); });
}

// Task 5: a certificate prompt the card is asking (made, not shown classic; null when none).
LLNotificationPtr sCert;

// The card's answer: the notification's response as the classic alert's button makes it (the form's template, the chosen
// button's name true), so the notification's own responder (trust_cert_done / general_cert_done) runs as before.
void answerCertificate(const LLNotificationPtr& n, const std::string& button)
{
    LLSD response = n->getResponseTemplate();
    response[button] = true;
    n->respond(response);
}

// The card went while it asked (stopped, given up, a new document): the classic dialog shows that same notification.
void certToClassic()
{
    LLNotificationPtr n = std::exchange(sCert, nullptr);
    if (n && n->isActive())
    {
        LL_INFOS("RmlUi") << "The login card is gone: " << n->getName() << " shows classic" << LL_ENDL;
        LLNotifications::instance().add(n);
    }
}

// The server the login asked: the grid's first login address's host (what the certificate was presented for).
std::string loginHost()
{
    std::vector<std::string> uris;
    LLGridManager::getInstance()->getLoginURIs(uris);
    return uris.empty() ? std::string() : LLURI(uris.front()).hostName();
}

// Task 5: the terms floater (message_tos / message_critical) the card frames in its kit window. The floater keeps every
// control and its logic: the card draws the window and the controls, the floater's own lie (undrawn) where the card drew
// them and take the clicks and keys; the floater draws only its page. Its classic geometry is kept and put back if the
// card goes while it shows.
struct TermsClaim
{
    LLHandle<LLFloater>                              floater;
    bool                                             critical = false, canDrag = true;
    LLRect                                           rect;    // the floater's own
    std::vector<std::pair<LLHandle<LLView>, LLRect>> rects;   // its controls' (local)
    std::vector<std::pair<LLHandle<LLView>, bool>>   shown;   // what the card draws instead (hidden while framed)
    LLHandle<LLView>                                 close;   // the header's close: a Cancel of the floater's own
    std::string                                      heading, message, agree;
    sslogin::TermsDraw                               draw = sslogin::TermsDraw::Classic;
};
TermsClaim sTerms;

void unclaimTerms()
{
    if (LLFloater* f = sTerms.floater.get())
    {
        if (LLView* c = sTerms.close.get())
        {
            f->removeChild(c);
            delete c;
        }
        if (f->getRect().getWidth() != sTerms.rect.getWidth() || f->getRect().getHeight() != sTerms.rect.getHeight())
            f->reshape(sTerms.rect.getWidth(), sTerms.rect.getHeight());
        f->setOrigin(sTerms.rect.mLeft, sTerms.rect.mBottom);
        for (const auto& [h, r] : sTerms.rects)
            if (LLView* v = h.get())
                v->setShape(r);
        for (const auto& [h, vis] : sTerms.shown)
            if (LLView* v = h.get())
                v->setVisible(vis);
        f->setCanDrag(sTerms.canDrag);
        LL_INFOS("RmlUi") << "The login card lets the terms window go: classic" << LL_ENDL;
    }
    sTerms = TermsClaim();
}

void claimTerms(LLFloater* f, bool critical)
{
    sTerms          = TermsClaim();
    sTerms.floater  = f->getHandle();
    sTerms.critical = critical;
    sTerms.rect     = f->getRect();
    sTerms.canDrag  = f->getCanDrag();
    for (const char* name : { "tos_html", "agree_chk", "Continue", "Cancel" })
        if (LLView* v = f->findChildView(name, false))
            sTerms.rects.emplace_back(v->getHandle(), v->getRect());
    LLTextBase* heading  = f->findChild<LLTextBase>("tos_heading", false);
    LLTextBase* external = f->findChild<LLTextBase>("external_tos_required", false);
    LLTextBase* agree    = f->findChild<LLTextBase>("agree_list", false);
    LLTextBase* message  = f->findChild<LLTextBase>("tos_text", false);
    sTerms.heading = external && external->getVisible() ? external->getText() : heading ? heading->getText() : std::string();
    sTerms.agree   = agree ? agree->getText() : std::string();
    sTerms.message = critical && message ? message->getText() : std::string();
    for (LLView* v : { (LLView*)heading, (LLView*)external, (LLView*)agree, (LLView*)message })
        if (v)
        {
            sTerms.shown.emplace_back(v->getHandle(), v->getVisible());
            v->setVisible(false);
        }
    f->setCanDrag(false);
    if (sslogin::termsClose(critical, f->findChild<LLButton>("Cancel", false) != nullptr))
    {
        LLButton::Params bp;
        bp.name = "sl_kit_close";
        bp.label = "";
        bp.tab_stop = false;
        bp.rect = LLRect(0, 22, 22, 0);
        if (LLButton* b = LLUICtrlFactory::create<LLButton>(bp))
        {
            const LLHandle<LLFloater> h = f->getHandle();
            b->setClickedCallback([h](LLUICtrl*, const LLSD&)
            {
                if (LLFloaterTOS* tos = dynamic_cast<LLFloaterTOS*>(h.get()))
                    LLFloaterTOS::onCancel(tos); // (the floater's own Cancel: the same response)
            });
            f->addChild(b);
            sTerms.close = b->getHandle();
        }
    }
    LL_INFOS("RmlUi") << "The login card frames " << f->getInstanceName() << " in its kit window" << LL_ENDL;
}

// A view at the card's rect (UI units from the window's top left): its parent's local rect.
void placeAt(LLView* v, const float r[4], float rootH)
{
    const sslogin::LLBox b = sslogin::toBottomLeft(r[0], r[1], r[2], r[3], rootH);
    LLRect local;
    if (LLView* parent = v->getParent())
        parent->screenRectToLocal(LLRect(b.left, b.top, b.right, b.bottom), &local);
    else
        local = LLRect(b.left, b.top, b.right, b.bottom);
    if (v->getRect() != local)
    {
        if (v->getRect().getWidth() != local.getWidth() || v->getRect().getHeight() != local.getHeight())
            v->reshape(local.getWidth(), local.getHeight());
        v->setOrigin(local.mLeft, local.mBottom);
    }
}

// Every frame: the terms floater up and the card up -> the card's kit window around it, its controls where the card
// drew theirs (the floater's state into the card: enabled, checked, hover, focus); the card not up -> the classic floater.
void syncTerms(SSNewUILoginCard& card, bool cardUp)
{
    LLFloater* f        = nullptr;
    bool       critical = false;
    for (const char* name : { "message_tos", "message_critical" })
        if (LLFloaterTOS* t = LLFloaterReg::findTypedInstance<LLFloaterTOS>(name); t && t->getVisible())
        {
            f        = t;
            critical = std::string(name) == "message_critical";
            break;
        }
    if (sTerms.floater.get() != f || !cardUp)
        unclaimTerms(); // (another floater, none, or the card went: the claimed one, if alive, is classic again)
    if (!f || !cardUp)
    {
        card.setTerms(SSNewUILoginCard::Terms());
        return;
    }
    if (sTerms.floater.get() != f)
        claimTerms(f, critical);

    LLCheckBoxCtrl* agree  = f->findChild<LLCheckBoxCtrl>("agree_chk", false);
    LLButton*       go     = f->findChild<LLButton>("Continue", false);
    LLButton*       cancel = f->findChild<LLButton>("Cancel", false);
    LLView*         page   = f->findChildView("tos_html", false);
    LLView*         close  = sTerms.close.get();
    S32 mx = 0, my = 0;
    LLUI::getInstance()->getMousePositionScreen(&mx, &my);
    auto over = [&](LLView* v) { return v && v->getVisible() && v->calcScreenRect().pointInRect(mx, my); };
    SSNewUILoginCard::Terms t;
    t.shown       = true;
    t.critical    = critical;
    t.page        = !critical && page && page->getVisible();
    t.close       = close != nullptr;
    t.title       = LLTrans::getString(critical ? "NewUILoginCriticalTitle" : "NewUILoginTermsTitle");
    t.heading     = sTerms.heading;
    t.message     = sTerms.message;
    t.agreeShown  = !critical && agree;
    t.agreeOn     = agree && agree->getEnabled();
    t.checked     = agree && agree->getValue().asBoolean();
    t.agree       = sTerms.agree;
    t.cancelShown = cancel != nullptr;
    t.cancel      = cancel ? cancel->getCurrentLabel().getString() : std::string();
    t.goOn        = go && go->getEnabled();
    t.go          = go ? go->getCurrentLabel().getString() : std::string();
    t.hover       = over(agree) ? 1 : over(cancel) ? 2 : over(go) ? 3 : over(close) ? 4 : 0;
    t.focus       = agree && agree->hasFocus() ? 1 : cancel && cancel->hasFocus() ? 2 : go && go->hasFocus() ? 3 : 0;
    card.setTerms(t);

    SSNewUILoginCard::TermsRects r;
    const bool laidOut = card.termsRects(r);
    sTerms.draw = sslogin::termsDraw(true, laidOut);
    if (!laidOut)
        return;
    const float rootH = float(LLUI::getInstance()->getRootView()->getRect().getHeight());
    placeAt(f, r.win, rootH); // (the floater first: its controls follow it, then go where the card drew theirs)
    if (page && r.hasPage)
        placeAt(page, r.page, rootH);
    if (agree && r.hasAgree)
        placeAt(agree, r.agree, rootH);
    if (cancel && r.hasCancel)
        placeAt(cancel, r.cancel, rootH);
    if (go)
        placeAt(go, r.go, rootH);
    if (close && r.hasClose)
        placeAt(close, r.close, rootH);
}

// Task 5: the first-run choice ("Coming from another viewer?") as the card's step: the first-run window's instance is
// built (not opened) for its choices, words and detection, and its own Continue applies the answer.
void askWelcome()
{
    SLFloaterFirstRun* w = LLFloaterReg::getTypedInstance<SLFloaterFirstRun>("sl_first_run");
    if (!w)
    {
        SLFloaterFirstRun::showIfFirstRun(); // (the window as before)
        return;
    }
    SLFloaterFirstRun::markShown(); // (as the window marks it when it opens)
    w->findViewers();
    const std::vector<SLFloaterFirstRun::Choice> choices = w->choices();
    std::vector<std::string> ids;
    std::vector<bool>        found;
    SSNewUILoginCard::WelcomeStep step;
    for (const SLFloaterFirstRun::Choice& c : choices)
    {
        ids.push_back(c.id);
        found.push_back(c.found);
        step.tiles.push_back({ c.id, c.label, c.desc, w->importText(c.id), c.found });
    }
    step.defaultsId  = slpresets::defaultsId();
    step.chosen      = sslogin::welcomePreselect(ids, found, step.defaultsId, w->lastChoice());
    step.title       = LLTrans::getString("NewUILoginWelcomeTitle");
    step.foundTag    = LLTrans::getString("NewUILoginWelcomeFound");
    step.importLabel = w->controlLabel("import_check");
    step.help        = w->controlLabel("help_btn");
    step.skip        = w->controlLabel("skip_btn");
    step.go          = w->controlLabel("continue_btn");
    const LLHandle<LLFloater> h = w->getHandle();
    step.answer = [h](const std::string& id, bool import)
    {
        sWelcomeAsked = false;
        if (SLFloaterFirstRun* window = dynamic_cast<SLFloaterFirstRun*>(h.get()))
            window->continueWith(id, import); // (the window's own Continue: presets, import, the note)
    };
    step.skipped  = []() { sWelcomeAsked = false; }; // (the window's Skip applies nothing)
    step.openHelp = []() { SLFloaterFirstRun::openHelp(); };
    sWelcomeAsked = true;
    Card::instance().askWelcome(step);
    LL_INFOS("RmlUi") << "The login card asks the first-run choice (" << ids.size() << " choices, chosen " << step.chosen << ")" << LL_ENDL;
}

bool loginScreen()
{
    const EStartupState state = LLStartUp::getStartupState();
    return state == STATE_LOGIN_SHOW || state == STATE_LOGIN_WAIT;
}
} // namespace

void ssLoginBackdropClear(bool on)
{
    float base[4];
    bool  light = false;
    if (on && cardBase(base, light))
        LLVulkanContext::setLoginBackdrop(true, base[0], base[1], base[2]);
    else
        LLVulkanContext::setLoginBackdrop(false);
}

LLPanelLogin* SSPanelLoginCard::panel()
{
    return LLPanelLogin::sInstance;
}

// ---- which surface shows ----

sslogin::Surface SSPanelLoginCard::surface()
{
    const EStartupState state = LLStartUp::getStartupState();
    const bool seen = sslogin::panelSeen(LLPanelLogin::isShown(), loginScreen(), state >= STATE_STARTED,
                                         gViewerWindow && gViewerWindow->getShowProgress());
    return sslogin::surface(seen, ssRmlUiLoginUsable(), sGaveUp || ssRmlUiLoginBroken());
}

void LLPanelLogin::syncCard()
{
    SSPanelLoginCard::sync();
}

bool LLPanelLogin::cardShows()
{
    return SSPanelLoginCard::surface() == sslogin::Surface::Card;
}

void LLPanelLogin::setCardError(const std::string& message)
{
    SSPanelLoginCard::error(message);
}

void SSPanelLoginCard::sync()
{
    Card& card = Card::instance();
    // The card's wait (sslogin::cardFailed): seconds of a shown window while the login reason is held and the card
    // is not up. A failure gives up on the card for the session (the classic panel, so nobody is locked out).
    const F64 now = LLTimer::getTotalSeconds();
    const float dt = sLastTick > 0.0 ? float(std::min(now - sLastTick, 0.5)) : 0.f;
    sLastTick = now;
    if (sRequested && card.running() && !sCameUp)
    {
        sCameUp = true;
        LL_INFOS("RmlUi") << "The login card is up after " << sWaited << " s, " << sWaitedFrames << " frames" << LL_ENDL;
    }
    LLWindow* window = gViewerWindow ? gViewerWindow->getWindow() : nullptr;
    if (sRequested && !card.running() && window && !window->getMinimized())
    {
        sWaited += dt;
        ++sWaitedFrames;
    }
    if (!sGaveUp && sRequested && sslogin::cardFailed(ssRmlUiLoginBroken(), sCameUp, sWaited, sWaitedFrames))
    {
        sGaveUp = true;
        LL_WARNS("RmlUi") << "The login card did not come up after " << sWaited << " s, " << sWaitedFrames
                           << " frames (host usable " << ssRmlUiLoginUsable() << ", broken " << ssRmlUiLoginBroken()
                           << "); the classic login panel shows" << LL_ENDL;
    }

    const EStartupState state = LLStartUp::getStartupState();
    // Task 5: a certificate the card was asking goes back to the classic dialog if the card is no longer asking it.
    if (sCert && (!card.running() || !card.certShown() || sGaveUp || ssRmlUiLoginBroken()))
        certToClassic();
    // Before the world, the frame's clear colour is the card's base: no grey before, under or around the card.
    ssLoginBackdropClear(state < STATE_STARTED);
    const sslogin::Surface s = surface();
    // L7: a login started from the card shows its progress in the card (the progress view is its hidden model), until
    // the card has faded into the world with the progress view's own fade.
    LLProgressView* pv = gViewerWindow ? gViewerWindow->getProgressView() : nullptr;
    const float faded = pv ? pv->worldFaded() : -1.f;
    if (s == sslogin::Surface::Card)
        sLoginFromCard = true;
    if (s == sslogin::Surface::Card && loginScreen())
    {
        sCodeSent = false; // (a new login attempt)
        askGridStatus();   // (once a session)
    }
    else if (s == sslogin::Surface::Classic)
        sLoginFromCard = false;
    const bool loggingIn = state >= STATE_LOGIN_CLEANUP && state < STATE_STARTED;
    const bool leave = s != sslogin::Surface::Classic &&
                       sslogin::progressCard(sLoginFromCard, loggingIn, pv && pv->getVisible(), state >= STATE_STARTED, faded >= 0.f);
    if (!leave && s == sslogin::Surface::None && state >= STATE_STARTED)
        sLoginFromCard = false; // (in world: a teleport's progress is the classic one)
    LLProgressView::sCardShows = leave;
    // Declining the pointer is not enough: an opaque view stops the search for one that takes it (blockMouseEvent),
    // so the card under it saw no press or hover (its Cancel, its parallax). The progress view lets it through.
    if (pv && pv->getMouseOpaque() == leave)
        pv->setMouseOpaque(!leave);
    progressTicks(leave && state >= STATE_STARTED); // (idle_startup no longer runs once in world: the fade still needs frames)
    const bool want = sslogin::wantsHost(s) || leave;
    ssRmlUiRequestLogin(sslogin::wantsHost(s) || leave); // held while the card shows (in world it lets go)
    if (want && !sRequested)
    {
        sCameUp = false;
        sWaited = 0.f;
        sWaitedFrames = 0u;
    }
    sRequested = want;

    // The launch: a new showing of the card (not its return from the progress view) starts with the splash.
    // A new document while the card shows (the host restarted it) fades in again: no pop.
    const bool newDocument = card.running() && sFed != card.generation() && sDrewAt >= 0.f;
    if ((s == sslogin::Surface::Card && !sWasCard) || (s == sslogin::Surface::Card && newDocument))
    {
        sLaunchT0 = now;
        sDrewAt = sGaveUpAt = -1.f;
    }
    const float shown = sLaunchT0 >= 0.0 ? float(now - sLaunchT0) : 0.f;
    if (sLaunchT0 >= 0.0 && sDrewAt < 0.f && sGaveUpAt < 0.f)
    {
        if (ssRmlUiLoginDrawn())
        {
            sDrewAt = shown;
            LL_INFOS("RmlUi") << "The login card drew after " << shown << " s; it fades in" << LL_ENDL;
        }
        else if (s == sslogin::Surface::Classic)
            sGaveUpAt = shown; // the splash fades out over the classic panel
    }
    static LLCachedControl<bool> reduceMotion(gSavedSettings, "UIReduceMotion", false);
    sslogin::Launch launch;
    if (sLaunchT0 >= 0.0)
        launch = sslogin::launch(shown, sDrewAt, sGaveUpAt, reduceMotion);
    else
    {
        launch.drawn = false; // (no launch: the card as it is)
        launch.card  = 1.f;
    }
    float base[4] = { 0.f, 0.f, 0.f, 1.f };
    bool  light   = false;
    if (!cardBase(base, light))
        launch.base = 0.f; // (no kit colour: the mark alone, over the clear colour)
    if (leave && faded >= 0.f)
        launch.card *= sslogin::worldFade(faded); // the card fades into the world
    if (sQuitAt >= 0.0)
    {
        // A quit: the card fades out to its base colour, then the viewer quits (requestQuit deferred it).
        const float since = float(now - sQuitAt);
        launch.card *= sslogin::quitFade(since);
        if (sslogin::quitDone(since))
        {
            sQuitAt = -1.0;
            LLAppViewer::instance()->forceQuit();
        }
    }
    card.setLaunch(launch, base, light);
    card.setProgress(progressNow(leave, state, pv));
    // A classic prompt over the card (a certificate, an alert, the terms, a critical message, the first-run Welcome
    // window): it dims behind it.
    card.setDim(sslogin::dimmed(LLModalDialog::anyShown(), LLFloaterReg::instanceVisible("message_tos") ||
                                                               LLFloaterReg::instanceVisible("message_critical") ||
                                                               LLFloaterReg::instanceVisible("sl_first_run")));
    // Task 5: the terms / a critical message in the card's kit window while the card shows (or shows the login's progress).
    syncTerms(card, card.running() && (s == sslogin::Surface::Card || leave) && !sGaveUp && !ssRmlUiLoginBroken());
    // The classic panel took over before the card asked the first-run choice: the window comes now; the card went while
    // asking it: the window takes over (the choice is already marked as shown).
    if (s == sslogin::Surface::Classic && std::exchange(sWelcomeWaiting, false))
        SLFloaterFirstRun::showIfFirstRun();
    if (sWelcomeAsked && (!card.running() || !card.welcomeShown()))
    {
        sWelcomeAsked = false;
        LLFloaterReg::showInstance("sl_first_run");
    }
    sWasCard = s == sslogin::Surface::Card || leave;
    const bool splash = sLaunchT0 >= 0.0 && launch.drawn;

    // The classic chrome: hidden while the card shows (any mode); given back as it lets go, to the new interface in
    // Modern once in world.
    holdClassicChrome(sslogin::chrome(s == sslogin::Surface::Card || leave, sLoginFromCard, s == sslogin::Surface::Classic,
                               state >= STATE_STARTED, SSNewUI::instance().active()));
    LLPanelLogin* p = panel();
    if (s == sslogin::Surface::Card || leave)
    {
        if (p && p->getVisible())
        {
            p->setVisible(false); // the hidden model
            sPanelHidden = true;
        }
    }
    else if (s == sslogin::Surface::Classic)
    {
        if (p && sPanelHidden)
        {
            // The fallback: the classic panel as it always was (its welcome page too), with the keys.
            p->setVisible(true);
            sPanelHidden = false;
            LLPanelLogin::loadLoginPage();
            if (gFocusMgr.getDefaultKeyboardFocus() == card.inputView())
                gFocusMgr.setDefaultKeyboardFocus(p);
            if (!gFocusMgr.getKeyboardFocus() || gFocusMgr.getKeyboardFocus() == card.inputView())
                LLPanelLogin::giveFocus();
        }
    }
    // (else: connecting or in world, the panel stays as it is, under the progress view)

    if (gViewerWindow)
        card.attachInput(gViewerWindow->getLoginPanelHolder());
    if (s != sslogin::Surface::Card)
    {
        if (gFocusMgr.getDefaultKeyboardFocus() && gFocusMgr.getDefaultKeyboardFocus() == card.inputView())
            gFocusMgr.setDefaultKeyboardFocus(p); // (null once the panel is gone)
        // (still drawn: the card showing the progress (its Cancel takes the pointer), or the splash fading out over the
        // classic panel)
        card.showInput(leave || splash, leave && state < STATE_STARTED);
        if (leave && card.running())
        {
            card.poll(); // (L5: the code typed in the card)
            if (card.codeShown() && card.inputView() && gFocusMgr.getKeyboardFocus() != card.inputView())
                card.focusInput();
        }
        return;
    }
    card.showInput(true, loginScreen() || leave);
    if (!card.running())
        return;

    // A new document: the bridge, the fields, the last message, the keyboard.
    const bool fresh = sFed != card.generation();
    if (fresh)
    {
        sFed = card.generation();
        card.setBridge(bridge());
        sDirty = true;
    }
    if (sDirty)
    {
        sDirty = false;
        card.setFields(fields());
        card.setError(sError);
    }
    if (SSNewUILoginBackdrop::poll())
        sDirty = true; // a last screen was prepared: the card shows it
    // Task 5: the first-run choice as the card's step, once L1 is answered (or there is none)
    if (sslogin::welcomeNow(sWelcomeWaiting, card.running(), card.chooserShown(), loginScreen()))
    {
        sWelcomeWaiting = false;
        askWelcome();
    }
    card.poll(); // the user's edits since the last frame, into the panel
    // The keys: the card is the default focus (a released focus comes back to it), never the hidden panel.
    if (LLView* input = card.inputView())
    {
        if (gFocusMgr.getDefaultKeyboardFocus() != input)
            gFocusMgr.setDefaultKeyboardFocus(input);
        const bool panelHasKeys = p && gFocusMgr.childHasKeyboardFocus(p);
        if ((loginScreen() && (fresh || panelHasKeys || !gFocusMgr.getKeyboardFocus())) ||
            (card.codeShown() && gFocusMgr.getKeyboardFocus() != input))
            card.focusInput();
    }
}

void SSPanelLoginCard::dirty()
{
    if (!sFromCard)
        sDirty = true;
}

void SSPanelLoginCard::error(const std::string& message)
{
    sError = message;
    Card::instance().setError(message);
}

bool SSPanelLoginCard::ownsLogin()
{
    return sLoginFromCard && ssRmlUiLoginUsable() && !sGaveUp && !ssRmlUiLoginBroken();
}

bool SSPanelLoginCard::askCode(const std::string& message, bool trustOffered, std::function<void(const LLSD&)> respond)
{
    Card& card = Card::instance();
    if (!ownsLogin() || !card.running() || !respond)
        return false;
    Card::CodePrompt p;
    p.message      = message;
    p.trustOffered = trustOffered;
    p.again        = sslogin::codeAgain(sCodeSent);
    p.answer       = [respond, trustOffered](bool submitted, const std::string& code, bool trust)
    {
        sCodeSent = submitted;
        LLSD r;
        r["continue"] = submitted;
        r["token"]    = submitted ? code : std::string();
        if (trustOffered)
            r["ignore"] = trust; // (the notification's "remember this computer" checkbox)
        respond(r);
    };
    card.askCode(p);
    return true;
}

bool SSPanelLoginCard::askCertificate(const LLNotificationPtr& n)
{
    Card& card = Card::instance();
    if (!n || sCert || !ownsLogin() || !card.running())
        return false;
    const sslogin::CertKind kind = sslogin::certKind(n->getName());
    const LLNotificationFormPtr form = n->getForm();
    if (kind == sslogin::CertKind::None || !form)
        return false;
    std::vector<sslogin::CertButton> buttons;
    for (S32 i = 0; i < form->getNumElements(); ++i)
    {
        const LLSD e = form->getElement(i);
        if (e["type"].asString() == "button")
            buttons.push_back({ e["name"].asString(), e["text"].asString(), e["index"].asInteger() });
    }
    const std::vector<sslogin::CertChoice> choices = sslogin::certChoices(kind, buttons);
    if (choices.empty())
        return false; // (a form the card does not know: the classic dialog)
    const LLSD& args = n->getSubstitutions();
    Card::CertPrompt p;
    p.headline = LLTrans::getString(sslogin::certHeadline(kind));
    if (sslogin::certShowsReason(kind))
        p.reason = args["REASON"].asString();
    if (*sslogin::certQuestion(kind))
        p.question = LLTrans::getString(sslogin::certQuestion(kind));
    p.host = loginHost();
    for (const sslogin::CertRow& r : sslogin::certRows(kind))
    {
        const std::string value = args[r.arg].asString();
        if (!value.empty())
            (r.more ? p.more : p.rows).emplace_back(LLTrans::getString(r.label), value);
    }
    p.choices = choices;
    p.answer  = [n](const std::string& button)
    {
        if (sCert != n)
            return;
        sCert.reset();
        answerCertificate(n, button);
    };
    sCert = n;
    card.askCert(p);
    LL_INFOS("RmlUi") << "The login card asks " << n->getName() << LL_ENDL;
    return true;
}

sslogin::TermsDraw SSPanelLoginCard::termsDraw(const LLFloater* floater)
{
    return floater && sTerms.floater.get() == floater ? sTerms.draw : sslogin::TermsDraw::Classic;
}

bool SSPanelLoginCard::termsScroll(const LLFloater* floater, S32 clicks)
{
    if (!floater || sTerms.floater.get() != floater || !sTerms.critical || sTerms.draw != sslogin::TermsDraw::Page)
        return false;
    Card::instance().scrollTerms(clicks);
    return true;
}

void SSPanelLoginCard::holdChrome()
{
    if (sChrome == sslogin::Chrome::Held)
        holdClassicChrome(sslogin::Chrome::Held);
}

void SSPanelLoginCard::released()
{
    ssRmlUiRequestLogin(false);
    sRequested = false;
    sError.clear();
    // (the panel is gone: in world or quitting, the card holds nothing)
    holdClassicChrome(sslogin::chrome(false, false, false, LLStartUp::getStartupState() >= STATE_STARTED, SSNewUI::instance().active()));
    Card::instance().showInput(false, false);
}

// ---- the panel's fields, as the card shows them ----

SSNewUILoginCard::Fields SSPanelLoginCard::fields()
{
    Card::Fields f;
    f.renderer = gSavedSettings.getU32("UIRenderer");
    f.version  = LLVersionInfo::instance().getChannel() + " " + LLVersionInfo::instance().getShortVersion();
    LLPanelLogin* p = panel();
    if (!p)
        return f;
    const std::string grid = LLGridManager::getInstance()->getGrid();
    LLGridManager* gridManager = LLGridManager::getInstance();
    const std::string appDir = gDirUtilp->getOSUserAppDir(), delim = gDirUtilp->getDirDelimiter();
    const bool production = gridManager->isInProductionGrid(), secondLife = gridManager->isSystemGrid();
    const int64_t now = static_cast<int64_t>(LLDate::now().secondsSinceEpoch());
    if (LLComboBox* users = p->findChild<LLComboBox>("username_combo"))
    {
        for (LLScrollListItem* item : users->getAllData())
        {
            if (!item)
                continue;
            Card::Account a;
            a.label = item->getColumn(0) ? item->getColumn(0)->getValue().asString() : std::string();
            // Its cached picture (the last login's), refreshed from the web when missing or stale (Second Life only).
            const std::string userId = item->getValue().asString();
            const std::string png  = sslogin::picturePath(appDir, delim, userId, production, gridManager->getGridId());
            const std::string info = sslogin::pictureInfoPath(appDir, delim, userId, production, gridManager->getGridId());
            const bool hasPicture = !png.empty() && gDirUtilp->fileExists(png);
            if (hasPicture)
                a.picture = imageSource(png);
            if (!info.empty())
            {
                const sslogin::PictureInfo known = SSNewUILoginPicture::readInfo(info);
                if (sslogin::webRefresh(secondLife, known, hasPicture, now))
                    SSNewUILoginPicture::refreshFromWeb(known, png, info, &pictureArrived);
            }
            LLPointer<LLCredential> cred = gSecAPIHandler->loadFromCredentialMap("login_list", grid, item->getValue().asString());
            const LLSD auth = cred.notNull() ? cred->getAuthenticator() : LLSD();
            a.storedPassword = auth.isMap() && auth.has("secret") && !auth["secret"].asString().empty();
            f.accounts.push_back(a);
        }
        f.account = users->getCurrentIndex();
        f.name    = users->getSimple();
        // The chosen account's last screen (saved at its last logout), behind the card.
        if (f.account >= 0)
        {
            const std::string path = sslogin::screenLastPath(gDirUtilp->getOSUserAppDir(), gDirUtilp->getDirDelimiter(),
                                                             users->getSelectedValue().asString(),
                                                             LLGridManager::getInstance()->isInProductionGrid(),
                                                             LLGridManager::getInstance()->getGridId());
            // (prepared once, off the frame: small, blurred in float, dithered; until then the Flow light)
            if (!path.empty() && gDirUtilp->fileExists(path))
            {
                const std::string prepared = SSNewUILoginBackdrop::prepared(path);
                if (!prepared.empty())
                    f.snapshot = imageSource(prepared);
            }
        }
    }
    // The password: the panel's filler of a stored hash (never sent to the card), or what the user typed.
    const LLUICtrl* pass  = p->findChild<LLUICtrl>("password_edit");
    const bool      text  = pass && !pass->getValue().asString().empty();
    f.storedPassword      = text && !p->mPasswordModified;
    f.keepTyped           = text && p->mPasswordModified;
    if (const LLUICtrl* remember = p->findChild<LLUICtrl>("remember_name"))
        f.remember = remember->getValue().asBoolean();
    f.listedAccount         = f.account >= 0;
    f.firstLoginThisInstall = p->mFirstLoginThisInstall;
    // Grid: shown when the panel shows its chooser (ForceShowGrid, or grids of the user's own).
    if (LLComboBox* grids = p->findChild<LLComboBox>("server_combo"))
    {
        f.gridShown = grids->getVisible();
        for (LLScrollListItem* item : grids->getAllData())
            f.grids.push_back(item && item->getColumn(0) ? item->getColumn(0)->getValue().asString() : std::string());
        f.grid = std::max(0, grids->getCurrentIndex());
    }
    // Start at: the panel's list (last location, home, the favourites; not its separators), then a typed region.
    sStartItems.clear();
    if (LLComboBox* starts = p->findChild<LLComboBox>("start_location_combo"))
    {
        const std::vector<LLScrollListItem*> items = starts->getAllData();
        const S32 current = starts->getCurrentIndex();
        for (S32 i = 0; i < S32(items.size()); ++i)
        {
            LLScrollListItem* item = items[size_t(i)];
            if (!item || !item->getEnabled() || !item->getColumn(0))
                continue;
            if (i == current)
                f.start = int(f.starts.size());
            sStartItems.push_back(i);
            f.starts.push_back(item->getColumn(0)->getValue().asString());
        }
        f.starts.push_back(LLTrans::getString("NewUILoginStartRegion"));
        f.regionAllowed = true;
        if (current < 0)
        {
            const std::string typed = starts->getValue().asString();
            if (!typed.empty())
            {
                f.start  = int(f.starts.size()) - 1;
                f.region = typed;
            }
        }
    }
    // Start in VR: where the panel offers it (not while already in VR).
    if (const LLButton* vr = p->findChild<LLButton>("start_vr_btn"))
        f.vrAvailable = vr->getVisible();
    // The first-launch chooser: a fresh install only (an install with accounts, a past login or a UIRenderer set by
    // hand has chosen already).
    LLControlVariable* renderer = gSavedSettings.getControl("UIRenderer");
    const bool rendererSet = renderer && renderer->getValue().asInteger() != renderer->getDefault().asInteger();
    f.chooser = sslogin::chooserShows(gSavedSettings.getBOOL("SLLoginInterfaceChosen"), gSavedSettings.getBOOL("FirstLoginThisInstall"),
                                      !f.accounts.empty(), rendererSet);
    // The title's mark (the logo's three strokes): the dark theme's, or the light one's (ink for the white stroke).
    const bool isLight = SSNewUIKit::isLightTheme(SSNewUIKit::themeFromSetting(gSavedSettings.getU32("UIKitTheme")));
    const std::string mark = gDirUtilp->findSkinnedFilename(LLDir::TEXTURES, isLight
                                                                                 ? "slipstream/login_mark_light.png"
                                                                                 : "slipstream/login_mark.png");
    f.mark = mark.empty() ? std::string() : imageSource(mark);
    // The grid status pill: Second Life's grids only, once the feed answered something it understands.
    const sslogin::GridState gridState = sGridFeed.state;
    if (LLGridManager::getInstance()->isSystemGrid() && gridState != sslogin::GridState::Unknown)
    {
        LLStringUtil::format_map_t args;
        args["[GRID]"]  = LLTrans::getString("NewUILoginStatusGrid");
        args["[STATE]"] = LLTrans::getString(gridState == sslogin::GridState::Online   ? "NewUILoginStatusOnline"
                                             : gridState == sslogin::GridState::Issues ? "NewUILoginStatusIssues"
                                                                                       : "NewUILoginStatusMaintenance");
        f.status   = LLTrans::getString("NewUILoginStatus", args);
        f.statusOk = gridState == sslogin::GridState::Online;
    }
    // The backdrop's dither (a faint noise tile over its gradients and the picture: no 8-bit bands).
    const std::string dither = gDirUtilp->findSkinnedFilename(LLDir::TEXTURES, "slipstream/login_dither.png");
    f.dither = dither.empty() ? std::string() : imageSource(dither);
    if (f.chooser)
    {
        const std::string modern  = gDirUtilp->findSkinnedFilename(LLDir::TEXTURES, "slipstream/login_preview_modern.png");
        const std::string classic = gDirUtilp->findSkinnedFilename(LLDir::TEXTURES, "slipstream/login_preview_classic.png");
        f.previewModern  = modern.empty() ? std::string() : imageSource(modern);
        f.previewClassic = classic.empty() ? std::string() : imageSource(classic);
    }
    return f;
}

// ---- the card's edits, into the panel ----

void SSPanelLoginCard::nameTyped(const std::string& name)
{
    LLPanelLogin* p = panel();
    LLComboBox* users = p ? p->findChild<LLComboBox>("username_combo") : nullptr;
    if (!users)
        return;
    FromCard from;
    // As typed: no saved account selected, no completion (setTextEntry would complete a prefix to a saved name);
    // a saved account's own label still selects it, as the panel's field does.
    users->clear();
    users->setLabel(name);
    LLPanelLogin::onUserNameTextEnty(nullptr); // the panel's own reaction: its password emptied, that name's favourites
}

void SSPanelLoginCard::password(const std::string& typed)
{
    LLPanelLogin* p = panel();
    LLLineEditor* edit = p ? p->findChild<LLLineEditor>("password_edit") : nullptr;
    if (!edit)
        return;
    FromCard from;
    // What the user typed (the card never holds the filler): getFields hashes it, the stored hash is not used.
    edit->setText(typed);
    p->mPasswordModified = true;
    p->mPasswordLength   = static_cast<unsigned int>(typed.length());
    p->updateLoginButtons();
}

void SSPanelLoginCard::accountChosen(int account)
{
    LLPanelLogin* p = panel();
    LLComboBox* users = p ? p->findChild<LLComboBox>("username_combo") : nullptr;
    if (!users)
        return;
    FromCard from;
    if (account >= 0 && users->setCurrentByIndex(account))
        LLPanelLogin::onUserListCommit(nullptr); // its credential: the filler of a stored hash, mPasswordModified off
    else
    {
        users->clear(); // "Add": a new name
        LLPanelLogin::onUserNameTextEnty(nullptr);
    }
}

bool SSPanelLoginCard::remember(bool want)
{
    LLPanelLogin* p = panel();
    LLCheckBoxCtrl* name = p ? p->findChild<LLCheckBoxCtrl>("remember_name") : nullptr;
    if (!name)
        return false;
    FromCard from;
    LLCheckBoxCtrl* pass = p->findChild<LLCheckBoxCtrl>("remember_password");
    const bool passBefore = pass && pass->getValue().asBoolean();
    name->setValue(want);
    LLPanelLogin::onRememberUserCheck(nullptr); // a listed account cannot be un-ticked: it says so (LoginCantRemoveUsername)
    const bool now = name->getValue().asBoolean();
    const sslogin::Remember r = now == want ? (want ? sslogin::Remember::On : sslogin::Remember::Off) : sslogin::Remember::Refused;
    if (pass)
    {
        const bool keep = now && sslogin::rememberPasswordAfter(r, passBefore);
        if (keep != passBefore)
        {
            pass->setValue(keep); // (RememberPassword, as the panel's checkbox writes it)
            LLPanelLogin::onRememberPasswordCheck(nullptr);
        }
        pass->setEnabled(now);
    }
    return now == want;
}

void SSPanelLoginCard::grid(int index)
{
    LLPanelLogin* p = panel();
    LLComboBox* grids = p ? p->findChild<LLComboBox>("server_combo") : nullptr;
    if (!grids || !grids->setCurrentByIndex(index))
        return;
    FromCard from;
    p->onSelectServer(); // as the panel's selector: its accounts, favourites, location and links follow the grid
}

void SSPanelLoginCard::start(int index, const std::string& region)
{
    LLPanelLogin* p = panel();
    LLComboBox* starts = p ? p->findChild<LLComboBox>("start_location_combo") : nullptr;
    if (!starts)
        return;
    FromCard from;
    if (index >= 0 && index < int(sStartItems.size()))
    {
        if (starts->setCurrentByIndex(sStartItems[size_t(index)]))
            p->onLocationSLURL(); // last, home or a favourite: the start SLURL
        return;
    }
    if (sslogin::blank(region))
        return; // (no region typed yet: the start location stays)
    starts->clear();
    starts->setLabel(region);
    p->onLocationSLURL(); // a region by name, as typed into the panel's field
}

void SSPanelLoginCard::forget(int account)
{
    LLPanelLogin* p = panel();
    LLComboBox* users = p ? p->findChild<LLComboBox>("username_combo") : nullptr;
    const std::vector<LLScrollListItem*> items = users ? users->getAllData() : std::vector<LLScrollListItem*>();
    if (account < 0 || account >= int(items.size()) || !items[size_t(account)])
        return;
    // The existing path: the Forget window with this account chosen (its confirmation, its "delete data"); closing
    // it refreshes the panel's list, and the card's with it (resetFields).
    LLFloaterReg::showInstance("forget_username", LLSD(items[size_t(account)]->getValue().asString()));
}

void SSPanelLoginCard::logIn(uint32_t renderer)
{
    sError.clear();
    // The panel's own Log in: its checks (a grid, a name, a password, the credential type) and login_callback.
    LLPanelLogin::onClickConnect(true);
    if (LLStartUp::getStartupState() != STATE_LOGIN_CLEANUP)
        return; // not started (a notice said why): the choice waits for the next Log in
    // The interface chosen on the card: saved for later launches, and this session's from the next frame.
    gSavedSettings.setU32("UIRenderer", renderer);
    ssRmlUiSetMode(renderer);
}

void SSPanelLoginCard::chose(uint32_t renderer)
{
    // Saved at once (Task 2 saves again at Log in): quitting now still keeps the choice, and the chooser never
    // comes back. The session's mode switches at Log in, as the segmented control's does.
    gSavedSettings.setU32("UIRenderer", renderer);
    gSavedSettings.setBOOL("SLLoginInterfaceChosen", true);
    // (the first-run choice follows as the card's step: sync, sslogin::welcomeNow)
}

bool SSPanelLoginCard::quitFade()
{
    if (sQuitAt >= 0.0)
        return true; // (already fading)
    if (surface() != sslogin::Surface::Card || !Card::instance().running() || !ssRmlUiLoginDrawn())
        return false;
    sQuitAt = LLTimer::getTotalSeconds();
    return true;
}

bool SSPanelLoginCard::welcomeWaits()
{
    // The card will ask the first-run choice as its step (after L1, if L1 shows): the window waits.
    sWelcomeWaiting = sslogin::welcomeWaits(surface() == sslogin::Surface::Card, SLFloaterFirstRun::firstRunDue());
    return sWelcomeWaiting;
}

SSNewUILoginCard::Bridge SSPanelLoginCard::bridge()
{
    Card::Bridge b;
    b.fields        = &SSPanelLoginCard::fields;
    b.accountChosen = &SSPanelLoginCard::accountChosen;
    b.nameTyped     = &SSPanelLoginCard::nameTyped;
    b.password      = [](const std::string& typed, bool modified) { if (modified) SSPanelLoginCard::password(typed); };
    b.remember      = &SSPanelLoginCard::remember;
    b.grid          = &SSPanelLoginCard::grid;
    b.start         = &SSPanelLoginCard::start;
    b.vr            = []()
    {
        LLPanelLogin* p = panel();
        if (LLButton* vr = p ? p->findChild<LLButton>("start_vr_btn") : nullptr; vr && vr->getVisible())
            vr->onCommit(); // the classic button: relaunch with --vr
    };
    b.logIn          = &SSPanelLoginCard::logIn;
    b.chose          = &SSPanelLoginCard::chose;
    b.forget         = &SSPanelLoginCard::forget;
    b.createAccount  = []() { LLPanelLogin::onClickSignUp(nullptr); };
    b.forgotPassword = []() { LLPanelLogin::onClickForgotPassword(nullptr); };
    b.manageGrids    = []() { LLFloaterReg::showInstance("grid_manager"); };
    b.quit           = []() { LLAppViewer::instance()->userQuit(); }; // as the login menu's Quit (File.Quit)
    b.cancel         = []() { LLStartUp::requestLoginCancel(); }; // L7: back to the login screen while it can, Quit after
    // the status page in the browser (the confirm as for any external link): the incident under way, else the site
    b.openStatus     = []() { LLWeb::loadURLExternal(sslogin::statusLink(sGridFeed, gSavedSettings.getString("GridStatusRSS"))); };
    // L6: the grids, as the classic grid manager keeps them (LLGridManager; Add through LLGridInfo)
    b.gridRows = []()
    {
        std::vector<SSNewUILoginCard::GridRow> rows;
        LLGridManager* grids = LLGridManager::getInstance();
        for (const auto& [id, label] : grids->getKnownGrids())
        {
            std::vector<std::string> uris;
            grids->getLoginURIs(id, uris);
            SSNewUILoginCard::GridRow r;
            r.id        = id;
            r.name      = label;
            r.uri       = uris.empty() ? std::string() : uris.front();
            r.current   = id == grids->getGrid();
            r.removable = sslogin::gridRemovable(grids->isSystemGrid(id), r.current, LLPanelLogin::isShown());
            rows.push_back(r);
        }
        return rows;
    };
    b.pickGrid = [](const std::string& id) { LLPanelLogin::selectGrid(id); dirty(); };
    b.removeGrid = [](const std::string& id)
    {
        LLGridManager* grids = LLGridManager::getInstance();
        if (!sslogin::gridRemovable(grids->isSystemGrid(id), id == grids->getGrid(), LLPanelLogin::isShown()))
            return;
        const bool wasCurrent = id == grids->getGrid();
        grids->removeGrid(id);
        if (wasCurrent)
            LLPanelLogin::selectGrid(grids->getGrid()); // (removeGrid fell back to Second Life)
        dirty();
    };
    b.addGrid = [](const std::string& uri, std::function<void(bool, const std::string&)> done)
    {
        LLGridInfo::addGridFromURI(uri, [done](bool ok, const std::string& grid, const std::string& message)
        {
            std::string text = message;
            if (ok)
            {
                if (LLPanelLogin::isShown())
                    LLPanelLogin::selectGrid(grid); // a freshly added grid becomes the selected one, as in the classic window
                LLStringUtil::format_map_t args;
                args["[GRID]"] = LLGridManager::getInstance()->getGridLabel(grid);
                if (text.empty())
                    text = LLTrans::getString("GridManagerAdded", args);
                dirty();
            }
            if (done)
                done(ok, text);
        });
    };
    b.menu           = &SSNewUILoginMenu::items;
    b.menuPick       = &SSNewUILoginMenu::pick;
    return b;
}
