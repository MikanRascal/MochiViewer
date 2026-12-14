"""Production request evidence and retry policy against inert curl stages."""
import os
from pathlib import Path
import runpy
import subprocess
import tempfile
from checks._packages import include_flags, package_include

NAME = "http-write-retry"
STAGE = "source"
DESCRIPTION = "HTTP write retries require pre-request proof; ambiguous outcomes surface exactly once"
GUARDS = "#1729: replay after empty/partial writes, TLS/proxy ambiguity, redirects, zero-upload false proof"


def run(ctx, result):
    generator = runpy.run_path(ctx.path("scripts/check/http_write_retry_fixture.py"))["fixture"]
    try:
        with tempfile.TemporaryDirectory(prefix="http-write-retry-") as temporary:
            source = Path(temporary) / "retry.cpp"
            source.write_text(generator(ctx.root))
            (Path(temporary) / "lldefs.h").write_text("// inert platform boundary\n")
            binary = str(Path(temporary) / "retry")
            compiled = subprocess.run(
                [os.environ.get("CXX", "c++"), "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror",
                 "-Wno-reorder", "-Wno-sign-compare", "-Wno-unused-parameter", "-I" + temporary,
                 "-I" + ctx.path("indra/llcorehttp"), "-I" + ctx.path("indra/llcommon"), *include_flags(ctx, "curl/curl.h"),
                 str(source), "-o", binary],
                capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            executed = subprocess.run([binary], capture_output=True, text=True, timeout=20)
            if executed.returncode:
                result.fail(executed.stdout + executed.stderr)
                return
            transport = Path(ctx.path("indra/llcorehttp/_httplibcurl.cpp")).read_text()
            if "op->recordRequestResult(handle, status);" not in transport:
                result.fail("request/policy CPU cases passed, but production transport result hook is pending #1737 window")
                return
            result.summary = executed.stdout.strip() + "; Pending terminal host remains qualified #1737 contract"
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        result.fail(str(error))
