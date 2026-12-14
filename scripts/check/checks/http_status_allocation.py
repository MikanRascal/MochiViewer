"""First-use allocation-free HTTP status, compiled from the production definition."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

NAME = "http-status-allocation"
STAGE = "source"
DESCRIPTION = "HTTP emergency status: no allocation on first use, copying, codes and uncertainty"
GUARDS = "Reporting HE_BAD_ALLOC allocates, metadata aliases change, or uncertain writes lose their outcome marker."


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for production status fixture")
        return
    core = Path(ctx.path("indra/llcorehttp"))
    source = (core / "httpcommon.h").read_text()
    errors = source[source.index("enum HttpError\n{"):source.index("}; // end enum HttpError") + 2]
    status = source[source.index("struct HttpStatus\n{"):source.index("}; // end struct HttpStatus") + 2]
    implementation = (core / "httpcommon.cpp").read_text()
    start = implementation.index("HttpStatus::operator U32() const")
    numeric = implementation[start:implementation.index("\n}\n", start) + 3]
    template = Path(ctx.path("scripts/check/test_http_status_allocation.cpp")).read_text()
    template = template.replace("// INSERT_STATUS\n", errors + "\n" + status + "\n" + numeric + "\n")
    scratch = Path(os.environ.get("TMPDIR", ctx.path("agents/.net-1737-fixture-tmp")))
    scratch.mkdir(parents=True, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="http-status-allocation-", dir=scratch) as temporary:
            path = Path(temporary) / "status.cpp"
            binary = Path(temporary) / "status"
            path.write_text(template)
            compiled = subprocess.run(
                [compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror", str(path), "-o", str(binary)],
                capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            tested = subprocess.run([str(binary)], capture_output=True, text=True, timeout=10)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr)
                return
    except subprocess.TimeoutExpired:
        result.fail("status fixture exceeded bounded serial CPU time")
        return
    result.summary = "actual HttpStatus definition: heap denied on first use/copy/clone/codes; ordinary metadata aliases preserved"
