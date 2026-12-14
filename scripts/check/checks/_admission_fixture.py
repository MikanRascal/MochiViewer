"""Shared standalone admission fixture harness; no viewer or transport."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

def body(source, marker):
    masked = re.sub(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\\n])' ''',
                    lambda m: " " * len(m[0]), source, flags=re.S | re.X)
    # A forward declaration is not the body of the next unrelated function.
    # Markers may select one overload, so skip declarations rather than taking
    # the first subsequent opening brace. This remains a selected-source scanner,
    # not a C++ parser or a substitute for the configured library build.
    search = 0
    while True:
        if not marker:
            start = 0
            opened = masked.index("{")
            break
        start = source.index(marker, search)
        opened = masked.find("{", start)
        terminated = masked.find(";", start)
        if masked[start:start + len(marker)].strip() and opened >= 0 and (terminated < 0 or opened < terminated):
            break
        search = start + len(marker)
    level = 1
    end = opened + 1
    while level:
        level += (masked[end] == "{") - (masked[end] == "}")
        end += 1
    while re.match(r'\s*catch\s*\(', masked[end:]):
        opened = masked.index("{", end)
        level = 1
        end = opened + 1
        while level:
            level += (masked[end] == "{") - (masked[end] == "}")
            end += 1
    return source[start:end]


def header(path):
    return re.sub(r'^#include[^\n]*', '', Path(path).read_text(), flags=re.M)


def execute(ctx, result, source, label, include=()):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for actual admission fixtures")
        return
    scratch = os.environ.get("TMPDIR") or os.path.expanduser("~/.cache/slipstream-build-tmp/net-1734-checks")
    os.makedirs(scratch, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="net-1734-" + label + "-", dir=scratch) as directory:
            cpp, binary = Path(directory) / "fixture.cpp", Path(directory) / "fixture"
            cpp.write_text(source)
            built = subprocess.run([compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror", *include,
                                    str(cpp), "-o", str(binary)], capture_output=True, text=True, timeout=60)
            if built.returncode:
                result.fail(built.stdout + built.stderr)
                return
            tested = subprocess.run([str(binary)], capture_output=True, text=True, timeout=15)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + "exit=" + str(tested.returncode))
    except subprocess.TimeoutExpired:
        result.fail("bounded serial admission fixture timed out")
