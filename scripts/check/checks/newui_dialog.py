"""The new interface's dialog rules (#703, the dialog audit and the owner's decisions of 2026-11-30).

Compiles scripts/check/test_newui_dialog.cpp with the host C++ compiler and runs it: Enter is the default and never a
destructive answer, Esc the safe answer (with a fallback when no button is named Cancel / Close / No), a dialog's
buttons laid out with the primary last and a notification's with it first (ssnewuidialogrules.h).

Source rules:
  CONFIRM  the confirm card plans every question through ssdialog::plan (a notification's buttons marked by
           ssdialog::destructive, a dialog card's by its Button::destructive); Enter answers the plan's enter (never
           a destructive answer), Esc its esc; a destructive button is drawn in the bad colour, never filled.
  PROMPTS  the destructive prompts the audit lists say what they do: Pose Studio's and Photo Studio's deletes
           (Delete), Reset layout (Reset), Put back (Put back); Photo Studio's delete has its own notification.
  PROFILE  Profile's Discard (while editing) asks first (ProfileDiscardChanges: Discard, the destructive action, and
           Keep editing, the Cancel).
  LOGIN    the login card's buttons are the kit's standard button (.nbtn, $controlH): no 40 dp .go; the certificate
           step's Enter / Esc choice comes from ssdialog::plan.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-dialog"
STAGE = "source"
DESCRIPTION = "dialog rules: Enter never destructive, Esc the safe answer, button order; wired in the confirm card, prompts, Profile, login"
GUARDS = "A destructive answer on Enter, a dead Esc, or a dialog whose primary is not last."

RULES = "indra/newview/ssnewuidialogrules.h"
TEST = "scripts/check/test_newui_dialog.cpp"
CONFIRM = "indra/newview/ssnewuiconfirm.cpp"
CONFIRM_H = "indra/newview/ssnewuiconfirm.h"
CONFIRM_DOCS = "indra/newview/ssnewuiconfirmdocs.h"
NOTIFICATIONS = "indra/newview/skins/default/xui/en/notifications.xml"
PHOTO = "indra/newview/slphotostudioeffectspage.cpp"
PROFILE = "indra/newview/ssnewuiprofile.cpp"
LOGIN_DOCS = "indra/newview/ssnewuilogindocs.h"
LOGIN_RULES = "indra/newview/ssnewuilogin.h"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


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


def _notification(xml, name):
    m = re.search(r'<notification\b[^>]*name="%s"(.*?)</notification>' % re.escape(name), xml, flags=re.S)
    return m.group(1) if m else ""


def source_rules(ctx):
    bad = []
    code = _code(_read(ctx, CONFIRM))
    if not code:
        return ["%s is missing" % CONFIRM]
    if '#include "ssnewuidialogrules.h"' not in _read(ctx, CONFIRM):
        bad.append("CONFIRM: %s must decide through ssnewuidialogrules.h" % CONFIRM)
    planned = "ssdialog::plan(" in _function(code, "void planButtons(")
    for fn in ("void fromNotification(", "void fromCard("):
        body = _function(code, fn)
        if "ssdialog::plan(" not in body and not (planned and "planButtons(" in body):
            bad.append("CONFIRM: %s must plan its buttons with ssdialog::plan" % fn.strip("( ").replace("void ", ""))
    if "ssdialog::destructive(" not in _function(code, "void fromNotification("):
        bad.append("CONFIRM: a notification's destructive answers must be marked by ssdialog::destructive")
    if not re.search(r"\bbool\s+destructive\b", _code(_read(ctx, CONFIRM_H))):
        bad.append("CONFIRM: SSNewUIConfirm::Card::Button needs a destructive flag")
    keys = _function(code, "bool SSNewUIConfirm::handleKey(")
    if "enterIndex" not in keys or "defaultIndex" in keys:
        bad.append("CONFIRM: Enter must answer the plan's enter (never a destructive answer), not the form's default")
    if 'data-class-bad="b.bad"' not in _read(ctx, CONFIRM_DOCS):
        bad.append("CONFIRM: a destructive button must be drawn in the bad colour (data-class-bad=\"b.bad\")")

    xml = _read(ctx, NOTIFICATIONS)
    for name, word in (("SLPoseStudioConfirmDelete", "Delete"), ("SLPhotoStudioConfirmFxDelete", "Delete"),
                       ("NewUIResetLayout", "Reset"), ("FirstRunConfirmUndo", "Put back")):
        if 'yestext="%s"' % word not in _notification(xml, name):
            bad.append("PROMPTS: %s's action must say %s (its destructive answer)" % (name, word))
    if '"SLPhotoStudioConfirmFxDelete"' not in _function(_code(_read(ctx, PHOTO)), "void SLPhotoStudioEffectsPage::onPresetDelete("):
        bad.append("PROMPTS: Photo Studio's preset delete must ask SLPhotoStudioConfirmFxDelete (Delete, not a generic Yes)")

    discard = _notification(xml, "ProfileDiscardChanges")
    if not re.search(r'<button[^>]*name="Discard"[^>]*text="Discard"', discard) or \
            not re.search(r'<button[^>]*name="Cancel"[^>]*text="Keep editing"', discard):
        bad.append("PROFILE: notifications.xml needs ProfileDiscardChanges with Discard and Keep editing (named Cancel)")
    if "ssprofile::discardQuestion(" not in _code(_read(ctx, PROFILE)):
        bad.append("PROFILE: the new Profile's Discard must ask first, in its window (ssprofile::discardQuestion, decision 26)")

    docs = _read(ctx, LOGIN_DOCS)
    if re.search(r'class="go\b', docs) or re.search(r"#card \.go\b", docs):
        bad.append("LOGIN: the login card's buttons must be the kit's .nbtn (no 40 dp .go)")
    if re.search(r"\.nbtn(?:[.:][\w-]+)*\s*\{[^}]*(?<![-\w])height:\s*(?!\$controlH)\d", docs):
        bad.append("LOGIN: a login button keeps the kit's height ($controlH)")
    if "ssdialog::plan(" not in _function(_code(_read(ctx, LOGIN_RULES)), "inline int certKeyChoice("):
        bad.append("LOGIN: the certificate step's Enter / Esc choice must come from ssdialog::plan")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(RULES)):
        result.fail("%s is missing" % RULES)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: dialog rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_dialog")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    problems = source_rules(ctx)
    for p in problems:
        result.fail(p)
    if not problems:
        result.summary = ("dialog rule tests pass; " if tested else "") + "confirm card, prompts, Profile and login wired"
