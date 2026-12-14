"""Source guards: a password field is a password text input, never "no text input".

A user could not log in: Shift-symbols such as # never reached the password. The classic rule
(allowLanguageTextInput(false) for a password, to keep the IME out) only detached the IME on
Win32, where WM_CHAR still typed. On the SDL window it stopped SDL text input altogether, so the
password got the key-down pass's characters made from keycodes: '3' for '#', and nothing right
past ASCII (a UK layout's pound sign, accented letters, dead keys, compose).
  MODE        LLWindow has a three-state text input mode (Off / Text / Password); "allowed=false"
              stays Off, it never means password.
  SDL-START   LLWindowSDL starts a password as SDL text input with the hidden-password type
              (SDL_StartTextInputWithProperties, SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN), restarts
              it on every mode change (SDL fixes the type at start) and when text input moves to
              another window (setTextInputWindow); a password keeps its preeditor (its own focus
              loss must not be ignored).
  CHAR-PASS   the key-down character pass runs only with text input Off (type-ahead outside text
              fields); with Password on it would type each character twice.
  NO-COMPOSE  a pop-out window draws no composition into a password field.
  LINE-EDITOR LLLineEditor asks for Password for an asterisk field (mDrawAsterixes), through
              updateAllowingLanguageInput, setFocus included (no plain "allow" there).
  LOGIN-CARD  the login card's password fields (sslogin::fieldInput) ask for Password.
  RML-FIELDS  the new interface's and native windows' <input type="password"> ask for Password.
"""
import re

NAME = "password-text-input"
STAGE = "source"
DESCRIPTION = "password fields start password text input (no IME), never stop text input"
GUARDS = ("Shift-symbols and non-ASCII characters never reaching password fields (login failed): the SDL window "
          "stopped text input for passwords and typed keycodes instead.")

WINDOW_H = "indra/llwindow/llwindow.h"
SDL_H = "indra/llwindow/llwindowsdl.h"
SDL = "indra/llwindow/llwindowsdl.cpp"
LINE = "indra/llui/lllineeditor.cpp"
CARD = "indra/newview/ssnewuilogincard.cpp"
LOGIN_H = "indra/newview/ssnewuilogin.h"
POPOUT = "indra/newview/llfloaterpopout.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
NATIVE = "indra/newview/ssnativewindows.cpp"


def _strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8") as f:
        return _strip_comments(f.read())


def _function(text, signature):
    """The body of the function whose definition starts with signature (brace matched)."""
    at = text.find(signature)
    if at < 0:
        return ""
    start = text.index("{", at)
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
    return ""


