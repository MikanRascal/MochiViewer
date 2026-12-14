"""CPU-only fixtures for the actual UI recorder; no viewer or Vulkan device."""
import os
import runpy
import shutil
import subprocess
import tempfile

NAME = "ui-record-cost"
STAGE = "source"
DESCRIPTION = "UI detail gating and retained recording costs"
GUARDS = "No disabled detail clocks, stale descriptors, premature resource reuse or per-draw texture scans"


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for CPU-only recorder fixtures")
        return
    with tempfile.TemporaryDirectory() as directory:
        executable = os.path.join(directory, "ui-scopes")
        proc = subprocess.run([compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
                               "-I" + ctx.path("indra/newview"), ctx.path("scripts/check/test_ui_record_scopes.cpp"),
                               "-o", executable], capture_output=True, text=True)
        if proc.returncode:
            result.fail(proc.stdout + proc.stderr)
            return
        proc = subprocess.run([executable], capture_output=True, text=True, timeout=15)
        if proc.returncode:
            result.fail(proc.stdout + proc.stderr)
            return
    generator = runpy.run_path(ctx.path("scripts/check/ui_record_fixture.py"))["fixture"]
    with tempfile.TemporaryDirectory() as directory:
        source = os.path.join(directory, "recorder.cpp")
        with open(source, "w") as stream:
            stream.write(generator(ctx.root))
        executable = os.path.join(directory, "recorder")
        proc = subprocess.run([compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
                               "-Wno-missing-field-initializers", "-I" + ctx.path("indra/newview"),
                               source, "-o", executable], capture_output=True, text=True)
        if proc.returncode:
            result.fail(proc.stdout + proc.stderr)
            return
        proc = subprocess.run([executable], capture_output=True, text=True, timeout=15)
        if proc.returncode:
            result.fail(proc.stdout + proc.stderr)
            return
    result.summary = "actual scope gating; production capture/snapshot/retirement: " + proc.stdout.strip().replace("\n", "; ")
