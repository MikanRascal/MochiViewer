// #703 / #1242 The new interface (UIRenderer 2): its own RML documents and C++ controllers,
// bound to the viewer's models, with native layouts. Preferences shares the existing
// widgets' validation/commit authority in hidden controller instances (doc/newui-preferences.md).
//
// C1 today: the bar (top, or bottom with UINewBarAtBottom) with the location, the command field
// and the main windows, and the command surface (Ctrl+K: the menu tree, the floater registry and
// the preferences search, through LLCommandIndex). The classic toolbars and nav bar are hidden
// while it runs; the menu / status bar and the LLView floaters stay (C2+ replaces them).
//
// Rendering: one RmlUi layer recorded above the whole LLView UI (markOverlay at the end of the
// UI draw). Input: a frontmost LLView that hands mouse events to RmlUi only over its elements,
// and the keyboard while the command surface is open. Fixed cost: the models refresh at 4 Hz
// and only push changed values; RmlUi re-captures only when something changed.
#pragma once

#include "stdtypes.h"
#include "llhandle.h"
#include <cstdint>
#include <string>

namespace Rml
{
class Context;
class Element;
}

class LLCommandIndex;
class LLView;

class SSNewUI
{
public:
    static SSNewUI& instance();

    bool start(Rml::Context* context);
    void stop();
    bool active() const;

    // The RmlUi host failed for the process (ssrmluihost.cpp, no RmlUi call is made): the notes stop
    // taking toasts (SSNewUINotices::take asks abandoned()); the classic ones show.
    static void abandon() noexcept;
    static bool abandoned();

    // Each frame from the RmlUi host before it decides to capture: refresh the models, keep
    // the classic chrome hidden. `density` is framebuffer pixels per UI unit, `glass` whether
    // the target supports the glass look (SDR; HDR targets use the solid surfaces).
    // True when the documents changed (capture).
    bool sync(float density, bool glass);
    // In world: the classic chrome the new interface hides (the toolbars, the nav bar, the menus' top row), taken now
    // rather than at its next sync. The login card gives the chrome back as it lets go after its fade into the world,
    // and the new interface takes it in the same step, so no frame of classic chrome shows before the bar.
    void takeClassicChrome();

    // Ctrl+K (SLKeyCommands "command_palette", taken before the menus in UIRenderer 2).
    void togglePalette();
    void toggleMenu();
    // The place chip clicked or Alt+L (place_field): the place field (task 22, decision 1.1).
    void openPlaceField();
    LLCommandIndex* commandIndex();
    // The command surface's Pin (Shift+Enter) and the Menu's pin buttons: pinned to the top bar, or
    // (from a bar's Add slot) to that bar; unpinned wherever it is.
    bool toggleCommandPin(const std::string& id);
    // A pin bar's Add slot: the command surface, its Pin pinning to `edge` (sspin::Edge as int).
    void openPinPalette(int edge);
    // A key for the active native window (ssnewuiwindow.h: Esc lets it go, Tab moves through its
    // controls, its lists' keys) while no text field types: before the menus and the world. True
    // when handled.
    bool handleWindowKey(KEY key, MASK mask);
    // A native window's text field takes the keyboard now (not at the next frame): a letter typed in the world
    // that opened the chat line lands in it. False when the field cannot.
    bool takeKeyboard(Rml::Element* field);
    // `field` has the keyboard now (the new interface's input has it, and RmlUi's focus is `field`).
    bool hasKeyboard(const Rml::Element* field) const;
    // End of the LLView UI draw: the RmlUi layer goes above everything drawn so far.
    void markOverlay();
};

// Classic work the new interface does out of sight (Settings' hidden Preferences floaters opened, refreshed,
// their lists prepared, while it syncs) keeps the keyboard where it was. Such work runs classic code written
// for a floater the user just opened: LLFloaterReportBug::onOpen focuses its summary line, Preferences'
// onOpen its filter. That took the keyboard from the native field being typed in -- the input view's
// onFocusLost blurred the field, so Settings' search lost its focus after the first letter (its first
// results page constructed the hidden Report a problem floater), and the next letter went nowhere.
// While one of these is alive a hidden classic control taking the keyboard leaves the field focused (caret,
// selection, an IME composition untouched); when the outermost one ends with the keyboard on a hidden control
// or on nothing, it returns to whoever had it: the input view (its text input on again), a visible classic
// control, or nothing. A visible classic view that took the keyboard keeps it (a tool a user action opened).
// Nest freely; only the outermost one acts.
class SSNewUIKeepKeyboard
{
public:
    SSNewUIKeepKeyboard();
    ~SSNewUIKeepKeyboard();
    SSNewUIKeepKeyboard(const SSNewUIKeepKeyboard&)            = delete;
    SSNewUIKeepKeyboard& operator=(const SSNewUIKeepKeyboard&) = delete;
    // A hidden classic control took the keyboard from the input view inside one of these: the input view
    // keeps its field focused until the outermost one ends (its onFocusLost asks this).
    static bool deferBlur();

private:
    LLHandle<LLView> mPrior;        // the classic view that had the keyboard (the input view included)
    bool             mOurs = false; // the input view had it
    bool             mHad  = false; // anything had it
};
