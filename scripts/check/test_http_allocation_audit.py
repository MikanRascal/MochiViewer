#!/usr/bin/env python3
"""Characterize #1737 base-source ownership failures without a viewer or network.

This is an audit fixture, not a passing recovery regression test. It compiles
the audited base's reply queue header/implementation and request-batch
functions with small dependency shims and synthetic operations. Only includes
are removed from the queue sources; production method bodies are unchanged.
The service method is selected by its complete qualified signature.

Run manually until the parent grants the shared implementation seams:
  nice -n 19 python3 -I scripts/check/test_http_allocation_audit.py
After implementation, replace baseline defect expectations with recovery
assertions and register the production fixture with the source stage.
"""

import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
CORE = ROOT / "indra/llcorehttp"
AUDITED_REVISION = "52eedc198de732e8ca5c2dc67399689ac5b24d32"


def audited_source(path):
    return subprocess.run(
        ["git", "show", AUDITED_REVISION + ":" + str(path.relative_to(ROOT))],
        cwd=ROOT, check=True, capture_output=True, text=True, timeout=10,
    ).stdout


def without_includes(path):
    return re.sub(r"^#include[^\n]*\n", "", audited_source(path), flags=re.MULTILINE)


def method(path, signature):
    source = audited_source(path)
    start = source.index(signature + "\n{")
    end = source.index("\n}\n", start) + len("\n}\n")
    return source[start:end]


def main():
    if hasattr(os, "setpriority"):
        os.setpriority(os.PRIO_PROCESS, 0, 19)
    compiler = shutil.which("c++")
    if compiler is None:
        raise SystemExit("C++ compiler required for the allocation audit fixture")
    template = (ROOT / "scripts/check/test_http_allocation_audit.cpp").read_text()
    parts = {
        "REPLY_HEADER": without_includes(CORE / "_httpreplyqueue.h"),
        "REPLY_SOURCE": without_includes(CORE / "_httpreplyqueue.cpp"),
        "FETCH_BATCH": method(
            CORE / "_httprequestqueue.cpp",
            "void HttpRequestQueue::fetchAll(bool wait, OpContainer & ops)",
        ),
        "PROCESS_BATCH": method(
            CORE / "_httpservice.cpp",
            "HttpService::ELoopSpeed HttpService::processRequestQueue(ELoopSpeed loop)",
        ),
        "CURL_ADD": method(
            CORE / "_httplibcurl.cpp",
            "void HttpLibcurl::addOp(const HttpOpRequest::ptr_t &op)",
        ),
        "STOP_QUEUE": method(
            CORE / "_httprequestqueue.cpp", "bool HttpRequestQueue::stopQueue()",
        ),
        "WAKE_QUEUE": method(
            CORE / "_httprequestqueue.cpp", "void HttpRequestQueue::wakeAll()",
        ),
        "SHUTDOWN": method(
            CORE / "_httpservice.cpp", "void HttpService::shutdown()",
        ),
    }
    for name, body in parts.items():
        marker = "// INSERT_" + name
        if template.count(marker) != 1:
            raise SystemExit("missing or duplicate production insertion marker: " + marker)
        template = template.replace(marker, body)
    # Disk-backed, task-owned temporary artifacts; never use /dev/shm.
    temp_root = ROOT / "agents/.net-1737-fixture-tmp"
    temp_root.mkdir(exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="audit-", dir=temp_root) as temporary:
            source = Path(temporary) / "production_audit.cpp"
            executable = Path(temporary) / "production_audit"
            source.write_text(template)
            subprocess.run(
                [compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror",
                 str(source), "-o", str(executable)],
                check=True, timeout=60,
            )
            subprocess.run([str(executable)], check=True, timeout=10)
    finally:
        temp_root.rmdir()


if __name__ == "__main__":
    main()
