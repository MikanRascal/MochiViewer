"""Execute integrated texture retry/owned callback methods without a viewer."""
import subprocess
import sys
NAME = "http-texture-retry"
STAGE = "source"
DESCRIPTION = "actual texture result/body commit, wake debt, shared retry budget and valid404 reroute"
GUARDS = "Multiplicative transport/semantic retries; one-shot callback loss after OOM; missing-origin loops."
def run(ctx, result):
    try:
        checked = subprocess.run([sys.executable, "-I", "-u", "-X", "cpu_count=1",
                                  ctx.path("scripts/check/net1733_texture_fixture.py")],
                                 capture_output=True, text=True, timeout=120)
        if checked.returncode:
            result.fail(checked.stdout + checked.stderr)
            return
    except (OSError, subprocess.TimeoutExpired) as error:
        result.fail(str(error)); return
    result.summary = "actual worker/response/atomic refs/options: heap-disabled commit, duplicate/stale callbacks, retained wake, shared budget, bounded404/cache retry PASS; scheduling/storage are doubles"
