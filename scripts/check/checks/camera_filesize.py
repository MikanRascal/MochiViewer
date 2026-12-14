"""Camera mode shows a shot's file size (#703, decision 9.1, board 11).

Compiles scripts/check/test_camera_filesize.cpp with the host C++ compiler and runs it: MB with one decimal
(rounded up), KB under 1 MB, the "Warn above" steps and the over-the-limit decision, the joined lines.

Source rules:
  NOTE   the camera mode note after a shot has two lines (name, then pixels and size), carries no Show in
         folder link; the review card and the thumbnails say the size; the limit is off by default.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "camera-filesize"
STAGE = "source"
DESCRIPTION = "camera mode's file size after a shot: format, limit, two-line note, card line, thumbnail tip (tests)"
GUARDS = "A size that hides an overshoot, a limit on by default, a note that is back to one line or still offers Show in folder."

HEADER = "indra/newview/sscamerafilesize.h"
TEST = "scripts/check/test_camera_filesize.cpp"
VIEW = "indra/newview/sscameraview.cpp"
MODEL = "indra/newview/sscameramodel.cpp"
REVIEW = "indra/newview/sscamerareview.cpp"
SETTINGS = "indra/newview/app_settings/settings.xml"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    view, model, review = _read(ctx, VIEW), _read(ctx, MODEL), _read(ctx, REVIEW)
    settings, strings = _read(ctx, SETTINGS), _read(ctx, STRINGS)
    note = re.search(r'<div id="saved"[^\n]*\n?', view)
    note = note.group(0) if note else ""
    if "savedMeta" not in note:
        bad.append("NOTE: the note after a shot needs its second line ({{savedMeta}})")
    if "folder()" in note or "folderLabel" in note:
        bad.append("NOTE: camera mode's note has no Show in folder (it is on the review card)")
    if "sscamerafilesize.h" not in view or "sscamsize::" not in view:
        bad.append("VIEW: sscameraview.cpp must format sizes through sscamsize (the tested code)")
    if "getDataSize()" not in model or "setBytes" not in model:
        bad.append("MODEL: capture() must pass the encoded byte count to the review")
    if "bytes" not in review:
        bad.append("REVIEW: a shot keeps its size in bytes")
    m = re.search(r"<key>SLCameraModeWarnAbove</key>.*?<key>Value</key>\s*<integer>(\d+)</integer>", settings, re.S)
    if not m:
        bad.append("SETTING: SLCameraModeWarnAbove is missing")
    elif m.group(1) != "0":
        bad.append("SETTING: the limit is off by default (0)")
    for s in ("CameraModeFileSizeMB", "CameraModeFileSizeKB", "CameraModeOverLimit", "CameraModeOverLimitCard", "CameraModeWarnAbove"):
        if 'name="%s"' % s not in strings:
            bad.append("STRINGS: %s is missing" % s)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: file size tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_camera_filesize")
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
        result.summary = "tests pass; the note, card, thumbnails and limit follow decision 9.1"
