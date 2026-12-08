"""Actual scheduler: owner-independent HTTP pacing, owner-only UDP and bounded waits."""
from pathlib import Path
import subprocess
import sys

NAME = "http-paced-scheduler"
STAGE = "source"
DESCRIPTION = "paced HTTP completes owner OFF/ON; native wake races, bounded fallback and unchanged UDP phases"
GUARDS = "Frame-bound HTTP with transport ownership OFF, early-wake spin, or accidental legacy UDP timer service."


def run(ctx, result):
    try:
        tested = subprocess.run([sys.executable, "-I", "-u", "-X", "cpu_count=1",
                                 str(Path(ctx.path("scripts/check/test_http_pacing.py")))],
                                capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired:
        result.fail("bounded scheduler CPU fixture timed out")
        return
    if tested.returncode:
        result.fail(tested.stdout + tested.stderr)
        return
    result.summary = "actual helpers + six callers: owner modes, idle/spurious/unavailable wakes, races, lifetime/teardown, no UDP OFF"
