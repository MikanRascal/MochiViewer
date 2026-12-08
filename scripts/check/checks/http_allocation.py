"""Allocation-disabled CPU fixtures for HTTP ownership and startup transactions."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

NAME = "http-allocation"
STAGE = "source"
DESCRIPTION = "HTTP allocation failure: actual status, queues, ownership and startup methods"
GUARDS = "Lost accepted operations, duplicate completions, allocating emergency status, partial startup publication."


def fragment(path, signature):
    source = path.read_text()
    start = source.index(signature)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    while source[end:].lstrip().startswith("catch ("):
        opening = source.index("{", end)
        depth, end = 1, opening + 1
        while depth:
            depth += (source[end] == "{") - (source[end] == "}")
            end += 1
    return source[start:end]


def header(path):
    return re.sub(r"^#include[^\n]*\n", "", path.read_text(), flags=re.MULTILINE)


def production_parts(core):
    common = (core / "httpcommon.h").read_text()
    status = common[common.index("struct HttpStatus\n{"):common.index("}; // end struct HttpStatus") + 2]
    errors = common[common.index("enum HttpError\n{"):common.index("}; // end enum HttpError") + 2]
    return {
        "STATUS": (core.parent / "llcommon/llnetworkmetrics.h").read_text() + (core / "_httpwakegate.h").read_text() + (core / "_httpwait.h").read_text() + header(core / "httppolicyrole.h") + "\nnamespace LLCore {\n" + errors + "\n" + status + "\n}\n",
        "HANDLER": header(core / "httphandler.h"),
        "OP_HEADER": header(core / "httpbytebudget.h") + "\n" + header(core / "_httpoperation.h"),
        "CANCEL_HEADER": header(core / "_httpopcancel.h"),
        "REPLY_HEADER": header(core / "_httpreplyqueue.h"),
        "REQUEST_QUEUE_HEADER": header(core / "_httprequestqueue.h"),
        "OP_SOURCE": header(core / "_httpoperation.cpp"),
        "CANCEL_SOURCE": header(core / "_httpopcancel.cpp"),
        "REPLY_SOURCE": header(core / "_httpreplyqueue.cpp"),
        "REQUEST_QUEUE_SOURCE": header(core / "_httprequestqueue.cpp"),
        "REQUEST_CTOR": fragment(core / "httprequest.cpp", "HttpRequest::HttpRequest()"),
        "REQUEST_DTOR": fragment(core / "httprequest.cpp", "HttpRequest::~HttpRequest()"),
        "REQUEST_UPDATE": fragment(core / "httprequest.cpp", "HttpStatus HttpRequest::update(long usecs)"),
        "STATUS_NUMERIC": fragment(core / "httpcommon.cpp", "HttpStatus::operator U32() const"),
        "SERVICE_CLASS": "",
        "SERVICE_EXTRA": "",
        "SERVICE_TESTS": "",
    }


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for HTTP allocation fixtures")
        return
    root = Path(ctx.root)
    parts = production_parts(root / "indra/llcorehttp")
    temporary_root = Path(os.environ.get("TMPDIR", root / "agents/.net-1737-fixture-tmp"))
    temporary_root.mkdir(parents=True, exist_ok=True)
    template = (root / "scripts/check/test_http_allocation.cpp").read_text()
    for name, body in parts.items():
        marker = "// INSERT_" + name + "\n"
        if template.count(marker) != 1:
            result.fail("missing/duplicate production marker: " + marker)
            return
        template = template.replace(marker, body + "\n")
    try:
        with tempfile.TemporaryDirectory(prefix="http-allocation-", dir=temporary_root) as temporary:
            source = Path(temporary) / "production.cpp"
            binary = Path(temporary) / "production"
            source.write_text(template)
            compiled = subprocess.run(
                [compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-pthread",
                 str(source), "-o", str(binary)], capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            executed = subprocess.run([str(binary)], capture_output=True, text=True, timeout=20)
            if executed.returncode:
                result.fail(executed.stdout + executed.stderr)
                return
    except subprocess.TimeoutExpired:
        result.fail("HTTP allocation fixture exceeded its bounded serial execution")
        return
    result.summary = "actual status/operation/request/reply queues: heap-disabled commit, cap, wake retry, consumer retention"
