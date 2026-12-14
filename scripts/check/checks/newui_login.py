"""The login card (#703, login card task 2): the card's rules, tested on the host.

Compiles scripts/check/test_newui_login.cpp with the host C++ compiler and runs it: which surface shows (the card,
or the classic panel when the RmlUi host cannot run or the card's document never came up), what the card shows per
state (saved-account chips, the Options fold, Grid, Start in VR), the local errors (name first, then password), the
password and its stored-hash filler (never sent, never shown, replaced by typing), Remember me (a listed account
cannot be un-remembered), the Modern/Classic choice and UIRenderer, and the backdrop (the last screen with its
shade, drift and parallax, the Flow light; Classic the same, standing still; reduce motion stops it, an unfocused window
pauses it).

Source rules:
  CARD   the controller gates Show and the password write on sslogin (canShow, sendTyped through notice / the
         Bridge), checks the fields with sslogin::check before Log in, and hands Log in the renderer from
         sslogin::rendererFor. A saved account with a stored password is one button (sslogin::oneButton, failures
         by sslogin::failedFor, the password after one by sslogin::afterFailure); the title shows the mark PNG.
  HOST   the host starts the card while the login reason holds and stops it when it goes; poison forgets it with
         no RmlUi call (release, through releaseOverlays); close() stops it before the session ends; a card that
         did not come up is not retried (ssRmlUiLoginBroken); the drift follows UIReduceMotion.
  INPUT  the card's own view marks the RmlUi layer where it is drawn (in login_panel_holder: above the panel, below
         dialogs) and starts password text input (no IME) for the password (sslogin::fieldInput).
  BRIDGE (sspanellogincard.cpp) the surface comes from sslogin (panelSeen, cardFailed, surface) and the host's login
         reason follows it (wantsHost); the panel is shown only as the fallback; the card's typed password reaches
         the panel only as typed (mPasswordModified); Log in saves UIRenderer and switches the mode only once the
         panel's own onClickConnect started the login.
  CHROME (sspanellogincard.cpp, ssnewui.cpp) while the card shows (L2..L7 and its fade into the world) no classic chrome
         shows in any mode: sync holds the toolbars' holder, the top row and the mini location bar as sslogin::chrome
         says, and gives back only what it hid (released() too); in Modern in world the new interface takes its part in
         the same step (SSNewUI::takeClassicChrome: the toolbars, the nav bar, the menus' row), so no frame of it shows;
         what initWorldUI shows under the card is held again at once (SSPanelLoginCard::holdChrome).
  PANEL  the panel's default keyboard focus and giveFocus go to the card while it shows (a hidden panel never takes
         the keys); closePanel lets the host's login reason go.
  START  idle_startup keeps the card in step every frame of the startup (and once more at STATE_STARTED, which lets
         the login reason go in world); a failed login's message reaches the card; STATE_STARTED asks for the
         account's picture.
  PICTURE (ssnewuiloginpicture.cpp, task 3) in world the cache follows sslogin::pictureStep (written when it
         changed) at sslogin::pictureCrop's size; the web refresh runs only in a coroutine, its requests suspend and
         time out, and a page it does not understand keeps the cache. In world it makes the properties processor,
         asks as sslogin::profileAsk says (again by profileAskAgain), fetches at BOOST_PREVIEW and warns once per failure.
  STATUS the grid status pill reads every entry's latest update (sslogin::readGridFeed); a click opens
         sslogin::statusLink in the browser, never the classic grid status floater.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-login"
STAGE = "source"
DESCRIPTION = "the login card's rules: surface, fields per state, errors, password filler, remember, choice, backdrop"
GUARDS = ("A stored password's filler sent or shown as the password; a listed account un-remembered; nobody able to "
          "log in when the RmlUi host cannot run; the backdrop not telling Modern from Classic.")

import re

HEADER = "indra/newview/ssnewuilogin.h"
CARD = "indra/newview/ssnewuilogincard.cpp"
HOST = "indra/newview/ssrmluihost.cpp"
HOST_H = "indra/newview/ssrmluihost.h"
BRIDGE = "indra/newview/sspanellogincard.cpp"
PANEL = "indra/newview/llpanellogin.cpp"
STARTUP = "indra/newview/llstartup.cpp"
TEST = "scripts/check/test_newui_login.cpp"
PICTURE = "indra/newview/ssnewuiloginpicture.cpp"
DOCS = "indra/newview/ssnewuilogindocs.h"
MARK = "indra/newview/skins/default/textures/slipstream/login_mark.png"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return re.sub(r"//[^\n]*", "", f.read())
    except OSError:
        return ""


def _function(text, signature):
    start = text.find(signature)
    if start < 0:
        return ""
    opening = text.find("{", start)
    depth, end = 1, opening + 1
    while depth and end < len(text):
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


def source_rules(ctx):
    bad = []
    card = _read(ctx, CARD)
    if "sslogin::canShow(" not in card:
        bad.append("CARD: Show must follow sslogin::canShow (never the stored filler)")
    if "sslogin::typedInto(" not in _function(card, "void notice(State* s)"):
        bad.append("CARD: a typed password must go through sslogin::typedInto (notice)")
    submit = _function(card, "void SSNewUILoginCard::submit()")
    if "sslogin::check(" not in submit or "sslogin::rendererFor(" not in submit:
        bad.append("CARD: Log in must check the fields (sslogin::check) and pass sslogin::rendererFor's renderer")
    host = _read(ctx, HOST)
    docs = _function(host, "bool documents()")
    if not re.search(r"loginRequested\s*&&\s*!loginShown\s*&&\s*!loginBroken", docs) or "SSNewUILoginCard::instance().start(" not in docs:
        bad.append("HOST: documents() must start the card while the login reason holds, once (loginBroken: not retried)")
    if "SSNewUILoginCard::instance().stop()" not in docs:
        bad.append("HOST: documents() must stop the card when the login reason goes")
    if "SSNewUILoginCard::instance().release()" not in _function(host, "static void releaseOverlays() noexcept"):
        bad.append("HOST: releaseOverlays (poison) must forget the card with no RmlUi call (release)")
    close = _function(host, "void close() noexcept")
    if close.find("SSNewUILoginCard::instance().stop()") < 0 or close.find("SSNewUILoginCard::instance().stop()") > close.find("Rml::Shutdown"):
        bad.append("HOST: close() must stop the card before the RmlUi session ends")
    if not re.search(r'LLCachedControl<bool>\s+reduceMotion\(gSavedSettings,\s*"UIReduceMotion"', host) or \
            not re.search(r"SSNewUILoginCard::instance\(\)\.sync\([^;]*reduceMotion", host):
        bad.append("HOST: the card's drift must follow the UIReduceMotion setting")
    if "bool ssRmlUiLoginBroken() noexcept" not in _read(ctx, HOST_H):
        bad.append("HOST: %s must declare ssRmlUiLoginBroken" % HOST_H)
    if "sslogin::sendTyped(" not in _function(card, "void notice(State* s)"):
        bad.append("CARD: the typed password goes to the panel only through sslogin::sendTyped (notice)")
    derive = _function(card, "void derive(State* s)")
    if "sslogin::oneButton(" not in derive or "sslogin::failedFor(" not in derive:
        bad.append("CARD: the fields show as sslogin::oneButton says (a saved account with a stored password is one button; "
                   "a failure is the account's by sslogin::failedFor)")
    if "sslogin::afterFailure(" not in _function(card, "void SSNewUILoginCard::setError("):
        bad.append("CARD: a failed login empties the password as sslogin::afterFailure says (a stored filler stays the panel's)")
    if not os.path.exists(ctx.path(MARK)) or "slipstream/login_mark.png" not in _read(ctx, BRIDGE) or 'data-attr-src="markSrc"' not in \
            _read(ctx, DOCS):
        bad.append("CARD: the title's mark is %s (shipped with the textures), named by the bridge and shown by the document" % MARK)

    draw = _function(card, "void draw() override")
    if "markLayer()" not in draw or "slUIMarkExternalLayer()" not in _function(card, "void markLayer()"):
        bad.append("INPUT: the card's view must mark the RmlUi layer where it is drawn (draw -> markLayer -> slUIMarkExternalLayer)")
    ime = _function(card, "void applyIme()")
    if "sslogin::fieldInput(" not in ime or "ETextInputMode::Password" not in ime or "allowLanguageTextInput" in ime:
        bad.append("INPUT: the window's text input must follow sslogin::fieldInput (password text input for the password, "
                   "never text input off: with none the window passes bare keys)")

    bridge = _read(ctx, BRIDGE)
    if not bridge:
        bad.append("BRIDGE: %s is missing" % BRIDGE)
    else:
        surf = _function(bridge, "sslogin::Surface SSPanelLoginCard::surface()")
        for need in ("sslogin::panelSeen(", "sslogin::surface(", "ssRmlUiLoginUsable()", "ssRmlUiLoginBroken()"):
            if need not in surf:
                bad.append("BRIDGE: surface() must decide with %s" % need)
        sync = _function(bridge, "void SSPanelLoginCard::sync()")
        if "sslogin::cardFailed(" not in sync:
            bad.append("BRIDGE: sync must give up on a card that does not come up (sslogin::cardFailed)")
        if "ssRmlUiRequestLogin(sslogin::wantsHost(" not in sync:
            bad.append("BRIDGE: syncCard must hold the host's login reason exactly while the card shows (sslogin::wantsHost)")
        if "setVisible(" not in sync or "Surface::Classic" not in sync:
            bad.append("BRIDGE: syncCard must show the classic panel as the fallback (Surface::Classic) and hide it for the card")
        hold = _function(bridge, "void holdClassicChrome(sslogin::Chrome chrome)")
        for need in ('"toolbar_view_holder"', '"status_bar_container"', '"topinfo_bar_container"'):
            if need not in bridge:
                bad.append("CHROME: the card holds %s while it shows" % need)
        if not re.search(r"else if \(!hold && h\.hidden\)", hold) or "SSNewUI::instance().takeClassicChrome()" not in hold or \
                "Chrome::NewUI" not in hold:
            bad.append("CHROME: holdClassicChrome gives back only what the card hid, to the new interface in the same step in Modern")
        if "holdClassicChrome(sslogin::chrome(" not in sync or "holdClassicChrome(sslogin::chrome(" not in _function(bridge, "void SSPanelLoginCard::released()"):
            bad.append("CHROME: sync and released() hold or give back the classic chrome as sslogin::chrome says")
        startup = _read(ctx, STARTUP)
        world_ui = startup.find("gViewerWindow->initWorldUI();")
        if world_ui < 0 or "SSPanelLoginCard::holdChrome();" not in startup[world_ui:world_ui + 200]:
            bad.append("CHROME: right after initWorldUI the card holds the chrome it showed again (SSPanelLoginCard::holdChrome)")
        take = _function(_read(ctx, "indra/newview/ssnewui.cpp"), "void SSNewUI::takeClassicChrome()")
        if not re.search(r"inWorld\(\)", take) or "hideClassicChrome(s, true)" not in take or "s->chromeTaken = true" not in take or \
                "SSNewUIMenus::hideClassicRow(true)" not in take:
            bad.append("CHROME: SSNewUI::takeClassicChrome takes the toolbars, the nav bar and the menus' row, in world only")
        pw = _function(bridge, "void SSPanelLoginCard::password(")
        if "mPasswordModified = true" not in pw or "password_edit" not in pw:
            bad.append("BRIDGE: the card's typed password must reach password_edit as typed (mPasswordModified)")
        login = _function(bridge, "void SSPanelLoginCard::logIn(")
        connect, saved, switched = login.find("onClickConnect("), login.find('setU32("UIRenderer"'), login.find("ssRmlUiSetMode(")
        if connect < 0 or saved < 0 or switched < 0 or not (connect < saved and connect < switched) or "STATE_LOGIN_CLEANUP" not in login:
            bad.append("BRIDGE: Log in must save UIRenderer and call ssRmlUiSetMode only after onClickConnect started the login")

    panel = _read(ctx, PANEL)
    show = _function(panel, "void LLPanelLogin::show(")
    if "cardShows()" not in show or show.find("cardShows()") > show.find("setDefaultKeyboardFocus("):
        bad.append("PANEL: show() must not make the hidden panel the default keyboard focus while the card shows")
    if "cardShows()" not in _function(panel, "void LLPanelLogin::giveFocus()"):
        bad.append("PANEL: giveFocus must give the keys to the card while it shows")
    if "ssRmlUiRequestLogin(false)" not in _function(panel, "void LLPanelLogin::closePanel()"):
        bad.append("PANEL: closePanel must let the host's login reason go")
    # The filler and the typed flag go together: a filler marked as typed sent md5(filler), a password the grid
    # refuses ("key"), after the card's Cancel brought the login screen back with the last attempt's credential.
    set_fields = _function(panel, "void LLPanelLogin::setFields(")
    filler = set_fields.find("LOGIN_PASSWORD_FILLER")
    if filler < 0 or "mPasswordModified    = false" not in set_fields[filler:] or "mFillerAuthenticator = authenticator" not in set_fields:
        bad.append("PANEL: setFields must mark the stored-hash filler as not typed (mPasswordModified false) and keep its hash")
    if "self->mFillerAuthenticator" not in _function(panel, "void LLPanelLogin::getFields("):
        bad.append("PANEL: getFields must send the hash the filler stands for (mFillerAuthenticator), never the filler's own")

    start = _read(ctx, STARTUP)
    idle = _function(start, "bool idle_startup()")
    if "LLPanelLogin::syncCard()" not in idle:
        bad.append("START: idle_startup must keep the login card in step (LLPanelLogin::syncCard)")
    started = idle.find("setStartupState( STATE_STARTED )")
    if started < 0 or "LLPanelLogin::syncCard()" not in idle[started:started + 400]:
        bad.append("START: reaching STATE_STARTED must sync the card once more (the login reason goes in world)")
    if "LLPanelLogin::setCardError(" not in _function(start, "void transition_back_to_login_panel(const std::string& emsg)\n{"):
        bad.append("START: a failed login's message must reach the card (LLPanelLogin::setCardError)")
    bad += picture_rules(ctx, idle)
    bad += host_start_rules(ctx)
    return bad


SLOTS = "indra/newview/vkgfx/ssrmluibindlessvk.cpp"
WORLD = "indra/newview/vkgfx/llcleanrenderervk.cpp"
WORLD_H = "indra/newview/vkgfx/llcleanrenderervk.h"


def host_start_rules(ctx):
    """2026-11-29 (owner's test: the card never started). Before login the world renderer's texture table still held
    init's prototype checker textures with no key entries; the UI's slot reservation refused on that, so the RmlUi
    backend's first image failed and the host retried every 5 s without a word. The UI's reservation seeds the table
    itself (the same seeding the in-world texture pass does), and every silent host failure is said once a reason."""
    bad = []
    slots = _read(ctx, SLOTS)
    reserve = _function(slots, "LLCleanRendererVK::reserveUITexture(")
    seed, refuse = reserve.find("seedTextureSlots()"), reserve.rfind("mVkTexKey.size() != mTextures.size()")
    if seed < 0 or (refuse >= 0 and refuse < seed) or "mTexPass == 0" not in reserve[:seed]:
        bad.append("SLOTS: reserveUITexture must seed the texture table (seedTextureSlots) before the texture pass's first run "
                   "(mTexPass == 0) and before refusing on it: before login nothing else does, and the interface (the login "
                   "card) never starts")
    if "seedTextureSlots()" not in _function(_read(ctx, WORLD), "uint32_t LLCleanRendererVK::uploadRealMaterialTextures("):
        bad.append("SLOTS: the world's texture pass must seed the table through the same seedTextureSlots")
    if "void seedTextureSlots()" not in _read(ctx, WORLD_H):
        bad.append("SLOTS: %s must declare seedTextureSlots" % WORLD_H)
    host = _read(ctx, HOST)
    record = _function(host, "void record(const VkUISurfaceTarget& target) noexcept")
    for need, what in (('failed("create"', "a backend / context that could not be created"),
                       ('failed("documents"', "documents() that failed (with its phase)")):
        if need not in record:
            bad.append("HOST: record() must say %s once (failed(...)), not retry in silence" % what)
    if "SSRmlUiVK::createFailure()" not in _function(host, "bool create(VkDeviceContext& device"):
        bad.append("HOST: create() must say why the backend was not made (SSRmlUiVK::createFailure)")
    if not re.search(r'failed\("recorder"', _function(host, "void ssRmlUiTick() noexcept")):
        bad.append("HOST: ssRmlUiTick must say once when the UI recorder could not be installed")
    bad += queue_rules(ctx)
    bad += launch_rules(ctx)
    bad += menu_rules(ctx)
    bad += backdrop_rules(ctx)
    bad += fold_rules(ctx)
    bad += progress_rules(ctx)
    bad += code_rules(ctx)
    bad += error_rules(ctx)
    bad += grid_rules(ctx)
    bad += dim_rules(ctx)
    bad += status_rules(ctx)
    bad += welcome_rules(ctx)
    bad += small_rules(ctx)
    bad += edge_rules(ctx)
    bad += cert_rules(ctx)
    bad += terms_rules(ctx)
    return bad


STRINGS = "indra/newview/skins/default/xui/en/strings.xml"
TOS = "indra/newview/llfloatertos.cpp"
CERT_SITES = ("TrustCertificateError", "GeneralCertificateError", "GeneralCertificateErrorShort")
# the classic dialog's wording (notifications.xml), word for word in the card's strings
CERT_WORDING = {"NewUILoginCertUnknownCA": "The certification authority for this server is not known.",
                "NewUILoginCertNoConnect": "Could not connect to the server.",
                "NewUILoginCertQuestion": "Would you like to trust this authority?",
                "NewUILoginCertInfo": "Certificate Information",
                "NewUILoginCertSubject": "SubjectName", "NewUILoginCertIssuer": "IssuerName",
                "NewUILoginCertValidFrom": "Valid From", "NewUILoginCertValidTo": "Valid To",
                "NewUILoginCertMd5": "MD5 Fingerprint", "NewUILoginCertSha1": "SHA1 Fingerprint",
                "NewUILoginCertKeyUsage": "Key Usage", "NewUILoginCertExtKeyUsage": "Extended Key Usage",
                "NewUILoginCertKeyId": "Subject Key Identifier"}


def cert_rules(ctx):
    """Task 5 (owner): a certificate prompt at login (TrustCertificateError, GeneralCertificateError(Short)) is a card
    step when the card owns the login: the same LLNotification, never shown classic, answered by the card with the
    form's own button (getResponseTemplate + that button's name + respond, as the classic alert's button does), so
    trust_cert_done / general_cert_done run unchanged. Enter and Escape answer the safe choice (never Trust, which is the
    classic dialog's default button). Without the card, or if the card goes while it asks, the classic dialog."""
    bad = []
    startup = _read(ctx, STARTUP)
    for name in CERT_SITES:
        if 'LLNotificationsUtil::add("%s"' % name in startup:
            bad.append("CERT: llstartup must raise %s through cert_prompt (the card's step, else the classic dialog)" % name)
        if 'cert_prompt("%s"' % name not in startup:
            bad.append("CERT: llstartup must raise %s through cert_prompt" % name)
    prompt = _function(startup[max(startup.rfind("void cert_prompt("), 0):], "void cert_prompt(") # (the definition, not the declaration)
    ask, classic = prompt.find("SSPanelLoginCard::askCertificate("), prompt.find("LLNotifications::instance().add(")
    if ask < 0 or classic < 0 or ask > classic:
        bad.append("CERT: cert_prompt must offer the notification to the card (askCertificate) before adding it classic")
    if not re.search(r"OPT_TRUST_CERT\s*=\s*0\s*;", startup) or not re.search(r"OPT_CANCEL_TRUST\s*=\s*1\s*;", startup):
        bad.append("CERT: trust_cert_done's options moved (OPT_TRUST_CERT 0, OPT_CANCEL_TRUST 1): the card's mapping test pins them")
    bridge = _read(ctx, BRIDGE)
    asked = _function(bridge, "bool SSPanelLoginCard::askCertificate(")
    for need in ("sslogin::certKind(", "sslogin::certChoices(", "ownsLogin()"):
        if need not in asked:
            bad.append("CERT: askCertificate must use %s" % need)
    answer = _function(bridge, "void answerCertificate(")
    for need in ("getResponseTemplate()", "respond("):
        if need not in answer:
            bad.append("CERT: the card answers the notification as the classic button does (%s)" % need)
    if "respondWithDefault" in bridge:
        bad.append("CERT: never respondWithDefault (the classic default button is Trust)")
    if "LLNotifications::instance().add(" not in _function(bridge, "void certToClassic("):
        bad.append("CERT: a certificate the card was asking goes back to the classic dialog if the card goes (certToClassic)")
    if "certToClassic(" not in _function(bridge, "void SSPanelLoginCard::sync()"):
        bad.append("CERT: the bridge's sync hands a pending certificate back to the classic dialog when the card is not up")
    card = _read(ctx, CARD)
    for fn in ("void SSNewUILoginCard::submit()", "bool SSNewUILoginCard::backFromStep()"):
        if "sslogin::certKeyChoice(" not in _function(card, fn) and "certKey" not in _function(card, fn) and "certEsc" not in _function(card, fn):
            bad.append("CERT: %s must answer the step's own key choice while a certificate shows (certKey / certEsc)" % fn)
    if "s->certEsc    = s->certKey" not in _function(card, "void SSNewUILoginCard::askCert("):
        bad.append("CERT: a certificate's Escape is its Enter choice, the safe one (askCert)")
    if "sslogin::quitAsk(" not in _function(card, "bool SSNewUILoginCard::askQuit("):
        bad.append("QUIT: the login card's quit question is laid out by sslogin::quitAsk")
    viewer = _read(ctx, "indra/newview/llappviewer.cpp")
    if "askQuit(" not in _function(viewer, "void LLAppViewer::userQuit()") or 'getIgnored("ConfirmQuit")' not in _function(viewer, "void LLAppViewer::userQuit()"):
        bad.append("QUIT: userQuit asks the login card first (unless Confirm before I quit is off), else the classic ConfirmQuit")
    if "sslogin::certKeyChoice(" not in card:
        bad.append("CERT: the card's Enter / Escape choice is sslogin::certKeyChoice")
    docs = _read(ctx, DOCS)
    if 'data-if="cert"' not in docs or 'data-for="c : certChoices"' not in docs:
        bad.append("CERT: the document needs the certificate step (data-if=cert, its choices)")
    strings = _read(ctx, STRINGS)
    for key, text in CERT_WORDING.items():
        if '<string name="%s">%s</string>' % (key, text) not in strings:
            bad.append("CERT: strings.xml needs %s with the classic wording (%s)" % (key, text))
    return bad


def terms_rules(ctx):
    """Task 5 (owner): the terms of service and critical messages (message_tos, message_critical) in a kit window over
    the dimmed card. LLFloaterTOS stays the model and keeps every control: the card draws the frame, the heading, the
    agreement and the buttons where the floater's own (undrawn) controls take the clicks and keys, and the floater draws
    only its page (the browser) in the window's page area. The responses are the floater's own (Continue: true, Cancel:
    false and MustAgreeToLogIn), the agreement gate its own; the header's close is its Cancel."""
    bad = []
    tos = _read(ctx, TOS)
    draw = _function(tos, "void LLFloaterTOS::draw()")
    gate, classic = draw.find("SSPanelLoginCard::termsDraw("), draw.find("LLModalDialog::draw()")
    if gate < 0 or classic < 0 or gate > classic:
        bad.append("TERMS: LLFloaterTOS::draw asks the card (termsDraw) before drawing classic")
    if "LLEventPumps::instance().obtain(self->mReplyPumpName).post(LLSD(true))" not in _function(tos, "void LLFloaterTOS::onContinue("):
        bad.append("TERMS: Continue's response changed (it posts true to the reply pump)")
    cancel = _function(tos, "void LLFloaterTOS::onCancel(")
    if "post(LLSD(false))" not in cancel or '"MustAgreeToLogIn"' not in cancel:
        bad.append("TERMS: Cancel's response changed (MustAgreeToLogIn, then false to the reply pump)")
    if 'getChildView("Continue")->setEnabled(agree)' not in _function(tos, "void LLFloaterTOS::updateAgree("):
        bad.append("TERMS: the agreement gate changed (Continue follows the checkbox)")
    if "updateAgreeEnabled(true)" not in _function(tos, "void LLFloaterTOS::handleMediaEvent("):
        bad.append("TERMS: the checkbox is enabled once the page loaded (handleMediaEvent)")
    bridge = _read(ctx, BRIDGE)
    terms = _function(bridge, "void syncTerms(")
    for need in ("sslogin::termsDraw(", "placeAt(", '"message_tos"', '"message_critical"', "setTerms("):
        if need not in terms:
            bad.append("TERMS: the bridge's syncTerms must use %s" % need)
    if "sslogin::toBottomLeft(" not in _function(bridge, "void placeAt("):
        bad.append("TERMS: placeAt puts a control at the card's rect through sslogin::toBottomLeft")
    if "LLFloaterTOS::onCancel(" not in bridge or "sslogin::termsClose(" not in bridge:
        bad.append("TERMS: the header's close is the floater's own Cancel (LLFloaterTOS::onCancel, sslogin::termsClose)")
    if "mReplyPumpName" in bridge or "LLEventPumps" in bridge:
        bad.append("TERMS: the card never answers the terms itself (only the floater's own controls post to its pump)")
    if "syncTerms(" not in _function(bridge, "void SSPanelLoginCard::sync()"):
        bad.append("TERMS: the bridge's sync places the kit window every frame (syncTerms)")
    docs = _read(ctx, DOCS)
    for need in ('id="twin"', 'id="tpage"', 'id="tagree"', 'id="tgo"', 'id="tcancel"', 'id="tclose"', 'class="whead"'):
        if need not in docs:
            bad.append("TERMS: the document needs the kit window (%s)" % need)
    return bad


def edge_rules(ctx):
    """Task 4 item 12: quitting from the card fades it out first (requestQuit defers forceQuit at the login screen while
    the card fades, sslogin::quitFade / quitDone); every pane change fades in (one pane clock)."""
    bad = []
    app = _function(_read(ctx, APPVIEWER), "void LLAppViewer::requestQuit()")
    if "SSPanelLoginCard::quitFade()" not in app or app.find("SSPanelLoginCard::quitFade()") > app.find("forceQuit();"):
        bad.append("EDGES: requestQuit must let the login card fade out before it quits (SSPanelLoginCard::quitFade)")
    sync = _function(_read(ctx, BRIDGE), "void SSPanelLoginCard::sync()")
    if "sslogin::quitFade(" not in sync or "sslogin::quitDone(" not in sync or "forceQuit()" not in sync:
        bad.append("EDGES: the bridge fades the card for a quit and then quits (sslogin::quitFade / quitDone, forceQuit)")
    docs = _read(ctx, DOCS)
    if not re.search(r"#card \.pane \{[^}]*loginPaneIn", docs):
        bad.append("EDGES: every card pane fades in (#card .pane animation loginPaneIn)")
    return bad


def small_rules(ctx):
    """Task 4 item 11: nothing clips at any state on small screens (1280x720 at UI scale 1 to 2): the card's middle
    scrolls (#centre overflow-y auto around #cwrap, at least the window's height, the card centred in it, clear of the
    corners)."""
    bad = []
    docs = _read(ctx, DOCS)
    centre = re.search(r"#centre \{[^}]*\}", docs)
    wrap = re.search(r"#cwrap \{[^}]*\}", docs)
    if not centre or "overflow-y: auto" not in centre.group(0):
        bad.append("SMALL: #centre must scroll (overflow-y: auto)")
    if not wrap or "min-height: 100%" not in wrap.group(0) or 'id="cwrap"' not in docs:
        bad.append("SMALL: #cwrap (min-height 100%) centres the card inside the scrolling #centre")
    return bad


FIRSTRUN = "indra/newview/slfloaterfirstrun.cpp"
FIRSTRUN_XML = "indra/newview/skins/default/xui/en/floater_sl_first_run.xml"
PREFS = "indra/newview/llfloaterpreference.cpp"
PREFS_XML = "indra/newview/skins/default/xui/en/panel_preferences_advanced.xml"
VIEWER_NAMES = ("Firestorm", "Alchemy", "Black Dragon", "BlackDragon")


def welcome_rules(ctx):
    """Task 5 (owner): the first-run choice ("Coming from another viewer?") is a card step after L1 when the card shows:
    the window's own choices, words and detection (a found viewer tagged and chosen first, sslogin::welcomePreselect),
    the import switch by the window's rule (sslogin::welcomeImport, which the window asks too), and Continue through the
    window's own path (SLFloaterFirstRun::continueWith). Without the card, the classic window. "Put back how it was"
    moves to Settings (Back up and restore). The card names no viewer: the names stay in the window's own strings."""
    bad = []
    start = _read(ctx, STARTUP)
    at = start.find("SLFloaterFirstRun::showIfFirstRun();")
    if at < 0 or "SSPanelLoginCard::welcomeWaits()" not in start[max(0, at - 300):at]:
        bad.append("WELCOME: the login screen's window waits while the card will ask (SSPanelLoginCard::welcomeWaits)")
    bridge = _read(ctx, BRIDGE)
    if "sslogin::welcomeWaits(" not in _function(bridge, "bool SSPanelLoginCard::welcomeWaits(") or \
            "SLFloaterFirstRun::firstRunDue()" not in _function(bridge, "bool SSPanelLoginCard::welcomeWaits("):
        bad.append("WELCOME: welcomeWaits asks sslogin::welcomeWaits with the window's own rule (SLFloaterFirstRun::firstRunDue)")
    sync = _function(bridge, "void SSPanelLoginCard::sync()")
    for need in ("sslogin::welcomeNow(", "SLFloaterFirstRun::showIfFirstRun()"):
        if need not in sync:
            bad.append("WELCOME: the bridge's sync opens the step when due (welcomeNow) or the window for the classic panel (%s)" % need)
    if "SLFloaterFirstRun::showIfFirstRun()" in _function(bridge, "void SSPanelLoginCard::chose("):
        bad.append("WELCOME: answering L1 no longer opens the window (the card's step follows)")
    ask = _function(bridge, "void askWelcome(")
    for need in ("SLFloaterFirstRun::markShown()", "choices()", "sslogin::welcomePreselect(", "continueWith(", "openHelp("):
        if need not in ask:
            bad.append("WELCOME: askWelcome must use the window's own %s" % need)
    if "sslogin::welcomeImport(" not in _function(_read(ctx, FIRSTRUN), "bool SLFloaterFirstRun::importOffered("):
        bad.append("WELCOME: the window's import rule is sslogin::welcomeImport (the step asks the same)")
    if "continueWith(" not in _function(_read(ctx, FIRSTRUN), "void SLFloaterFirstRun::onContinue("):
        bad.append("WELCOME: the window's Continue goes through continueWith (the step's path)")
    card = _read(ctx, CARD)
    if "sslogin::welcomeImport(" not in card or "sslogin::paneHeight(" not in card:
        bad.append("WELCOME: the card shows the import switch by sslogin::welcomeImport and animates its height (sslogin::paneHeight)")
    docs = _read(ctx, DOCS)
    for need in ('data-if="welcome', 'data-for="w : wTiles"', 'data-style-height="panesH"'):
        if need not in docs:
            bad.append("WELCOME: the document needs the step (%s)" % need)
    if 'name="undo_btn"' in _read(ctx, FIRSTRUN_XML):
        bad.append("WELCOME: Put back how it was moved to Settings (not in the window)")
    if 'name="first_run_undo"' not in _read(ctx, PREFS_XML) or 'function="Pref.FirstRunUndo"' not in _read(ctx, PREFS_XML):
        bad.append("WELCOME: Settings needs Put back how it was (panel_preferences_advanced first_run_undo, Pref.FirstRunUndo)")
    if "SLFloaterFirstRun::undoPresets()" not in _read(ctx, PREFS):
        bad.append("WELCOME: Pref.FirstRunUndo runs SLFloaterFirstRun::undoPresets (its confirmation)")
    for rel in (CARD, DOCS, BRIDGE, HEADER, "indra/newview/ssnewuilogincard.h"):
        text = _read(ctx, rel)
        for name in VIEWER_NAMES:
            if name in text:
                bad.append("NAMES: %s names a viewer (%s): the names stay in the first-run window's own strings" % (rel, name))
    return bad


def status_rules(ctx):
    """Task 4 item 9: the grid status pill, from the grid status feed (GridStatusRSS) fetched once at the login screen in a
    coroutine, Second Life's grids only; a word and a dot (never the dot alone); nothing parseable: no pill."""
    bad = []
    bridge = _read(ctx, BRIDGE)
    for need in ("LLCoros::instance().launch(", '"GridStatusRSS"', "sslogin::readGridFeed(", "isSystemGrid()", "sslogin::statusPage("):
        if need not in bridge:
            bad.append("STATUS: the bridge must fetch and read the grid status feed (%s)" % need)
    docs = _read(ctx, DOCS)
    if 'id="gstat"' not in docs or "{{statusText}}" not in docs or 'data-event-click="openStatus()"' not in docs:
        bad.append("STATUS: the document needs the pill (#gstat, its words, a click to the status page)")
    # 2026-11-29 in-world test: next week's scheduled restarts read as "having issues" (the newest entry's first <strong>
    # is the scheduled-event banner). Every entry's latest update decides (sslogin::readGridFeed), and the click opens the
    # status page (the incident under way, else the site) in the browser, never the classic grid status floater.
    open_status = bridge[bridge.find("b.openStatus"):bridge.find("b.openStatus") + 400] if "b.openStatus" in bridge else ""
    if "LLWeb::loadURLExternal(" not in open_status or "sslogin::statusLink(" not in open_status or "grid_status" in open_status:
        bad.append("STATUS: a click on the pill opens sslogin::statusLink in the browser (LLWeb::loadURLExternal), never grid_status")
    return bad


def dim_rules(ctx):
    """Task 4 item 8: certificates, the terms and critical messages stay classic (their exact text and choices), above
    the card, which dims behind them."""
    bad = []
    sync = _function(_read(ctx, BRIDGE), "void SSPanelLoginCard::sync()")
    for need in ("sslogin::dimmed(", "LLModalDialog::anyShown()", '"message_tos"', '"message_critical"', "setDim("):
        if need not in sync:
            bad.append("DIM: the bridge's sync must dim the card behind classic prompts (%s)" % need)
    docs = _read(ctx, DOCS)
    if 'id="dim"' not in docs or 'data-class-on="dim"' not in docs:
        bad.append("DIM: the document needs its scrim (#dim, .on)")
    return bad


def grid_rules(ctx):
    """Task 4 item 7 (L6): the grids as a card step (Options' Manage grids, the Menu's Grids): the known grids, add by
    login address through LLGridInfo::addGridFromURI (the grid's own name), Remove by sslogin::gridRemovable."""
    bad = []
    bridge = _read(ctx, BRIDGE)
    for need in ("LLGridInfo::addGridFromURI(", "removeGrid(", "sslogin::gridRemovable(", "getKnownGrids()"):
        if need not in bridge:
            bad.append("GRIDS: the bridge must use %s" % need)
    card = _read(ctx, CARD)
    if "sslogin::gridAddable(" not in card or "openGrids(" not in _function(card, "void runMenuRow("):
        bad.append("GRIDS: the card opens its grid step from the Menu (runMenuRow -> openGrids) and gates Add (sslogin::gridAddable)")
    docs = _read(ctx, DOCS)
    for need in ('data-if="gridStep', 'data-for="g : gridRows"', 'data-value="gridUri"', 'data-event-click="manageGrids()"'):
        if need not in docs:
            bad.append("GRIDS: the document needs the grid step (%s)" % need)
    if 'step = "grids"' not in _read(ctx, LOGINMENU):
        bad.append("GRIDS: the Menu's Grids row opens the card's grid step (MenuItem::step)")
    return bad


def error_rules(ctx):
    """Task 4 item 6: when the card owns the login, a failed login's message shows only in the card (no classic alert as
    well); without the card the classic alert stays."""
    bad = []
    start = _read(ctx, STARTUP)
    for name in ('"ErrorMessage"', '"LoginFailedToParse"'):
        at = 0
        while True:
            at = start.find("LLNotificationsUtil::add(" + name, at)
            if at < 0:
                break
            before = start[max(0, at - 420):at]
            if "SSPanelLoginCard::ownsLogin()" not in before:
                bad.append("ERRORS: llstartup's %s alert must be skipped when the card owns the login (SSPanelLoginCard::ownsLogin)" % name)
            at += 10
    return bad


LOGININSTANCE = "indra/newview/lllogininstance.cpp"


def code_rules(ctx):
    """Task 4 item 5 (L5): the two-factor prompt is a card step when the login is the card's (6 boxes over one input,
    digits only, the sixth submits, Trust when offered, Back), the classic notification otherwise."""
    bad = []
    show = _function(_read(ctx, LOGININSTANCE), "void LLLoginInstance::showMFAChallange(")
    ask, classic = show.find("SSPanelLoginCard::askCode("), show.find("PromptMFAToken")
    if ask < 0 or classic < 0 or ask > classic:
        bad.append("CODE: showMFAChallange must offer the code to the card (SSPanelLoginCard::askCode) before the classic prompt")
    card = _read(ctx, CARD)
    notice = _function(card, "void notice(State* s)")
    if "sslogin::codeDigits(" not in notice or "sslogin::codeComplete(" not in notice:
        bad.append("CODE: the card keeps the code's digits (sslogin::codeDigits) and submits at the sixth (sslogin::codeComplete)")
    if 'id="lmfa"' not in _read(ctx, DOCS) or 'data-for="b : mfaBoxes"' not in _read(ctx, DOCS):
        bad.append("CODE: the document needs the code step (input lmfa, the six boxes)")
    if "sslogin::codeAgain(" not in _function(_read(ctx, BRIDGE), "bool SSPanelLoginCard::askCode("):
        bad.append("CODE: a second challenge after a code was sent is the refused code (sslogin::codeAgain)")
    return bad


PROGRESS = "indra/newview/llprogressview.cpp"


def progress_rules(ctx):
    """Task 4 item 4 (L7): a login started from the card shows its progress in the card (steps from the startup state,
    sslogin::progressPhase; the progress view's text, percent, message of the day and Cancel), LLProgressView stays the
    hidden model (it draws nothing and lets the pointer through while the card shows it), and the card fades into the
    world with the progress view's own fade (sslogin::worldFade)."""
    bad = []
    bridge = _read(ctx, BRIDGE)
    sync = _function(bridge, "void SSPanelLoginCard::sync()")
    for need in ("sslogin::progressCard(", "sslogin::worldFade(", "setProgress(", "LLProgressView::sCardShows"):
        if need not in sync:
            bad.append("PROGRESS: the bridge's sync must use %s" % need)
    if "sslogin::progressPhase(" not in _function(bridge, "SSNewUILoginCard::Progress progressNow(") or \
            "sslogin::slowSeconds(" not in _function(bridge, "SSNewUILoginCard::Progress progressNow("):
        bad.append("PROGRESS: the steps come from sslogin::progressPhase, a slow one says its time (sslogin::slowSeconds)")
    pv = _read(ctx, PROGRESS)
    draw = _function(pv, "void LLProgressView::draw()")
    if "sCardShows" not in draw:
        bad.append("PROGRESS: LLProgressView::draw draws nothing while the card shows the progress (sCardShows)")
    for fn in ("bool LLProgressView::handleMouseDown(", "bool LLProgressView::handleHover("):
        if "sCardShows" not in _function(pv, fn):
            bad.append("PROGRESS: %s must let the pointer through to the card while it shows the progress" % fn)
    if "pv->setMouseOpaque(!leave)" not in sync:
        bad.append("PROGRESS: the progress view is not mouse-opaque while the card shows it (an opaque view that declines a press "
                   "still stops it: blockMouseEvent; the card's Cancel and parallax saw nothing)")
    docs = _read(ctx, DOCS)
    for need in ('data-if="progress &amp;&amp; !mfa &amp;&amp; !cert"', 'class="status"', 'data-if="pCancel"', 'data-style-width="pBar"'):
        if need not in docs:
            bad.append("PROGRESS: the card's document needs the L7 pane (%s)" % need)
    if "void SSNewUILoginCard::setProgress(" not in _read(ctx, CARD):
        bad.append("PROGRESS: the card needs setProgress")
    # Cancel goes back to the login screen while it can (the owner, 2026-12-01), Quit after (sslogin::loginCancel)
    if "LLStartUp::requestLoginCancel()" not in bridge or "LLProgressView::onCancelButtonClicked" in bridge:
        bad.append("PROGRESS: the card's Cancel asks the startup to back out (LLStartUp::requestLoginCancel), not the "
                   "progress view's Cancel (which quits)")
    if "sslogin::loginCancel(" not in _function(bridge, "SSNewUILoginCard::Progress progressNow(") or \
            "{{pQuit ? lQuit : lCancel}}" not in docs:
        bad.append("PROGRESS: the card's Cancel reads Quit once backing out isn't possible (sslogin::loginCancel, pQuit)")
    startup = _read(ctx, "indra/newview/llstartup.cpp")
    idle = _function(startup, "bool idle_startup()")
    for need in ("sslogin::loginCancel(", "LLLoginInstance::getInstance()->abandon()", "_PREHASH_LogoutRequest", "reset_login()"):
        if need not in idle:
            bad.append("PROGRESS: idle_startup carries out the card's Cancel (%s)" % need)
    return bad


def fold_rules(ctx):
    """Task 4 item 3: Options and the one-button <-> fields change slide and fade (a fold's max-height from its content's
    measured height, sslogin::foldMax; opacity), ~200 ms ease-out; fields in a shut fold never take the keys."""
    bad = []
    docs = _read(ctx, DOCS)
    folds = re.findall(r"\.fold \{[^}]*\}", docs)
    if not any("transition:" in f and "max-height" in f and "opacity" in f for f in folds):
        bad.append("FOLD: .fold must transition max-height and opacity")
    for need in ('data-style-max-height="foldOne"', 'data-style-max-height="foldFields"', 'data-style-max-height="foldOpts"'):
        if need not in docs:
            bad.append("FOLD: the document needs %s (the one-button rows, the fields, Options)" % need)
    card = _read(ctx, CARD)
    if "sslogin::foldMax(" not in card or "GetOffsetHeight()" not in _function(card, "void measureFolds("):
        bad.append("FOLD: the card measures each fold's content and binds sslogin::foldMax")
    for fn in ("void tabField(", "void SSNewUILoginCard::focusInput()"):
        if "inShutFold(" not in _function(card, fn):
            bad.append("FOLD: %s must skip fields in a shut fold" % fn)
    return bad


BACKDROP = "indra/newview/ssnewuiloginbackdrop.cpp"
KITSTYLE = "indra/newview/ssnewuikitstyle.cpp"
DITHER = "indra/newview/skins/default/textures/slipstream/login_dither.png"


def backdrop_rules(ctx):
    """Task 4 item 2 (owner: the last screen "too in focus" and "posterized"): the picture is prepared once off the
    frame (ssblur: small, float blur, dither), shown with no RmlUi blur filter, under the card's base as a
    vignette tint and (Modern) a faint drifting aurora, with a dither over the backdrop."""
    bad = []
    bd = _read(ctx, BACKDROP)
    for need in ("ssblur::downscale(", "ssblur::gaussian(", "ssblur::quantize(", "std::thread"):
        if need not in bd:
            bad.append("BACKDROP: %s must prepare the last screen with %s" % (BACKDROP, need))
    fields = _function(_read(ctx, BRIDGE), "SSNewUILoginCard::Fields SSPanelLoginCard::fields()")
    if "SSNewUILoginBackdrop::prepared(" not in fields:
        bad.append("BACKDROP: the card shows the prepared picture (SSNewUILoginBackdrop::prepared), never the raw screen_last")
    docs = _read(ctx, DOCS)
    snap = re.search(r"#bd \.snap \{[^}]*\}", docs)
    if not snap or "blur(" in snap.group(0):
        bad.append("BACKDROP: the picture has no RmlUi blur filter (it is blurred once, without banding)")
    for need in ("$base", 'class="tint"', 'data-style-decorator="dither"'):
        if need not in docs:
            bad.append("BACKDROP: the document must have %s (the vignette tint, the dither)" % need)
    # 2026-11-29 (the owner's tuned browser demo): the aurora blobs are gone; the Flow light is five fields moved by
    # transforms the card computes from sslogin (no keyframes that jump when they stop, no per-frame blur or decorator).
    if "blob" in docs or "loginDrift" in docs:
        bad.append("BACKDROP: the old aurora blobs are gone from the backdrop")
    if docs.count('class="fld"') != 5 or 'data-style-transform="camT"' not in docs or 'data-style-transform="parT"' not in docs:
        bad.append("BACKDROP: the document has the five Flow fields and the picture's drift (#cam) and parallax (#par) transforms")
    if any("filter" in m.group(0) for m in re.finditer(r"#bd (#flow|\.fld)[^}]*\}", docs)):
        bad.append("BACKDROP: the Flow light has no RmlUi filter (its blur is in the gradient's stops)")
    card = _read(ctx, CARD)
    step = _function(card, "bool stepBackdrop(State* s, float dt)")
    for need in ("sslogin::flowField(", "sslogin::driftPose(", "sslogin::parallaxTarget(", "sslogin::follow("):
        if need not in step:
            bad.append("BACKDROP: stepBackdrop moves the backdrop by %s" % need)
    if "flowDecorator(" in step:
        bad.append("BACKDROP: the fields' decorators are made on a change of strength, never every frame")
    if "stepBackdrop(s, bdDt)" not in _function(card, "bool SSNewUILoginCard::sync("):
        bad.append("BACKDROP: sync steps the backdrop every frame (stepBackdrop)")
    derive = _function(card, "void derive(State* s)")
    for need in ("sslogin::backdropRuns(", "sslogin::parallaxOn(", "sslogin::flowStrength("):
        if need not in derive:
            bad.append("BACKDROP: derive follows %s (Classic static, reduce motion, an unfocused window)" % need)
    # Classic looks as Modern does, only standing still (owner, 2026-12-02: no duller than Modern)
    if "dull" in docs or "dull" in derive or "dull" in bd:
        bad.append("BACKDROP: Classic has no dull form (it is Modern's backdrop without the motion)")
    if '{ "base", "#' not in _read(ctx, KITSTYLE):
        bad.append('BACKDROP: the kit needs the token "base" ($solid as #rrggbb, so it takes an alpha suffix)')
    if not os.path.exists(ctx.path(DITHER)):
        bad.append("BACKDROP: %s must exist" % DITHER)
    return bad


LOGINMENU = "indra/newview/ssnewuiloginmenu.cpp"


def menu_rules(ctx):
    """Task 4 item 1 (owner: the Menu "not remotely like the interface's"): the rows are sslogin::menuTop's order with Help
    and Develop as submenus (Develop only with the debug menu shown), drawn as the new interface's actions menu (tick
    column, label, key hint, chevron, a submenu beside its row)."""
    bad = []
    menu = _read(ctx, LOGINMENU)
    items = _function(menu, "SSNewUILoginMenu::items()")
    for need in ("sslogin::menuTop(", "sslogin::menuHelp(", "sslogin::developShown("):
        if need not in items:
            bad.append("MENU: SSNewUILoginMenu::items must build the rows from %s" % need)
    docs = _read(ctx, DOCS)
    for need in ('id="lfly"', 'class="atick"', 'class="achev"', 'class="hk"', 'data-event-mouseover="menuHover(it_index)"'):
        if need not in docs:
            bad.append("MENU: the card's menu must be the interface's actions menu (%s)" % need)
    if "flyTop" not in _read(ctx, CARD):
        bad.append("MENU: a submenu opens beside its row, inside the window (flyTop)")
    return bad


VKCTX = "indra/newview/vkgfx/llvulkancontext.cpp"
APPVIEWER = "indra/newview/llappviewer.cpp"
TEXTURES_XML = "indra/newview/skins/default/textures/textures.xml"
SPLASH_PNGS = ("indra/newview/skins/default/textures/slipstream/login_splash_mark.png",
               "indra/newview/skins/default/textures/slipstream/login_splash_mark_light.png")


def launch_rules(ctx):
    """Task 4 (owner: "make sure things fade in nicely"): until the card can draw, its base colour with the breathing
    mark (sslogin::launch), drawn by the card's own LLView under the RmlUi layer; the card fades in by its document's
    opacity; the host says when the card first drew; the login screen's clear colour is the card's base ($solid, from
    the kit's table); after Log in the card stays under the progress view's fade (sslogin::leaving)."""
    bad = []
    bridge = _read(ctx, BRIDGE)
    sync = _function(bridge, "void SSPanelLoginCard::sync()")
    for need in ("sslogin::launch(", "sslogin::progressCard(", "ssRmlUiLoginDrawn()", '"UIReduceMotion"', "setLaunch(",
                 "ssLoginBackdropClear("):
        if need not in sync:
            bad.append("LAUNCH: the bridge's sync must use %s (the splash, the cross-fade, the exit, the clear colour)" % need)
    if "sslogin::tokenColour(" not in bridge or "SSNewUIKit::tokens(" not in bridge or '"solid"' not in bridge:
        bad.append('LAUNCH: the splash / clear colour is the kit\'s "solid" token (sslogin::tokenColour of SSNewUIKit::tokens)')
    card = _read(ctx, CARD)
    draw = _function(card, "void draw() override")
    if "drawSplash(" not in draw or draw.find("drawSplash(") > draw.find("markLayer()"):
        bad.append("LAUNCH: the card's view draws the splash before it marks the RmlUi layer (the splash under the card)")
    if "LLUI::getUIImage(" not in _function(card, "void drawSplash("):
        bad.append("LAUNCH: the splash's mark is a classic UI image (no RmlUi pipeline needed)")
    if 'data-style-opacity="reveal"' not in _read(ctx, DOCS) or 'm.Bind("reveal"' not in card:
        bad.append("LAUNCH: the card's document fades in by its root's opacity (data-style-opacity=\"reveal\")")
    host = _read(ctx, HOST)
    record = _function(host, "void record(const VkUISurfaceTarget& target) noexcept")
    rec = record.find("renderer->record(target)")
    if "loginDrawn = true" not in record[rec:] if rec >= 0 else True:
        bad.append("HOST: record() must note that the card drew (loginDrawn) once the backend recorded the frame")
    if "bool ssRmlUiLoginDrawn() noexcept" not in _read(ctx, HOST_H):
        bad.append("HOST: %s must declare ssRmlUiLoginDrawn" % HOST_H)
    vk = _read(ctx, VKCTX)
    if "LLVulkanContext::setLoginBackdrop(" not in vk or "loginBackdrop(" not in _function(vk, "bool LLVulkanContext::renderFrame("):
        bad.append("CLEAR: the frame's clear colour must be the login backdrop while it is set (renderFrame)")
    if "ssLoginBackdropClear(" not in _read(ctx, APPVIEWER):
        bad.append("CLEAR: the window's first frames are cleared to the login backdrop too (llappviewer)")
    xml = _read(ctx, TEXTURES_XML)
    for png in SPLASH_PNGS:
        if not os.path.exists(ctx.path(png)) or png.split("textures/", 1)[1] not in xml:
            bad.append("LAUNCH: %s must exist and be named in textures.xml" % png)
    return bad


RMLVK = "indra/newview/vkgfx/ssrmluivk.cpp"
PIPE = "indra/newview/vkgfx/vk_pipeline.cpp"


def queue_rules(ctx):
    """Task 4 (owner: "the card's interface pipelines go to the front of the queue"). The pipeline service has two
    lanes: a request named "UI ..." takes the UI lane (its own worker, VKPIPE_PRIO_USER, not held behind the startup
    gate or the world's FIFO requests); anything else waits behind every world / startup request. The interface's
    pipelines (the card's, the new interface's) are UI pipelines: every name pipelines() asks for starts with "UI "."""
    bad = []
    pipes = _function(_read(ctx, RMLVK), "bool SSRmlUiVK::State::pipelines(")
    names = re.findall(r'\{\s*&\w+,\s*"([^"]+)"', pipes)
    if len(names) < 11:
        bad.append("QUEUE: SSRmlUiVK::State::pipelines' wanted set (11 pipelines) not found")
    for n in names:
        if not n.startswith("UI "):
            bad.append('QUEUE: the interface pipeline "%s" must be named "UI ..." (the pipeline service\'s UI lane, ahead of '
                       'the world and startup pipelines)' % n)
    pipe = _read(ctx, PIPE)
    req = _function(pipe, "void requestGraphicsPipeline(VkDevice device, const GraphicsPipelineDesc& desc,")
    if 'std::strncmp(name, "UI ", 3) == 0' not in req or "identity = name" not in req:
        bad.append('QUEUE: requestGraphicsPipeline must give a "UI ..." request the UI identity (the UI lane)')
    if 'opts.prio = ui ? VKPIPE_PRIO_USER' not in pipe:
        bad.append("QUEUE: the service's UI lane must compile at VKPIPE_PRIO_USER (ahead of the login batch)")
    return bad


def picture_rules(ctx, idle):
    """Task 3: the account pictures (in world once a login, before login from the web, never blocking)."""
    bad = []
    pic = _read(ctx, PICTURE)
    if not pic:
        return ["PICTURE: %s is missing" % PICTURE]
    if "sslogin::pictureStep(" not in _function(pic, "void answered("):
        bad.append("PICTURE: in world the cache is written only as sslogin::pictureStep says (once a login, when it changed)")
    if "sslogin::pictureCrop(" not in _function(pic, "bool writePicture("):
        bad.append("PICTURE: the cached picture is the centre square at most 128 px (sslogin::pictureCrop)")
    refresh = _function(pic, "void SSNewUILoginPicture::refreshFromWeb(")
    if "LLCoros::instance().launch(" not in refresh or "webCoro(" not in refresh:
        bad.append("PICTURE: the web refresh runs in a coroutine (LLCoros launch), never on the caller's frame")
    if pic.count("webCoro(") != 2:
        bad.append("PICTURE: webCoro is called only from the coroutine refreshFromWeb launches")
    fetch = _function(pic, "LLSD::Binary fetch(")
    if "getRawAndSuspend(" not in fetch or "setTimeout(" not in fetch:
        bad.append("PICTURE: the web requests suspend the coroutine (getRawAndSuspend) and time out")
    web = _function(pic, "void webCoro(")
    for need in ("sslogin::residentUrl(", "sslogin::parseResidentPage(", "sslogin::pictureUrl(", "WebPage::Unknown"):
        if need not in web:
            bad.append("PICTURE: the web refresh goes through %s (and keeps the cache when the page is not understood)" % need)
    card = _read(ctx, CARD)
    if "sslogin::avatarDecorator(" not in _function(card, "void takeFields("):
        bad.append("CARD: a chip's picture is the round decorator sslogin::avatarDecorator gives (none: the initials)")
    answer = _function(card, "void SSNewUILoginCard::answerChooser(")
    if "sslogin::chooserAnswer(" not in answer or "bridge.chose(" not in answer or "sslogin::rendererFor(" not in answer:
        bad.append("CARD: the chooser's answer is sslogin::chooserAnswer, saved through the bridge (chose) as sslogin::rendererFor")
    keys = _function(card, "bool handleKeyHere(")
    if "answerChooser(true)" not in keys or "answerChooser(false)" not in keys:
        bad.append("INPUT: Enter continues the chooser and Escape keeps Modern (answerChooser)")
    bridge = _read(ctx, BRIDGE)
    fields = _function(bridge, "SSNewUILoginCard::Fields SSPanelLoginCard::fields()")
    if "sslogin::chooserShows(" not in fields or '"SLLoginInterfaceChosen"' not in fields or '"FirstLoginThisInstall"' not in fields:
        bad.append("BRIDGE: the chooser shows as sslogin::chooserShows says (SLLoginInterfaceChosen, FirstLoginThisInstall, accounts, UIRenderer)")
    if "sslogin::webRefresh(" not in fields or "isSystemGrid()" not in fields or "refreshFromWeb(" not in fields:
        bad.append("BRIDGE: a saved account's picture is refreshed from the web only as sslogin::webRefresh says, on Second Life's grids (isSystemGrid)")
    chose = _function(bridge, "void SSPanelLoginCard::chose(")
    if 'setU32("UIRenderer"' not in chose or 'setBOOL("SLLoginInterfaceChosen", true)' not in chose:
        bad.append("BRIDGE: the chooser saves UIRenderer and SLLoginInterfaceChosen")
    # 2026-11-29 in-world test: no picture, no info file, nothing in the log. inWorld bailed out while nothing had made
    # the properties processor yet (instanceExists; LLAgentPicksInfo makes it only after it), and BOOST_ICON scales a
    # decoded picture to 32 px before the callback sees it.
    ask = _function(pic, "void SSNewUILoginPicture::inWorld()")
    if "LLAvatarPropertiesProcessor::instanceExists()" in ask or "LLAvatarPropertiesProcessor::getInstance()" not in ask:
        bad.append("PICTURE: inWorld makes the properties processor (getInstance); nothing may have made it by STATE_STARTED")
    if "sslogin::profileAsk(" not in pic or "sslogin::profileAskAgain(" not in pic:
        bad.append("PICTURE: the profile is asked as sslogin::profileAsk says (the capability first), again by profileAskAgain")
    if "BOOST_ICON" in pic or "BOOST_PREVIEW" not in _function(pic, "void answered("):
        bad.append("PICTURE: the picture is fetched at BOOST_PREVIEW (BOOST_ICON scales the decode to 32 px)")
    if pic.count("LL_WARNS_ONCE(\"LoginPicture\")") < 5 or "LL_INFOS(\"LoginPicture\")" not in _function(pic, "void onPictureLoaded("):
        bad.append("PICTURE: every failure warns once (LL_WARNS_ONCE LoginPicture) and a written picture says so (LL_INFOS)")
    started = idle.find("setStartupState( STATE_STARTED )")
    if started < 0 or "SSNewUILoginPicture::inWorld()" not in idle[started:started + 600]:
        bad.append("START: reaching STATE_STARTED asks for the account's picture (SSNewUILoginPicture::inWorld)")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: login rule tests not run")
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_newui_login")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                            ctx.path(TEST), "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "login rule tests pass; card gates and host wiring in place"
