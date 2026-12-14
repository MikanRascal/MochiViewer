"""Whole-body-or-refusal for the actual LLSD upload/stream/ingress bridge."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from checks.http_allocation import fragment, header
from checks.http_facade_admission import fixture as ingress_fixture

NAME = "http-serialization-admission"
STAGE = "source"
DESCRIPTION = "LLSD POST/PUT/PATCH: complete body before admission; stream, allocation and byte-capacity failure preserve callback"
GUARDS = "A formatter short write submits a truncated mutation, leaks its temporary body, or consumes the source callback."


def fixture(root):
    root = Path(root)
    source = ingress_fixture(root)
    source = source[:source.rindex("int main()")]
    core = root / "indra/llcorehttp"
    host = (root / "scripts/check/http_serialization_fixture.cpp.in").read_text()
    methods = "\n".join(fragment(root / "indra/llmessage/llcorehttputil.cpp", "HttpHandle request" + verb + "WithLLSD(")
                        for verb in ("Post", "Put", "Patch"))
    return source + "\n" + host.replace("@STREAM_HEADER@", header(core / "bufferstream.h")).replace(
        "@STREAM_SOURCE@", header(core / "bufferstream.cpp")).replace("@METHODS@", methods)


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for whole-body admission fixture")
        return
    scratch = os.environ.get("TMPDIR") or os.path.expanduser("~/.cache/slipstream-build-tmp/net-1734-checks")
    os.makedirs(scratch, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="net-1734-serialize-", dir=scratch) as directory:
            cpp, binary = Path(directory) / "serialization.cpp", Path(directory) / "serialization"
            cpp.write_text(fixture(ctx.root))
            built = subprocess.run([compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                                    "-Wno-unused-function", "-Wno-sign-compare", "-I" + ctx.path("indra/llcorehttp"),
                                    str(cpp), "-o", str(binary)], capture_output=True, text=True, timeout=60)
            if built.returncode:
                result.fail(built.stdout + built.stderr)
                return
            tested = subprocess.run([str(binary)], capture_output=True, text=True, timeout=20)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + "exit=" + str(tested.returncode))
                return
    except subprocess.TimeoutExpired:
        result.fail("whole-body admission fixture exceeded bounded serial execution")
        return
    result.summary = "actual 3 helpers + BufferArrayStream/bytes/facade/queues: short/OOM/capacity/invalid format never enqueue, ownership rollback and complete-body acceptance"
