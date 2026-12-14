// #703 The login card's controller: the "login" data model of ssnewuilogindocs.h. It holds what the card shows
// and asks ssnewuilogin.h (sslogin) what follows from it; what it does to the login itself goes through a Bridge,
// which the classic login panel (LLPanelLogin, the hidden model) fills, so the card has no panel knowledge.
#pragma once

#include "ssnewuilogin.h"

#include <functional>
#include <string>
#include <vector>

namespace Rml { class Context; class ElementDocument; }
class LLView;

class SSNewUILoginCard
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;

    // A saved account as a chip shows it.
    struct Account
    {
        std::string label;        // the name it logs in with
        bool        storedPassword = false;
        std::string picture;      // its cached picture (login_picture.png) as the card's images take a path, or empty
    };

    // A row of the login card's Menu (sslogin::menuTop: the login menu's items): a separator, a group heading inside
    // a submenu, or an item with its check mark and keys; a branch (Help, Develop) holds its rows in `sub`. `id` is
    // what the bridge's menuPick runs.
    struct MenuItem
    {
        std::string           label, keys;
        bool                  sep = false, head = false, enabled = true, checked = false, branch = false;
        int                   id  = -1;
        std::string           step;   // a card step it opens instead of its classic window ("grids")
        std::vector<MenuItem> sub;
    };

    // What the card shows, filled by the bridge (the panel's fields, lists and grid).
    struct Fields
    {
        std::vector<Account>     accounts;
        int                      account = -1;   // the chosen saved account, -1 a typed name
        std::string              name;
        bool                     storedPassword = false;
        bool                     keepTyped = false; // the panel still holds the password the user typed (a refresh keeps it)
        bool                     remember = true;
        bool                     listedAccount = false, firstLoginThisInstall = false;
        bool                     gridShown = false;
        std::vector<std::string> grids;
        int                      grid = 0;
        std::vector<std::string> starts;          // Last location, Home, favourites ..., a typed region (last)
        int                      start = 0;
        bool                     regionAllowed = false; // the last start entry takes a typed region
        std::string              region;
        bool                     vrAvailable = false;
        uint32_t                 renderer = 2;    // UIRenderer as saved
        std::string              snapshot;        // the chosen account's last screen, prepared (blurred), or empty
        std::string              dither;          // the backdrop's dither tile (an image path), or empty
        std::string              version;
        bool                     chooser = false;  // the first-launch chooser (L1) shows first (sslogin::chooserShows)
        std::string              previewModern, previewClassic; // the chooser's drawings (image paths)
        std::string              mark;            // the title's logo mark (an image path; the theme's), or empty
        std::string              status;          // the grid status pill's words ("Second Life · online"), or empty
        bool                     statusOk = true; // its dot: ok, or warning
    };

    // L6: a grid as the card's grid step lists it.
    struct GridRow
    {
        std::string id, name, uri;
        bool        current = false, removable = false;
    };

    // What the card does to the login: the classic panel's entry points. Changes from outside the card (a grid added,
    // an account forgotten, a SLURL's start location) come back through setFields.
    struct Bridge
    {
        std::function<Fields()>                                      fields;        // the panel's fields now (the card refreshes after its own changes)
        std::function<void(int account)>                             accountChosen; // the panel's selection (its fields follow)
        std::function<void(const std::string& name)>                 nameTyped;
        std::function<void(const std::string& typed, bool modified)> password;      // sslogin::sendTyped only
        std::function<bool(bool remember)>                           remember;      // false: refused (the panel's notice)
        std::function<void(int grid)>                                grid;
        std::function<void(int start, const std::string& region)>    start;
        std::function<void()>                                        vr;            // Start in VR: the classic button's relaunch
        std::function<void(uint32_t renderer)>                       logIn;         // the renderer to save and switch to
        std::function<void(uint32_t renderer)>                       chose;         // the chooser answered: the renderer to save
        std::function<void(int account)>                             forget;
        std::function<void()>                                        createAccount, forgotPassword, manageGrids, quit;
        std::function<void()>                                        cancel;        // L7: the progress's Cancel (the progress view's)
        std::function<void()>                                        openStatus;    // the grid status page
        // L6: the grids
        std::function<std::vector<GridRow>()>                        gridRows;
        std::function<void(const std::string& id)>                   pickGrid, removeGrid;
        // add by login address: `done` runs once the grid answered (ok) or not (its message), on the main thread
        std::function<void(const std::string& uri, std::function<void(bool ok, const std::string& message)> done)> addGrid;
        std::function<std::vector<MenuItem>()>                       menu;
        std::function<void(int id)>                                  menuPick;      // a row's id (MenuItem::id)
    };

    static SSNewUILoginCard& instance();

    bool start(Rml::Context* context, const DocumentLoader& load);
    bool reload(const DocumentLoader& load);
    void stop();
    // The host was poisoned or its session ended without us: forget the document and the model, no RmlUi call.
    void release() noexcept;
    bool running() const;
    // Counts the documents started this session: a new one has no bridge or fields yet.
    unsigned generation() const;

    void setBridge(const Bridge& bridge);
    void setFields(const Fields& fields);   // the panel's state, on show and whenever the panel changes it
    void setError(const std::string& text); // the grid's message after a failed login, word for word ('' clears)
    // L7: the login's progress in the card (LLProgressView is its hidden model). Steps: a label and 0 pending, 1 now,
    // 2 done (sslogin::stepState).
    struct Progress
    {
        bool                                     shown = false;
        std::vector<std::pair<std::string, int>> steps;
        std::string                              text, motd, iface;
        float                                    percent = 0.f; // 0..100
        bool                                     cancel = false;
        bool                                     quits  = false; // Cancel can't back out any more: it reads Quit
    };
    void setProgress(const Progress& progress);
    // Dims the card behind a classic prompt over it (sslogin::dimmed).
    void setDim(bool dim);
    // L5: the two-factor code as a card step (over the progress): `answer` gets the code (submitted) or Back.
    struct CodePrompt
    {
        std::string message;               // the grid's text
        bool        trustOffered = false;  // "Trust this computer" (the grid's remember option)
        bool        again        = false;  // the last code was refused: the message says so, the boxes are empty
        std::function<void(bool submitted, const std::string& code, bool trust)> answer;
    };
    void askCode(const CodePrompt& prompt);
    bool codeShown() const;
    // Task 5: a certificate prompt as a card step (above every other): the classic dialog's information and its own
    // choices; `answer` gets the chosen button's name (the notification's form). Enter and Escape answer the safe one.
    struct CertPrompt
    {
        std::string                                      headline, reason, question, host;
        std::vector<std::pair<std::string, std::string>> rows, more; // label, value (`more` folded)
        std::vector<sslogin::CertChoice>                 choices;
        std::function<void(const std::string& button)>   answer;
    };
    void askCert(const CertPrompt& prompt);
    bool certShown() const;
    // The quit question (the classic ConfirmQuit) as a card step on the certificate step's layout (sslogin::quitAsk):
    // Quit runs `quit`, Don't Quit gives the keys back. False when the card cannot ask now (not up, another step or a
    // classic dialog showing): the classic question then.
    bool askQuit(const std::function<void()>& quit);
    // Task 5: the terms of service / a critical message in the card's kit window, the classic floater its model: what
    // the floater's controls are now (the card draws them; the floater's own, undrawn, take the clicks and keys).
    struct Terms
    {
        bool        shown = false, critical = false, page = false, close = false;
        bool        agreeShown = false, agreeOn = false, checked = false, cancelShown = false, goOn = false;
        std::string title, heading, message, agree, cancel, go;
        int         hover = 0, focus = 0; // 1 the agreement, 2 Cancel, 3 Continue, 4 close
    };
    void setTerms(const Terms& terms);
    // Where the window's parts are, in UI units from the window's top left (x, y, w, h); false until laid out.
    struct TermsRects
    {
        float win[4] = {}, page[4] = {}, agree[4] = {}, cancel[4] = {}, go[4] = {}, close[4] = {};
        bool  hasPage = false, hasAgree = false, hasCancel = false, hasClose = false;
    };
    bool termsRects(TermsRects& out) const;
    // The wheel over a critical message (its text is the card's).
    void scrollTerms(int clicks);
    // Task 5: the first-run choice ("Coming from another viewer?") as a card step: the first-run window's own choices,
    // words and detection; Continue / Skip / the help link go back through the window's own code.
    struct WelcomeStep
    {
        struct Tile
        {
            std::string id, label, desc, importText;
            bool        found = false; // that viewer's data is on this computer
        };
        std::vector<Tile> tiles;
        std::string       defaultsId;
        int               chosen = -1;
        std::string       title, foundTag, importLabel, help, skip, go;
        std::function<void(const std::string& id, bool import)> answer; // Continue
        std::function<void()>                                   skipped, openHelp;
    };
    void askWelcome(const WelcomeStep& step);
    bool welcomeShown() const;
    // Back from a card step (the code: its Back; a certificate: its safe choice); false when no step shows.
    bool backFromStep();
    // L6: the grid step (Options' Manage grids, the Menu's Grids).
    void openGrids();
    // Per frame: Caps Lock, reduce motion and window focus (the drift), the password field's focus. True when the
    // model changed since the last call (the host lays the context out again).
    bool sync(bool capsLock, bool reduceMotion, bool windowFocused);
    // The user's edits since the last poll, handed to the panel. From the login screen's idle (LLPanelLogin), never
    // from inside a frame.
    void poll();
    // The launch (sslogin::launch), every startup frame from the bridge: the splash the card's view draws (the card's
    // base colour `base`, the mark: the light theme's when `lightTheme`) and the document's opacity (its fade-in).
    void setLaunch(const sslogin::Launch& launch, const float base[4], bool lightTheme);
    void submit();                          // Log in (Enter from any field)
    bool closeMenus();                      // the Menu or a chip's menu, if one is open
    bool chooserShown() const;              // the first-launch chooser (L1) is up
    // The chooser answered: Continue (the selected tile) or Escape (Modern). Saved through the bridge; L2 follows.
    void answerChooser(bool escaped);

    // ---- the card's own LLView (its z slot, pointer and keys) ----
    // Made once, in the classic panel's holder (login_panel_holder), in front of the panel: drawn there, it marks the
    // RmlUi layer, so the card is above the panel and below the floaters, toasts, dialogs, progress view and menus;
    // the pointer reaches it only where none of those is.
    void attachInput(LLView* holder);
    // Shown while the card stands in for the panel (its splash before its document is up, then the card) and while the
    // launch's splash fades; it takes the pointer and keys only when `interactive` (the login screen itself; never under
    // a classic menu or modal dialog) and the document is up.
    void showInput(bool shown, bool interactive);
    LLView* inputView() const;
    // The keyboard to the card: its focused field, or the first one (sslogin::firstFocus).
    void focusInput();

private:
    SSNewUILoginCard() = default;
};
