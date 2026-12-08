"""Execute production AIS retry options and full chat helper with inert replies."""
import os
from pathlib import Path
import re
import runpy
import subprocess
import tempfile

NAME = "http-write-callers"
STAGE = "source"
DESCRIPTION = "AIS mutations and chat starts never replay; read retries and bounded invitation re-ask"
GUARDS = "#1729: duplicate inventory/session effects from internal retries or a changed-region caller loop"


def fixture(root, ais=None, im=None):
    root = Path(root)
    body = runpy.run_path(str(root / "scripts/check/checks/http_policy_core.py"))["body"]
    if ais is None:
        ais = (root / "indra/newview/llaisapi.cpp").read_text()
    if im is None:
        im = (root / "indra/newview/llimview.cpp").read_text()
    invoke = body(ais, "void AISAPI::InvokeAISCommandCoroEx(")
    options = invoke[invoke.index("httpOptions->setTimeout(HTTP_TIMEOUT);"):
                     invoke.index('LL_DEBUGS("Inventory")')]
    header = (root / "indra/newview/llaisapi.h").read_text()
    commands = re.search(r'typedef enum \{\s*COPYINVENTORY,.*?\} COMMAND_TYPE;', header, re.S)[0]
    timeout = re.search(r'const S32 AISAPI::HTTP_TIMEOUT = (\d+);', ais)[1]
    template = (root / "scripts/check/http_write_callers_fixture.cpp.in").read_text()
    return template.replace("// PRODUCTION_CHAT_HELPER", body(im, "LLSD post_chat_session(")).replace(
        "// PRODUCTION_AIS_COMMANDS", commands).replace("@AIS_TIMEOUT@", timeout).replace(
        "// PRODUCTION_AIS_OPTIONS", options)


def run(ctx, result):
    try:
        with tempfile.TemporaryDirectory(prefix="http-write-callers-") as temporary:
            path = Path(temporary) / "callers.cpp"
            path.write_text(fixture(ctx.root))
            (Path(temporary) / "lldefs.h").write_text("// No platform dependency in HttpOptions.\n")
            binary = str(Path(temporary) / "callers")
            compiled = subprocess.run(
                [os.environ.get("CXX", "c++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                 "-Wno-reorder", "-I" + temporary, "-I" + ctx.path("indra/llcorehttp"), str(path), "-o", binary],
                capture_output=True, text=True, timeout=60)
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
