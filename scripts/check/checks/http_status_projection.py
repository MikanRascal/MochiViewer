"""Preserve uncertain-write status through the actual coroutine LLSD boundary."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

NAME = "http-status-projection"
STAGE = "source"
DESCRIPTION = "actual HTTP status -> LLSD -> status preserves uncertain-write marker"
GUARDS = "A possibly sent write loses its uncertainty marker before inventory reconciliation (#1729)."


def block(source, start):
    begin = source.index(start)
    opening = source.index("{", begin)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    if source[end:end + 1] == ";":
        end += 1
    return source[begin:end]


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for actual status-projection fixtures")
        return
    core = Path(ctx.path("indra/llcorehttp/httpcommon.h")).read_text()
    source = Path(ctx.path("indra/llmessage/llcorehttputil.cpp")).read_text()
    errors = block(core, "enum HttpError\n{")
    status = block(core, "struct HttpStatus\n{")
    constants = list(re.finditer(r'const std::string HttpCoroutineAdapter::(HTTP_RESULTS(?:_[A-Z_]+)?)\("[^"]*"\);', source))
    declaration = "\n".join("    static const std::string " + item.group(1) + ";" for item in constants)
    definitions = "\n".join(item.group() for item in constants)
    extracted = block(source, "void HttpCoroHandler::writeStatusCodes(")
    extracted += "\n" + block(source, "void HttpCoroHandler::buildStatusEntry(LLCore::HttpStatus status,")
    extracted += "\n" + block(source, "LLCore::HttpStatus HttpCoroutineAdapter::getStatusFromLLSD(")
    extracted += "\n" + block(source, "LLSD HttpCoroutineAdapter::buildCompletionBusyResult(")
    extracted += "\n" + block(source, "LLSD HttpCoroutineAdapter::buildImmediateErrorResult(")
    fixture = Path(ctx.path("scripts/check/test_http_status_projection.cpp")).read_text()
    unit = fixture.replace("// INSERT_HTTP_STATUS", errors + "\n" + status)
    unit = unit.replace("// INSERT_CONSTANT_DECLARATIONS", declaration)
    unit = unit.replace("// INSERT_PROJECTION", definitions + "\n" + extracted)
    with tempfile.TemporaryDirectory(prefix="net-1727-status-") as tmp:
        path = Path(tmp, "fixture.cpp")
        path.write_text(unit)
        executable = str(Path(tmp, "fixture"))
        for command in ([compiler, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/llcommon"), str(path), "-o", executable], [executable]):
            try:
                tested = subprocess.run(["nice", "-n", "19"] + command, capture_output=True, text=True, timeout=90)
            except subprocess.TimeoutExpired:
                result.fail("bounded serial status-projection fixture timed out")
                return
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr)
                return
    result.summary = "actual factory/type/copy + projection: true/false/missing, codes/headers, roundtrip and heap-denied decode/copy"
