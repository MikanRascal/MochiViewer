"""The packaged viewer carries no developer-build code, split debug info or test files."""
import json
import os
import re

import framework

NAME = "package-production"
STAGE = "package"
DESCRIPTION = "no TESTCTL / diagnostic-shader strings, debug sections, .debug/.pdb/.dwo or shader caches in the package"
GUARDS = ("a developer build (make TESTCTL=1: control port, diagnostic shader twins) or an unstripped binary "
          "reaching users; symbols belong in the private store (doc/debug-symbols.md)")

# Strings that exist in a binary only when it was built with SLIPSTREAM_TESTCTL=ON (SL_TESTCTL / SL_DEV_BUILD).
DEV_MARKERS = (b"SLIPSTREAM_TESTCTL_PORT", b"kWorldDeferBaseClockSpv", b"lightProbe NO_LOCAL", b"gbufProbe NO_ALL",
               b"SLIPSTREAM_FATAL_HANDLER_TEST")
STRAY = re.compile(r"\.(debug|pdb|dwo|dwp|shaderbin|spv|ilk|exp)(\.zst)?$")
DEBUG_SECTION = re.compile(r"^\s*\[\s*\d+\]\s+\.(debug_info|debug_line|debug_abbrev|zdebug_info)\b", re.M)


OURS = ("do-not-directly-run-slipstream-bin", "SLPlugin", "libslwhisper.so", "libllwebrtc.so")


def official_build(ctx):
    """True when build_data.json carries a non-zero build number (CI release / beta / jetstream builds;
    local and ci-* dry-run builds are build 0, and `make TESTCTL=1` packages must still pass)."""
    try:
        with open(os.path.join(ctx.package, "build_data.json")) as f:
            version = json.load(f).get("Version", "")
        return version.split(".")[-1] not in ("", "0")
    except (OSError, ValueError):
        return False


def run(ctx, result):
    official = official_build(ctx)
    bins = framework.package_files(ctx, framework.BIN, framework.LIB, framework.PLUGINS)
    for path in bins:
        with open(path, "rb") as f:
            if f.read(4) != b"\x7fELF":
                continue
        ours = os.path.basename(path) in OURS
        if os.path.basename(path) == OURS[0]:
            with open(path, "rb") as f:
                data = f.read()
            for marker in DEV_MARKERS:
                if marker in data:
                    (result.fail if official else result.warn)(
                        "%s contains %s: a developer build (SLIPSTREAM_TESTCTL=ON) was packaged"
                        % (ctx.relative(path), marker.decode()))
            del data
        try:
            sections = framework._run("readelf", ["-S", "-W", path])
        except framework.ToolMissing:
            result.warn("readelf missing: debug sections not checked")
            continue
        if DEBUG_SECTION.search(sections):
            msg = ("%s still has .debug_info / .debug_line (strip -S did not run; symbols go to the private "
                   "store, not into the package)" % ctx.relative(path))
            (result.fail if ours else result.warn)(msg)
    stray = []
    for root, _dirs, files in os.walk(ctx.package):
        for name in files:
            if STRAY.search(name):
                stray.append(os.path.relpath(os.path.join(root, name), ctx.package))
    for s in stray:
        (result.fail if re.search(r"\.(debug|pdb|dwo|dwp)(\.zst)?$", s) else result.warn)(
            "%s is packaged (debug info / shader cache / build artefact)" % s)
    result.summary = "%d binaries, %d stray files (%s build)" % (len(bins), len(stray), "official" if official else "local")
