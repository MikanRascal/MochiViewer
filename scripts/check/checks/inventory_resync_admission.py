"""Actual two-folder reconciliation source admission, no mutation or transport."""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "inventory-resync-admission"
STAGE = "source"
DESCRIPTION = "Bounded atomic two-folder forced reads upgrade cached/queued and in-flight normal demand"
GUARDS = "Failed mutation resync silently skipped for complete parents, or partial admission loses source intent"


def body(source, marker):
    start = source.index(marker)
    masked = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"',
                    lambda m: " " * len(m[0]), source, flags=re.S)
    opened = masked.index("{", start)
    depth = 1
    end = opened + 1
    while depth:
        depth += (masked[end] == "{") - (masked[end] == "}")
        end += 1
    return source[start:end]


def run(ctx, result):
    def read(path):
        with open(ctx.path(path), encoding="utf-8") as stream:
            return stream.read()
    header = read("indra/newview/llinventorymodelbackgroundfetch.h")
    source = read("indra/newview/llinventorymodelbackgroundfetch.cpp")
    admission = re.sub(r'^#include[^\n]*', '', read("indra/llcommon/lladmission.h"), flags=re.M)
    template = read("scripts/check/force_resync_fixture.cpp.in")
    limits = "\n".join(re.findall(r"static constexpr size_t MAX_(?:FETCH_QUEUED|FORCED_FETCHES) = \d+;", header))
    queue = body(header, "class fetch_queue_t") + ";"
    drain = body(source, "void LLInventoryModelBackgroundFetch::bulkFetchViaAis()")
    loop = body(drain, "while (!mFetchFolderQueue.empty()")
    # Compile the exact bounded visit initializer as well as the native loop.
    # Keeping the old-loop fallback lets the regression run against pre-fix code.
    if "size_t folder_visits_left =" in drain:
        start = drain.index("size_t folder_visits_left =")
        loop = drain[start:drain.index(loop) + len(loop)]
    typed = "LLAdmission LLInventoryModelBackgroundFetch::bulkFetchViaAis(const FetchQueueInfo&" in source
    for marker, text in {
        "@ADMISSION@": admission, "@LIMITS@": limits,
        "@FETCHTYPE@": body(header, "typedef enum {") + " EFetchType;",
        "@FETCHINFO@": body(header, "struct FetchQueueInfo") + ";", "@QUEUE@": queue,
        "@API@": body(source, "LLAdmission LLInventoryModelBackgroundFetch::requestFolderResync("),
        "@INFLIGHT@": body(source, "bool LLInventoryModelBackgroundFetch::folderReadInFlight("),
        "@SCHEDULE@": body(source, "void LLInventoryModelBackgroundFetch::scheduleFolderFetch("),
        "@DRAIN@": loop,
        "@DISPATCHTYPE@": "LLAdmission" if typed else "void",
        "@DISPATCHRETURN@": "return LLAdmission::admitted();" if typed else "",
    }.items():
        template = template.replace(marker, text)
    # The actual drain must retain an in-flight forced node, and the actual
    # dispatch must bypass the complete-cache version test for a force upgrade.
    if "folderReadInFlight(fetch_info)" not in drain:
        result.fail("folder drain must retain an in-flight forced source node")
    if "fetch_info.mForceRead" not in source[source.index("bulkFetchViaAis(const FetchQueueInfo&"):]:
        result.fail("folder dispatch must consume the force-upgrade flag")
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for source admission fixture")
        return
    scratch = os.environ.get("TMPDIR") or os.path.expanduser("~/.cache/slipstream-build-tmp/net-1734-checks")
    os.makedirs(scratch, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="net-1734-resync-", dir=scratch) as directory:
            cpp = os.path.join(directory, "resync.cpp")
            exe = os.path.join(directory, "resync")
            with open(cpp, "w", encoding="utf-8") as stream:
                stream.write(template)
            compiled = subprocess.run([compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror", cpp, "-o", exe],
                                      capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            tested = subprocess.run([exe], capture_output=True, text=True, timeout=15)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + "exit=" + str(tested.returncode))
                return
    except subprocess.TimeoutExpired:
        result.fail("bounded forced-read source fixture timed out")
        return
    result.summary = "actual API/queue/drain: blocked A permits B then one A followup; bounded visits/time, rotation OOM retention, O(1) normal scheduling, oversized no-scan refusal, atomic pair rollback"
