"""The new interface's notes, top centre (#703 task 13, board 2, decision 4, rules 9.2, 2.6, 9.1).

Compiles scripts/check/test_newui_notes.cpp (indra/newview/ssnewuinoticequeue.h) with the host C++
compiler, plain and with -ffast-math (the Windows build is /fp:fast), and runs it: where a notification
goes (note, card, request, stream, classic), at most two notes, 6 s with the last 0.4 s fading, ordering,
held in camera mode, the opacity text never "nan".

Source rules:
  TAKE     llscreenchannel.cpp asks SSNewUINotices::take before it shows a notification channel toast;
           ssnewui.cpp starts, reloads, syncs and stops the notes.
  ROUTE    the controller sorts through ssnote::routeOf and takes Route::Note as a note (Route::Card as a
           card: the newui-cards check).
  NOBELL   the controller never reads the classic chiclet counter or the well's count (notes never
           count on the bell).
  FOCUS    nothing takes the keyboard (rule 9.1): the controller never focuses an element and shows
           its document without focus; ssnewui.cpp's keepsKeyboard names the notes' document and
           press() asks it before deactivating the windows and gives a typing field its focus back.
  OWN      a press (left, right, middle, wheel) over a note stays on it: ssnewui.cpp's toRml and
           overBar know the notes' document.
  STRINGS  the snapshot confirmation's strings are in strings.xml and the local snapshot panel calls note().
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-notes"
STAGE = "source"
DESCRIPTION = "Notes top centre: routing, at most two, 6 s fade, ordering tested; channel hook, focus and presses wired"
GUARDS = "A friend coming online as a note, a request or a card as a note, three notes at once, a note that never leaves, a note that takes the keyboard."

HEADER = "indra/newview/ssnewuinoticequeue.h"
TEST = "scripts/check/test_newui_notes.cpp"
CONTROLLER = "indra/newview/ssnewuinotices.cpp"
CHANNEL = "indra/newview/llscreenchannel.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"
SNAP = "indra/newview/llpanelsnapshotlocal.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def source_rules(ctx):
    bad = []
    ch = _read(ctx, CHANNEL)
    if "SSNewUINotices::take(" not in ch or "NOTIFICATION_CHANNEL_UUID" not in ch:
        bad.append("TAKE: %s must ask SSNewUINotices::take for the notification channel's toasts" % CHANNEL)
    nu = _read(ctx, NEWUI)
    for needle in ("SSNewUINotices::instance().start(", "SSNewUINotices::instance().reload(", "SSNewUINotices::instance().sync(",
                   "SSNewUINotices::instance().stop()", '"newui-notices.rml"'):
        if needle not in nu:
            bad.append("TAKE: %s lacks %s" % (NEWUI, needle))
    c = _code(_read(ctx, CONTROLLER))
    if "ssnote::routeOf(" not in c or "Route::Note" not in c:
        bad.append("ROUTE: %s must sort through ssnote::routeOf and take Route::Note as a note" % CONTROLLER)
    for word in ("chiclet", "Chiclet", "getWellButton", "getCounter"):
        if word in c:
            bad.append("NOBELL: %s mentions %s (notes never count on the bell; never read the chiclet counter)" % (CONTROLLER, word))
    for m in re.findall(r"[>.]Focus\(", c):
        bad.append("FOCUS: %s focuses an element" % CONTROLLER)
    if "setKeyboardFocus" in c:
        bad.append("FOCUS: %s takes the keyboard focus" % CONTROLLER)
    for show in re.findall(r"->Show\(([^)]*)\)", c):
        if "FocusFlag::None" not in show:
            bad.append("FOCUS: %s shows a document with focus (Show(%s))" % (CONTROLLER, show))
    nuc = _code(nu)
    m = re.search(r"bool keepsKeyboard\([^)]*\)[^{]*\{(.*?)\n    \}", nuc + "\n", re.S) or re.search(r"bool keepsKeyboard\([^)]*\)[^;]*;", nuc)
    if not m or "SSNewUINotices::instance().ownsDocument" not in m.group(0):
        bad.append("FOCUS: %s keepsKeyboard must name the notes' document" % NEWUI)
    if "keepsKeyboard(" not in nuc.split("bool press(")[1] or "typing->Focus()" not in nuc:
        bad.append("FOCUS: %s press() must ask keepsKeyboard before deactivating windows and give a typing field its focus back" % NEWUI)
    own = nuc.split("bool toRml(")[1].split("bool overTools")[0] if "bool toRml(" in nuc else ""
    if "SSNewUINotices::instance().ownsDocument" not in own:
        bad.append("OWN: %s toRml must treat the notes' document as ours" % NEWUI)
    ob = nuc.split("bool overBar()")[1].split("bool keepsKeyboard")[0] if "bool overBar()" in nuc else ""
    if "SSNewUINotices::instance().ownsDocument" not in ob:
        bad.append("OWN: %s overBar must include the notes' document (right press)" % NEWUI)
    st = _read(ctx, STRINGS)
    for name in ("NewUINoteSnapshotSaved", "NewUINoteShowInFolder"):
        if 'name="%s"' % name not in st:
            bad.append("STRINGS: %s lacks %s" % (STRINGS, name))
    if "SSNewUINotices::instance().note(" not in _read(ctx, SNAP):
        bad.append("STRINGS: %s must confirm a saved snapshot as a note" % SNAP)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the notes' tests not run")
    else:
        for extra in ([], ["-ffast-math"]):  # the Windows build is /fp:fast
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_notes")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                                   + extra + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed:\n" + c.stdout + c.stderr)
                    return
                r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
                if r.returncode:
                    result.fail(r.stdout + r.stderr)
                    return
        tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("tests pass; " if tested else "") + "channel hook, routing, focus and presses wired"
