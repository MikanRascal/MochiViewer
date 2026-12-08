"""Actual AIS failure caller; model/coroutine/read admission are inert boundaries."""
import os
from pathlib import Path
import re
import runpy
import subprocess
import tempfile

NAME = "ais-write-reconcile"
STAGE = "source"
DESCRIPTION = "Failed AIS writes: bounded atomic read reconciliation and original callbacks"
GUARDS = "#1729: stale model after uncertain write, duplicate mutation or suppressed failure callback"


def execute(root, admission=None, source=None):
    root = Path(root)
    extract = runpy.run_path(str(root / "scripts/check/checks/http_policy_core.py"))["body"]
    if admission is None:
        header = root / "indra/llcommon/lladmission.h"
        if not header.exists():
            raise ValueError("approved force-read component not integrated; caller boundary alone is not integration proof")
        admission = header.read_text()
        fetch = (root / "indra/newview/llinventorymodelbackgroundfetch.h").read_text()
        if "requestFolderResync(" not in fetch:
            raise ValueError("force-read admission API missing")
    if source is None:
        source = (root / "indra/newview/llaisapi.cpp").read_text()
    commands = re.search(r'typedef enum \{\s*COPYINVENTORY,.*?\} COMMAND_TYPE;',
                         (root / "indra/newview/llaisapi.h").read_text(), re.S)[0]
    unit = (root / "scripts/check/ais_write_reconcile_fixture.cpp.in").read_text()
    unit = unit.replace("// ACTUAL_COMMANDS", commands)
    unit = unit.replace("// ACTUAL_RECONCILIATION", extract(source, "void requestAISWriteReconciliation("))
    unit = unit.replace("// ACTUAL_CALLER", extract(source, "void AISAPI::InvokeAISCommandCoroEx("))
    wait = extract(source, "LLSD AISAPI::invokeWithAdmissionWait(") if "LLSD AISAPI::invokeWithAdmissionWait(" in source else ""
    unit = unit.replace("// ACTUAL_LOCAL_WAIT", wait)
    with tempfile.TemporaryDirectory(prefix="ais-write-reconcile-") as temporary:
        path = Path(temporary)
        (path / "lladmission.h").write_text(admission)
        (path / "lluuid.h").write_text("// LLUUID is an inert value boundary in this fixture.\n")
        (path / "lldefs.h").write_text("// No platform dependency in HttpOptions.\n")
        (path / "caller.cpp").write_text(unit)
        binary = str(path / "caller")
        compiled = subprocess.run(
            [os.environ.get("CXX", "c++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
             "-Wno-reorder", "-I" + temporary, "-I" + str(root / "indra/llcorehttp"),
             str(path / "caller.cpp"), "-o", binary], capture_output=True, text=True, timeout=60)
        if compiled.returncode:
            raise ValueError(compiled.stdout + compiled.stderr)
        executed = subprocess.run([binary], capture_output=True, text=True, timeout=15)
        if executed.returncode:
            raise ValueError(executed.stdout + executed.stderr)
        return executed.stdout.strip()


def run(ctx, result):
    try:
        result.summary = execute(ctx.root)
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        result.fail(str(error))
