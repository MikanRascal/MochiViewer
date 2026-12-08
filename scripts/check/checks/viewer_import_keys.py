"""Regression guard for the viewer importer's key bindings (#1609, #1622, #1659, #1697).

  * compiles scripts/check/test_viewer_import_keys.cpp against indra/newview/slviewerimportkeys.cpp
    (host compiler, system expat) and runs it on the shipped key_bindings.xml: every key mode
    has a name, a written file has each mode block once and keeps <commands> and anything else
    it does not interpret, a file damaged by an import before the fix (no <flycam>, two
    <first_person>) is read and repaired, malformed or hostile files are refused without crashing;
  * reads the viewer source for what the fixture cannot see: the importer's mode enum matches
    LLViewerInput's, the importer reads and writes through the tested core, enum-indexed name
    tables in the importer are unsized (a sized table compiles with a hole that reads as null),
    and LLViewerInput restores a missing <flycam> block whatever the file's version.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "viewer-import-keys"
STAGE = "source"
DESCRIPTION = "viewer import: key_bindings.xml read / write core, mode table, damaged-file repair (#1609)"
GUARDS = ("A key binding import crashing on a mode without a name, dropping <flycam>, <commands> or "
          "controller bindings, writing a mode block twice, or failing on another viewer's malformed file.")

PLAN = "indra/newview/slviewerimportplan.cpp"
CORE = "indra/newview/slviewerimportkeys.cpp"
CORE_H = "indra/newview/slviewerimportkeys.h"
TEST = "scripts/check/test_viewer_import_keys.cpp"
SHIPPED = "indra/newview/app_settings/key_bindings.xml"
INPUT_H = "indra/newview/llviewerinput.h"
INPUT_CPP = "indra/newview/llviewerinput.cpp"
IMPORT_SOURCES = ("indra/newview/slviewerimportplan.cpp", "indra/newview/slviewerimportcore.cpp",
                  "indra/newview/slviewerimportkeys.cpp", "indra/newview/slfloaterviewerimport.cpp")


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def enum_names(text, enum_re):
    m = re.search(enum_re, text, re.S)
    if not m:
        return None
    body = re.sub(r"//[^\n]*", "", m.group(1))
    return [n.split("=")[0].strip() for n in body.split(",") if n.strip()]


def run_fixture(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: key binding fixtures not run")
        return False
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_viewer_import_keys")
        c = subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-I" + ctx.path("indra/newview"),
                            ctx.path(TEST), ctx.path(CORE), "-o", exe, "-lexpat"],
                           capture_output=True, text=True)
        if c.returncode:
            out = c.stdout + c.stderr
            if "expat.h" in out or "cannot find -l" in out:
                result.warn("expat development files not found: key binding fixtures not run")
                return False
            result.fail("compile failed:\n" + out)
            return False
        r = subprocess.run([exe, ctx.path(SHIPPED)], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return False
    return True


def check_viewer(ctx, result):
    ours = enum_names(read(ctx, CORE_H), r"enum\s+EKeyMode\s*\{(.*?)\}")
    theirs = enum_names(read(ctx, INPUT_H), r"enum\s+e_keyboard_mode\s*\{(.*?)\}")
    if not ours or not theirs:
        result.fail("could not read EKeyMode (%s) or EKeyboardMode (%s)" % (CORE_H, INPUT_H))
    elif [n.replace("KEY_MODE_", "MODE_") for n in ours] != theirs:
        result.fail("%s EKeyMode %s does not match LLViewerInput's EKeyboardMode %s" % (CORE_H, ours, theirs))

    plan = read(ctx, PLAN)
    for needle, why in (('#include "slviewerimportkeys.h"', "the importer must use the tested key file core"),
                        ("parseKeyBindings(", "key_bindings.xml must be read by the tested parser"),
                        ("writeKeyBindings(", "key_bindings.xml must be written by the tested writer"),
                        ("addMissingModes(", "a user file without a mode block (an earlier import's) must be repaired"),
                        ("(int)KEY_MODE_COUNT == (int)MODE_COUNT", "the importer's mode enum must be asserted against LLViewerInput's"),
                        ("keyModeLabel(", "mode names must come from the core's table")):
        if needle not in plan:
            result.fail("%s: %s" % (PLAN, why))
    for banned in ("MODE_TAGS", "MODE_LABELS", "keepCommandsSection"):
        if banned in plan:
            result.fail("%s: %s is back; mode names and kept sections belong to slviewerimportkeys" % (PLAN, banned))

    # Name tables indexed by an enum: unsized, so a missing entry fails to compile.
    sized = re.compile(r"^\s*(?:static\s+)?(?:const\s+)?[\w:]+(?:\s*\*)?\s*(?:const\s+)?\w+\s*\[\s*[A-Z_]*COUNT\s*\]\s*=\s*\{", re.M)
    for rel in IMPORT_SOURCES:
        if not os.path.exists(ctx.path(rel)):
            continue
        for m in sized.finditer(read(ctx, rel)):
            line = read(ctx, rel).count("\n", 0, m.start()) + 1
            result.fail("%s:%d: enum-indexed table with an explicit size (use [] and a static_assert)" % (rel, line))

    if "slviewerimportkeys.cpp" not in read(ctx, "indra/newview/CMakeLists.txt"):
        result.fail("indra/newview/CMakeLists.txt: slviewerimportkeys.cpp is not built")

    inp = read(ctx, INPUT_CPP)
    if "if (!keys.flycam.isProvided())" not in inp:
        result.fail("%s: a key_bindings.xml without <flycam> must get the shipped flycam bindings "
                    "whatever its xml_version (files written by imports before #1609 was fixed)" % INPUT_CPP)


def run(ctx, result):
    for rel in (CORE, CORE_H, TEST, PLAN, SHIPPED):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing (viewer import key bindings)" % rel)
            result.summary = "viewer import key core missing"
            return
    ran = run_fixture(ctx, result)
    check_viewer(ctx, result)
    result.summary = "fixtures + source rules" if ran else "source rules (fixtures not run)"
