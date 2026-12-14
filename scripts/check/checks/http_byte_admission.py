"""Actual HTTP body/header storage and byte credits with inert external hosts."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from checks.http_allocation import header, fragment

NAME = "http-byte-admission"
STAGE = "source"
DESCRIPTION = "HTTP allocated-capacity credits: body/header owners, growth rollback, byte saturation and control reserves"
GUARDS = "Ingress counts conceal retained body capacity or reply/parse owners; OOM loses credit; full data blocks shutdown."


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for actual storage fixture")
        return
    root = Path(ctx.root)
    core = root / "indra/llcorehttp"
    source = (root / "scripts/check/http_byte_admission_fixture.cpp.in").read_text()
    for marker, path in {"BUFFER_HEADER": "bufferarray.h", "BUFFER_SOURCE": "bufferarray.cpp",
                         "HEADERS_HEADER": "httpheaders.h", "HEADERS_SOURCE": "httpheaders.cpp"}.items():
        source = source.replace("@" + marker + "@", header(core / path))
    for marker, path, signature in (
        ("ERRORS", "httpcommon.h", "enum HttpError"),
        ("BASE_RESERVE", "_httpoperation.cpp", "HttpStatus HttpOperation::reservePayloadBytes()"),
        ("REQUEST_BYTES", "_httpoprequest.cpp", "size_t HttpOpRequest::retainedBytes() const"),
        ("REQUEST_RESERVE", "_httpoprequest.cpp", "HttpStatus HttpOpRequest::reservePayloadBytes()"),
    ):
        source = source.replace("@" + marker + "@", fragment(core / path, signature) + (";" if marker == "ERRORS" else ""))
    scratch = os.environ.get("TMPDIR") or os.path.expanduser("~/.cache/slipstream-build-tmp/net-1734-checks")
    os.makedirs(scratch, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="net-1734-bytes-", dir=scratch) as directory:
            cpp = Path(directory) / "bytes.cpp"
            binary = Path(directory) / "bytes"
            cpp.write_text(source)
            built = subprocess.run([compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror",
                                    "-Wno-sign-compare", "-I" + str(core), str(cpp), "-o", str(binary)],
                                   capture_output=True, text=True, timeout=60)
            if built.returncode:
                result.fail(built.stdout + built.stderr)
                return
            tested = subprocess.run([str(binary)], capture_output=True, text=True, timeout=20)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + "exit=" + str(tested.returncode))
                return
    except subprocess.TimeoutExpired:
        result.fail("bounded allocated-capacity fixture timed out")
        return
    result.summary = "actual body/header classes: allocated spare capacity, last-owner charge, OOM/growth rollback, shared-body dedup and data/control/shutdown byte reserves"
