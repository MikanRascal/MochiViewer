"""The new interface's status area (#703, decision 1, board 1).

Compiles scripts/check/test_newui_status_levels.cpp with the host C++ compiler, with and without
-ffast-math (the Windows build is /fp:fast: no "nan" in the status), and runs it.

Source rules:
  DEFAULTS  settings.xml: the default set is L$, camera and graphics presets, gestures, media, volume,
            the frame rate and the clock; parcel, ping / packet loss and bandwidth are off.
  ORDER     the document's parts are in board 1's order, the clock rightmost; no "more" part.
  CHIP      the L$ part is one run, "L$1,250", with a chevron; the clock reads SLT.
  LEVELS    the controller takes its colours and readings from ssnewuistatuslevels.h.
  BANDS     the frame rate's bands are blue ($best, not the purple accent) from 60, green from 45, yellow from 25, red below.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-status"
STAGE = "source"
DESCRIPTION = "status area: default set and order, L$ chip, SLT clock, no more part; levels and NaN readings tested"
GUARDS = "A crowded status area, a clock in PST, a status reading nan, a part that comes back in the wrong place."

HEADER = "indra/newview/ssnewuistatuslevels.h"
TEST = "scripts/check/test_newui_status_levels.cpp"
DOCS = "indra/newview/ssnewuistatusdocs.h"
CPP = "indra/newview/ssnewuistatus.cpp"
SETTINGS = "indra/newview/app_settings/settings.xml"
STYLE = "indra/newview/ssnewuikitstyle.cpp"

ORDER = ["st-parcel", "st-net", "st-bw", "st-money", "st-camera", "st-presets", "st-gestures", "st-media", "st-volume",
         "st-fps", "st-time"]
DEFAULTS = {"UINewStatusParcel": 0, "UINewStatusNet": 0, "ShowNetStats": 0, "ShowStatusBarFPS": 1, "UINewStatusTime": 1,
            "UINewStatusBalance": 1, "UINewStatusMedia": 1, "UINewStatusVolume": 1, "UINewStatusPresets": 1,
            "GestureSetsShowStatusBarIcon": 1, "UINewStatusBar": 1}


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    settings = _read(ctx, SETTINGS)
    for name, want in DEFAULTS.items():
        m = re.search(r"<key>%s</key>\s*<map>.*?<key>Value</key>\s*<integer>(\d)</integer>" % name, settings, flags=re.S)
        if not m:
            bad.append("DEFAULTS: %s has no default in settings.xml" % name)
        elif int(m.group(1)) != want:
            bad.append("DEFAULTS: %s defaults to %s, board 1 wants %d" % (name, m.group(1), want))

    docs = _read(ctx, DOCS)
    rml = re.search(r'kStatusRml = R"rml\((.*?)\)rml"', docs, flags=re.S)
    rml = rml.group(1) if rml else ""
    at = [rml.find('id="%s"' % i) for i in ORDER]
    for i, a in zip(ORDER, at):
        if a < 0:
            bad.append("ORDER: the status document lacks #%s" % i)
    found = [a for a in at if a >= 0]
    if found != sorted(found):
        bad.append("ORDER: the parts must run %s" % ", ".join(ORDER))
    if "st-more" in rml or "i-more" in rml or "click('more')" in rml:
        bad.append("ORDER: the more part is gone (decision 1); its rows are in the Menu and the command surface")
    money = re.search(r'id="st-money".*?\n', rml)
    if not money or "{{balance}}" not in money.group(0) or 'class="chev down"' not in money.group(0):
        bad.append("CHIP: #st-money must be one run {{balance}} with a chevron")
    elif "L$" in money.group(0):
        bad.append("CHIP: the L$ is part of the balance run (L$1,250), not a separate caption")

    cpp = _read(ctx, CPP)
    if "SLT" not in cpp:
        bad.append("CHIP: the clock must read SLT (ssnewuistatus.cpp)")
    if 'getString("time' in cpp:
        bad.append("CHIP: the classic time strings end in the zone name (PST), not SLT")
    for call in ("ssstatus::fpsLevel(", "ssstatus::pingLevel(", "ssstatus::lossLevel(", "ssstatus::reading("):
        if call not in cpp:
            bad.append("LEVELS: %s must use %s" % (CPP, call))
    fps = re.search(r'<span class="v"[^>]*>\{\{fps\}\}</span>', rml)
    fps = fps.group(0) if fps else ""
    for cls, level in (("best", 5), ("good", 1), ("warn", 2), ("bad", 3)):
        if 'data-class-%s="fpsLevel == %d"' % (cls, level) not in fps:
            bad.append("BANDS: the frame rate takes .%s at level %d (ssstatus::levelClass)" % (cls, level))
    style = _read(ctx, STYLE)
    for cls, token in (("best", "best"), ("good", "good"), ("warn", "warn"), ("bad", "bad")):
        if not re.search(r"\.%s\s*\{\s*color:\s*\$%s;" % (cls, token), style):
            bad.append("BANDS: .%s must be $%s (blue, green, yellow, red)" % (cls, token))
    if "fpsLevel == 4" in rml or "ssstatus::fpsLevel(raw, " in cpp or "renderedRate" in cpp:
        bad.append("BANDS: one scale, on the shown rate: with frames generated the frame rate takes the shown rate's band (owner, 2026-11-29)")
    if "std::isfinite" in cpp:
        bad.append("LEVELS: std::isfinite folds to true under /fp:fast; use ssstatus::measured")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the level tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for tag, flags in (("plain", []), ("fast", ["-ffast-math"])):
                exe = os.path.join(tmp, "test_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", *flags, "-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s build: %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("level tests pass (also -ffast-math); " if tested else "") + "defaults, order, L$ chip and SLT clock hold"
