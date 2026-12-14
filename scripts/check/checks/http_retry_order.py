"""Actual retry heap and policy drain/cancellation, with inert CPU transport."""
import os
from pathlib import Path
import runpy
import subprocess
import tempfile

NAME = "http-retry-order"
STAGE = "source"
DESCRIPTION = "HTTP retry timers: earliest first, future-head starvation, cancellation heap repair"
GUARDS = "#1729: a later retry hiding a due operation; cancellation corrupting the retry heap"


def fixture(root):
    root = Path(root)
    body = runpy.run_path(str(root / "scripts/check/checks/http_policy_core.py"))["body"]
    def read(path):
        return (root / path).read_text()
    policy = read("indra/llcorehttp/_httppolicy.cpp")
    methods = "\n".join(body(policy, marker) for marker in (
        "HttpPolicy::HttpPolicy(", "HttpPolicy::~HttpPolicy(",
        "HttpRequest::policy_t HttpPolicy::createPolicyClass(", "void HttpPolicy::shutdown(",
        "void HttpPolicy::addOp(", "HttpService::ELoopSpeed HttpPolicy::processReadyQueue(",
        "bool HttpPolicy::cancel("))
    source = read("scripts/check/http_policy_core_fixture.cpp.in")
    source = source.replace("@ERRORS@", body(read("indra/llcorehttp/httpcommon.h"), "enum HttpError") + ";")
    source = source.replace("@CLASS@", body(policy, "struct HttpPolicy::ClassState") + ";")
    source = source.replace("@METHODS@", methods)
    source = source.replace("@SETUP@", body(read("indra/llcorehttp/_httpoprequest.cpp"), "void HttpOpRequest::setupCommon("))
    return source.replace("int main()\n{", read("scripts/check/http_retry_order_fixture.cpp.in")
                          + "\nint main()\n{\n    testRetryTimerOrder();")


def run(ctx, result):
    try:
        with tempfile.TemporaryDirectory(prefix="http-retry-order-") as temporary:
            path = Path(temporary) / "retry.cpp"
            path.write_text(fixture(ctx.root))
            (Path(temporary) / "lldefs.h").write_text("// No platform dependency in HttpOptions.\n")
            binary = str(Path(temporary) / "retry")
            compiled = subprocess.run(
                [os.environ.get("CXX", "c++"), "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror",
                 "-Wno-reorder", "-Wno-sign-compare", "-I" + temporary,
                 "-I" + ctx.path("indra/llcorehttp"), "-I" + ctx.path("indra/llcommon"),
                 str(path), "-o", binary], capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            executed = subprocess.run([binary], capture_output=True, text=True, timeout=10)
            if executed.returncode:
                result.fail(executed.stdout + executed.stderr)
                return
            result.summary = executed.stdout.strip()
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        result.fail(str(error))
