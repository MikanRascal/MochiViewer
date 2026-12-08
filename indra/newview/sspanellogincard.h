// #703 The login card's bridge to the classic login panel (LLPanelLogin, its hidden model). Every frame of the
// startup (LLPanelLogin::syncCard) it decides which surface shows (sslogin::surface: the card, or the classic panel as
// the fallback), holds the RmlUi host's login reason while the card shows, hides the panel and the classic chrome
// (toolbars, top row, mini location bar: sslogin::chrome) under it, feeds the card the panel's fields and hands the card's edits to the panel's own entry points.
// Friend of LLPanelLogin: it calls the panel's handlers as the panel's controls would.
#pragma once

#include "ssnewuilogin.h"
#include "ssnewuilogincard.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

class LLFloater;
class LLPanelLogin;
class LLSD;
class LLNotification;
typedef std::shared_ptr<LLNotification> LLNotificationPtr;

// #703 The frame's clear colour is the login card's base colour (the kit's $solid, its theme) while `on`: the login
// screen from the window's first frame (llappviewer) until the world (the bridge's sync, every startup frame).
void ssLoginBackdropClear(bool on);

struct SSPanelLoginCard
{
    static sslogin::Surface surface();             // which shows now
    static void sync();                            // every frame of the startup
    static void dirty();                           // the panel's fields changed outside the card: it reads them again
    static void error(const std::string& message); // a failed login's message, word for word
    static void released();                        // the panel is going (closePanel): the card lets go
    // The classic chrome login just showed (initWorldUI) hidden again at once while the card holds it, before the
    // frame draws (sync runs at the top of the startup's frame).
    static void holdChrome();
    // The login is the card's (started from it, the host usable, not given up): its prompts and errors go to the card.
    static bool ownsLogin();
    // The first-run Welcome window waits: the card shows the chooser (L1) first; it opens once that is answered (or the
    // classic panel takes over). The login screen asks this instead of opening it over L1.
    static bool welcomeWaits();
    // A quit at the login screen (requestQuit): true when the card fades out first (it then quits itself).
    static bool quitFade();
    // L5: the two-factor code asked in the card; false when the card does not own the login (the classic prompt then).
    // `respond` gets the notification's response (continue, token, ignore = trust this computer).
    static bool askCode(const std::string& message, bool trustOffered, std::function<void(const LLSD&)> respond);
    // Task 5: a certificate prompt at login (llstartup's cert_prompt) as a card step; false when the card does not own
    // the login or does not know the notification's form (the classic dialog shows it then). The card answers the
    // notification itself, with the chosen button of its own form, as the classic dialog's button does.
    static bool askCertificate(const LLNotificationPtr& notification);
    // Task 5: the terms of service / a critical message (LLFloaterTOS) in the card's kit window: how the floater draws
    // (sslogin::termsDraw: classic, nothing yet, or only its page), and the wheel over a critical message's text.
    static sslogin::TermsDraw termsDraw(const LLFloater* floater);
    static bool               termsScroll(const LLFloater* floater, S32 clicks);
    static LLPanelLogin* panel();                  // the panel, while it exists

    // ---- the Bridge: the panel's own entry points, as its controls would call them ----
    static SSNewUILoginCard::Bridge bridge();
    static SSNewUILoginCard::Fields fields();
    static void nameTyped(const std::string& name);
    static void password(const std::string& typed);
    static void accountChosen(int account);
    static bool remember(bool want);
    static void grid(int index);
    static void start(int index, const std::string& region);
    static void forget(int account);
    static void logIn(uint32_t renderer);
    static void chose(uint32_t renderer);          // the first-launch chooser answered
};
