"""Production HTTP worker entry/refcount code, with the heap unavailable."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from checks.http_allocation import fragment

NAME = "http-worker-entry"
STAGE = "source"
DESCRIPTION = "HTTP worker reference guard: allocation-free entry, one-shot release on return/unwind"
GUARDS = "Allocating worker-exit registration aborts before service recovery or leaks the worker reference."


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for production HTTP worker-entry fixture")
        return
    root = Path(ctx.root)
    core = root / "indra/llcorehttp"
    reference = (core / "_refcounted.h").read_text()
    start = reference.index("class RefCounted\n{")
    end = reference.index("/**\n * boost::intrusive_ptr", start)
    production_reference = reference[start:end]
    template = (root / "scripts/check/test_http_worker_entry.cpp").read_text()
    template = template.replace("// INSERT_REFERENCE\n", production_reference + "\n")
    template = template.replace("// INSERT_ENTRY\n", fragment(core / "_thread.h", "    void run()") + "\n")
    template = template.replace("// INSERT_DESTRUCTOR\n", fragment(core / "_refcounted.cpp", "RefCounted::~RefCounted()") + "\n")
    scratch = Path(os.environ.get("TMPDIR", ctx.path("agents/.net-1737-fixture-tmp")))
    scratch.mkdir(parents=True, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="http-worker-entry-", dir=scratch) as temporary:
            source = Path(temporary) / "entry.cpp"
            binary = Path(temporary) / "entry"
            source.write_text(template)
            compiled = subprocess.run(
                [compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(binary)],
                capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            tested = subprocess.run([str(binary)], capture_output=True, text=True, timeout=10)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr)
                return
    except subprocess.TimeoutExpired:
        result.fail("worker-entry fixture exceeded bounded serial CPU execution")
        return
    result.summary = "actual run() and RefCounted methods: no heap on entry, one invocation/release, late-owner drop, exception cleanup"
