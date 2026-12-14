"""Report a problem (formerly Logs & Reports) in the native Settings: the screenshot preview appears, and notes do not overlap rows.

Owner report 2026-11-28, Settings > Logs & Reports (now the "Report a problem" page):
  1. "I don't see the screenshot it's supposed to take for a report." The capture ran (rawSnapshot in
     the log), but the page asked the atlas for its picture once, in a full pass, before the picture
     was on the GPU; a waiting picture uploads only while it is asked for (ssrmluiwaiting.h) and
     nothing asked again, so no preview ever appeared (Retake and the interface box likewise).
  2. "Overlapping text in a lot of places." Every text note (a label, a status line) was laid out with
     "flex: 1 1 100%" inside the card's flex column: the box collapsed to its padding and its text was
     drawn over the next row.

Compiles scripts/check/test_newui_prefs_report.cpp with the host C++ compiler and runs it (the preview
tracker: pending, shown once, given up once after 10 s, a new shot restarting; the preview card's tabs,
frame and escaping; an empty output text hidden instead of its "Status text" label).

Source rules:
  POLL    ssnewuiprefs.cpp polls mSession.screenshot(now) between full passes on the tabs that show the
          preview and rebuilds the page when it changes; the full pass renders ssprefs::screenshotPreview
          and sets #reportShotFrame in place when the rows are kept (a field being typed in).
  ASK     SSNewUIPrefsSession::screenshot asks the atlas through the tracker (ask/settle) and logs the
          outcome once per shot (available, or given up and why).
  SHOT    LLFloaterReportBug::takeScreenshot starts a new generation after its frame-recording deferral.
  NOTE    a text row is a .snote line; the Settings document lays it out at its own height (a block card
          body, or flex: 0 0 auto in a flex column), never the shrinkable "flex: 1 1 100%".
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-prefs-report"
STAGE = "source"
DESCRIPTION = "Settings > Report a problem: the screenshot preview is polled until it shows; notes never overlap rows"
GUARDS = ("A report screenshot preview that never appears (asked for once, before it was on the GPU), and "
          "Settings notes drawn over the row below them.")

HEADER = "indra/newview/ssnewuiprefsreport.h"
TEST = "scripts/check/test_newui_prefs_report.cpp"
PAGE = "indra/newview/ssnewuiprefs.cpp"
ADAPTER = "indra/newview/ssnewuiprefsadapter.cpp"
REPORT = "indra/newview/llfloaterreportbug.cpp"
DOCS = "indra/newview/ssnewuiwindowdocs.h"
VIEW = "indra/newview/ssnewuiprefsview.h"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _body(text, signature):
    start = text.find(signature)
    if start < 0:
        return ""
    brace = text.find("{", start)
    depth = 0
    for i in range(brace, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[brace:i + 1]
    return ""


def source_rules(ctx):
    bad = []
    page = _read(ctx, PAGE)
    light = page.find('VK_UI_HITCH_SCOPE("vk_uiSettingsLight")')
    poll = page.find("mSession.screenshot(now)!=mShot")
    if poll < 0 or light < 0 or poll > light:
        bad.append("POLL: %s must poll mSession.screenshot(now) between full passes (before the light path returns)" % PAGE)
    if "ssprefs::screenshotPreview(mFilter, mShot)" not in page:
        bad.append("POLL: %s's full pass must render ssprefs::screenshotPreview" % PAGE)
    if 'GetElementById("reportShotFrame")' not in page:
        bad.append("POLL: %s must set the preview frame in place when the rows are kept" % PAGE)
    if "screenshotSource()" in page:
        bad.append("POLL: %s still asks for the picture once (screenshotSource)" % PAGE)
    adapter = _body(_read(ctx, ADAPTER), "ssprefs::ReportShot SSNewUIPrefsSession::screenshot(")
    for part, why in ((".observe(", "observe the shot's generation"), (".ask(", "ask through the tracker"),
                      (".settle(", "settle the outcome"), ("viewerImageSource(", "ask the atlas"),
                      ("LL_INFOS", "log when the preview is available"), ("LL_WARNS", "log when it is given up")):
        if part not in adapter:
            bad.append("ASK: SSNewUIPrefsSession::screenshot must %s" % why)
    shot = _body(_read(ctx, REPORT), "void LLFloaterReportBug::takeScreenshot()")
    defer = shot.find("doOnIdleOneTime(")
    generation = shot.find("++mShotGeneration;")
    if generation < 0 or defer < 0 or generation < defer:
        bad.append("SHOT: takeScreenshot must start a new generation after its deferral to idle")
    docs = _read(ctx, DOCS)
    prefs = docs[docs.find("kPrefsRml"):docs.find("kMetricMonitorRml")]
    # A text row is a .snote (ssprefs::row). It sits in the card's body (.pref-card-body,
    # .feature-config): a block body stacks it at its own height; a flex column body would need the
    # note to keep that height (flex: 0 0 auto), never the shrinkable "flex: 1 1 100%".
    if 'class=\\"snote\\"' not in _read(ctx, VIEW):
        bad.append("NOTE: %s's row() must emit a text as a .snote line (the rule below checks that class)" % VIEW)
    bodies = re.findall(r"^\.pref-card-body, \.feature-config \{([^}]*)\}", prefs, re.M)
    notes = re.findall(r"^\.snote \{([^}]*)\}", prefs, re.M)
    if not bodies or not notes:
        bad.append("NOTE: the Settings document must style the card body and .snote")
    elif "display: flex" in bodies[-1] and "flex: 0 0 auto" not in notes[-1]:
        bad.append("NOTE: in a flex-column card body a .snote must keep its own height (flex: 0 0 auto)")
    if re.search(r"^\.(?:snote|pref-note) \{[^}]*flex: 1 1 100%", prefs, re.M):
        bad.append("NOTE: a note must not be 'flex: 1 1 100%' (it collapses in the card's column)")
    return bad


def run(ctx, result):
    for rel in (HEADER, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the preview tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_prefs_report")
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
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("preview tests pass; " if tested else "") + \
            "the page polls the screenshot preview until it shows; notes keep their height"