def run(ctx, result):
    bad = []
    window_h = _read(ctx, WINDOW_H)
    sdl_h = _read(ctx, SDL_H)
    sdl = _read(ctx, SDL)
    line = _read(ctx, LINE)
    card = _read(ctx, CARD)
    login_h = _read(ctx, LOGIN_H)
    popout = _read(ctx, POPOUT)
    newui = _read(ctx, NEWUI)
    native = _read(ctx, NATIVE)

    # MODE
    if not re.search(r"enum class ETextInputMode\s*\{\s*Off\s*,\s*Text\s*,\s*Password\s*\}", window_h):
        bad.append("MODE: LLWindow must declare enum class ETextInputMode { Off, Text, Password }")
    if not re.search(r"virtual void setTextInputMode\(LLPreeditor\*\s*\w+,\s*ETextInputMode\s+\w+\)", window_h):
        bad.append("MODE: LLWindow must declare virtual setTextInputMode(LLPreeditor*, ETextInputMode)")
    allow = _function(window_h, "void allowLanguageTextInput(")
    if not re.search(r"b \? ETextInputMode::Text : ETextInputMode::Off", allow):
        bad.append("MODE: allowLanguageTextInput(false) must stay Off (text input off), never a password")
    if "void setTextInputMode(LLPreeditor* preeditor, ETextInputMode mode) override;" not in sdl_h:
        bad.append("MODE: LLWindowSDL must override setTextInputMode")
    if "mLanguageTextInputAllowed" in sdl_h + sdl:
        bad.append("MODE: LLWindowSDL keeps an on/off flag (mLanguageTextInputAllowed); the mode is mTextInputMode")

    # SDL-START
    start = _function(sdl, "void LLWindowSDL::startTextInput(")
    if not start:
        bad.append("SDL-START: LLWindowSDL::startTextInput is missing")
    else:
        if not start.find("SDL_StopTextInput(") < start.find("SDL_StartTextInputWithProperties(") or "SDL_StopTextInput(" not in start:
            bad.append("SDL-START: startTextInput must stop text input before starting it with the new type")
        if not re.search(r"SDL_SetNumberProperty\(props, SDL_PROP_TEXTINPUT_TYPE_NUMBER, SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN\)", start):
            bad.append("SDL-START: a password must start as SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN")
        pw = start[start.find("ETextInputMode::Password"):]
        if "ETextInputMode::Password" not in start or "SDL_StartTextInputWithProperties(window, props)" not in pw:
            bad.append("SDL-START: Password mode must start text input with SDL_StartTextInputWithProperties")
    mode = _function(sdl, "void LLWindowSDL::setTextInputMode(")
    if "startTextInput(" not in mode or "SDL_StopTextInput(" in mode or "SDL_StartTextInput(" in mode:
        bad.append("SDL-START: setTextInputMode must (re)start text input through startTextInput only")
    if not re.search(r"mPreeditor = \(mode != ETextInputMode::Off \? preeditor : nullptr\)", mode):
        bad.append("SDL-START: a password must keep its preeditor (Off alone clears it)")
    tiw = _function(sdl, "void LLWindowSDL::setTextInputWindow(")
    if "startTextInput(next)" not in tiw or "SDL_StartTextInput(" in tiw:
        bad.append("SDL-START: setTextInputWindow must restart text input with the mode (startTextInput), "
                   "or a password becomes plain text in a pop-out")

    # CHAR-PASS
    keydown = sdl[sdl.find("case SDL_EVENT_KEY_DOWN:"):sdl.find("case SDL_EVENT_KEY_UP:")]
    if not re.search(r"mKeyVirtualKey == SDLK_RETURN\s*\|\|\s*\(mTextInputMode == ETextInputMode::Off && !ctrl_shortcut && types_char\)",
                     keydown):
        bad.append("CHAR-PASS: the key-down character pass must run only with text input Off "
                   "(a password has it on: doubled characters)")
    if "SDL_GetKeyFromScancode(event.key.scancode, event.key.mod, false)" not in keydown:
        bad.append("CHAR-PASS: the type-ahead pass must keep the layout's shifted ASCII (SDL_GetKeyFromScancode)")

    # NO-COMPOSE
    editing = popout[popout.find("case SDL_EVENT_TEXT_EDITING:"):]
    editing = editing[:editing.find("break;\n    }")]
    pw_at = editing.find("textInputMode() == LLWindow::ETextInputMode::Password")
    if pw_at < 0 or pw_at > editing.find("updatePreedit("):
        bad.append("NO-COMPOSE: the pop-out's SDL_EVENT_TEXT_EDITING must not compose into a password field")

    # LINE-EDITOR
    upd = _function(line, "void LLLineEditor::updateAllowingLanguageInput()")
    if not re.search(r"mDrawAsterixes \? LLWindow::ETextInputMode::Password : LLWindow::ETextInputMode::Text", upd) \
            or "setTextInputMode(this" not in upd:
        bad.append("LINE-EDITOR: an asterisk field must ask for ETextInputMode::Password (updateAllowingLanguageInput)")
    focus = _function(line, "void LLLineEditor::setFocus(")
    if "allowLanguageTextInput(this, true)" in focus or "updateAllowingLanguageInput()" not in focus:
        bad.append("LINE-EDITOR: setFocus must take the mode from updateAllowingLanguageInput "
                   "(a plain allow turns a password back to text mode)")

    # LOGIN-CARD
    if not re.search(r'fieldId == "lpass" \|\| fieldId == "lpassv" \? FieldInput::Password', login_h):
        bad.append("LOGIN-CARD: sslogin::fieldInput must make lpass / lpassv password fields")
    ime = _function(card, "void applyIme()")
    if "sslogin::fieldInput(" not in ime or "ETextInputMode::Password" not in ime or "allowLanguageTextInput" in ime:
        bad.append("LOGIN-CARD: applyIme must ask for ETextInputMode::Password for the password (never text input off)")

    # RML-FIELDS
    for rel, text in ((NEWUI, newui), (NATIVE, native)):
        apply = _function(text, "void applyTextInput()")
        if '== "password"' not in apply or "ETextInputMode::Password" not in apply:
            bad.append("RML-FIELDS: %s applyTextInput must ask for Password for <input type=\"password\">" % rel)
        if "applyTextInput();" not in _function(text, "void onFocusReceived() override"):
            bad.append("RML-FIELDS: %s onFocusReceived must apply the field's text input mode" % rel)

    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "password fields: SDL password text input, char pass off, no composition"
