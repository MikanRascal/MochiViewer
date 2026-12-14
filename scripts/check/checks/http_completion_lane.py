"""Standalone CPU fixtures compile the exact production completion implementation."""
import os
import re
from pathlib import Path
import shutil
import subprocess
import tempfile

NAME = "http-completion-lane"
STAGE = "source"
DESCRIPTION = "bounded HTTP notifier lane and paced large-parse delivery"
GUARDS = "HTTP and large LLSD completions waiting for a full render frame (#1727)"


def block(source, start):
    begin = source.index(start)
    opening = source.index("{", begin)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    if source[end:end + 1] == ";":
        end += 1
    return source[begin:end]


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for HTTP completion fixtures")
        return
    source = Path(ctx.path("indra/llmessage/llcorehttputil.cpp")).read_text()
    viewer = Path(ctx.path("indra/newview/llappviewer.cpp")).read_text()
    if "HttpRequestPumper" in source:
        result.fail("the per-frame pumper must be removed")
    if source.count("HttpCompletionLease completion(request, handler, url);") != 9:
        result.fail("every adapter submission must reserve completion capacity first")
    before_pause = ("    const std::weak_ptr<char> lifetime = mLifetime;\n"
                    "    const LLSD busy = mCompletionBusy;\n"
                    "    HttpCompletionLease completion(request, handler, url);\n"
                    "    if (!completion || lifetime.expired()) return busy;")
    if source.count(before_pause) != 9:
        result.fail("all nine submission paths must copy lifetime/busy before admission can yield")
    if source.count("if (!lifetime.expired()) cleanState();") != 9:
        result.fail("suspended adapters must guard destruction before cleanup")
    if viewer.count("LLCoreHttpUtil::HttpCoroutineAdapter::serviceMainThread(1000);") != 3:
        result.fail("frame, owner-paced and HTTP-only paced service must drain completions")
    parse = block(source, "bool HttpCoroLLSDHandler::completeAsync(")
    if "postTo" in parse or '"mainloop"' in parse or "tryPost" not in parse:
        result.fail("General parsing must return directly through the completion lane")
    extracted = source.split("// BEGIN HTTP COMPLETION LANE", 1)[1].split("// END HTTP COMPLETION LANE", 1)[0]
    extracted = extracted[extracted.index("class HttpCompletionLane;"):]
    extracted += "\n" + block(source, "struct HttpRequestCompletion :")
    extracted += "\nstd::shared_ptr<HttpCompletionLane> sCompletionLane;\nstd::array<std::weak_ptr<HttpRequestCompletion>, HttpCompletionLane::CAPACITY> sCompletionRequests;\n"
    extracted += "\n" + block(source, "struct HttpCoroutineCompletion :")
    extracted += "\n" + block(source, "class HttpCompletionLease\n{")
    extracted += "\n" + block(source, "void HttpRequestCompletion::advance()")
    extracted += "\n" + block(source, "void HttpRequestCompletion::completed(")
    extracted += "\n" + block(source, "bool HttpRequestCompletion::isHead(")
    extracted += "\n" + block(source, "void HttpCoroutineCompletion::service()")
    extracted += "\n" + parse
    extracted += "\n" + block(source, "void HttpCoroHandler::onCompleted(")
    extracted += "\n" + block(source, "void HttpCoroHandler::postResult(")
    # Lease/cancellation lifetime code is compiled too, against a small in-memory
    # HttpRequest double. No network, viewer object files, graphics or live writes.
    extracted += "\n" + block(source, "HttpCompletionLease::HttpCompletionLease(")
    extracted += "\n" + block(source, "HttpCompletionLease::~HttpCompletionLease()")
    extracted += "\n" + block(source, "void HttpCoroutineAdapter::cancelSuspendedOperation()")
    extracted += "\n" + block(source, "void HttpCoroutineAdapter::saveState(")
    extracted += "\n" + block(source, "void HttpCoroutineAdapter::cleanState()")
    methods = list(re.finditer(r"LLSD HttpCoroutineAdapter::(?:post|put|get|delete|patch|copy|move)AndSuspend_\(", source))
    if len(methods) != 9:
        result.fail("expected all nine actual adapter submission implementations")
        return
    for method in methods:
        extracted += "\n" + block(source[method.start():], method.group())
    fixture = Path(ctx.path("scripts/check/test_http_completion_lane.cpp")).read_text()
    prefix, tests = fixture.split("// PRODUCTION IMPLEMENTATION INSERTED HERE", 1)
    with tempfile.TemporaryDirectory(prefix="net-1727-") as tmp:
        unit = Path(tmp, "fixture.cpp")
        unit.write_text(prefix + extracted + tests)
        executable = str(Path(tmp, "fixture"))
        for args in ([compiler, "-std=c++17", "-pthread", "-O1", "-Wall", "-Wextra", "-Werror", str(unit), "-o", executable],
                     [executable]):
            try:
                proc = subprocess.run(["nice", "-n", "19"] + args, capture_output=True, text=True, timeout=90)
            except subprocess.TimeoutExpired:
                result.fail("bounded HTTP completion fixture timed out")
                return
            if proc.returncode:
                result.fail(proc.stdout + proc.stderr)
                return
    result.summary = "production lane/lease/parse handoff: saturation, races, cancellation, FIFO, paced delivery, allocation failure, all-nine admission owner destruction"
