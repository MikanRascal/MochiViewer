"""Exercise the production event-poll client without a viewer or live traffic."""
from pathlib import Path
import subprocess
import sys

NAME = "event-poll"
STAGE = "source"
DESCRIPTION = "bounded event-poll recovery, single flight, main-handler ack, allocation safety"
GUARDS = "#1726/#1737: dead/hot polls, overlapping watchdogs, early ack, partial handler replay"


def run(ctx, result):
    root = Path(ctx.root)
    for script, args in (("eventpoll_1726_fixture.py", ["--allocation-failures"]),
                         ("eventpoll_1726_instrumentation.py", [])):
        try:
            completed = subprocess.run([sys.executable, "-I", str(root / "scripts/check" / script), *args],
                                       capture_output=True, text=True, timeout=120)
        except subprocess.TimeoutExpired:
            result.fail(script + " exceeded its CPU fixture deadline")
            return
        if completed.returncode:
            result.fail(script + ": " + (completed.stdout + completed.stderr)[-6000:])
            return
    result.summary = "entire production client, bounded state, fault injection and actual #1725 metrics passed"
