"""Compile the whole production purge controller with inert model/AIS/UI edges."""
from pathlib import Path
import re
from checks._admission_fixture import body, execute, header

NAME = "chunked-purge-capacity"
STAGE = "source"
DESCRIPTION = "pre-mutation purge reservations, bounded retained storage and once-only terminal ownership"
GUARDS = "Fallback capacity is allocated after a write, queued jobs/callbacks/snapshots grow, or OOM replays an uncertain mutation."


def fixture(root):
    root = Path(root)
    source = (root / "indra/newview/llchunkedpurge.cpp").read_text()
    source = re.sub(r'^#include[^\n]*', '', source, flags=re.M)
    pointer = body((root / "indra/llcommon/llpointer.h").read_text(),
                   'template <class Type> class LLPointer') + ';'
    refcount = body((root / "indra/llcommon/llrefcount.h").read_text(),
                    'class LL_COMMON_API LLRefCount') + ';'
    unit = (root / "scripts/check/chunked_purge_capacity_fixture.cpp.in").read_text()
    for key, value in {
        "POINTER": pointer, "REFCOUNT": refcount,
        "ADMISSION": header(root / "indra/llcommon/lladmission.h"),
        "PUBLIC": header(root / "indra/newview/llchunkedpurge.h"),
        "PRODUCTION": source,
    }.items():
        unit = unit.replace('@' + key + '@', value)
    return unit


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), 'purge-capacity')
    result.summary = ('whole purge cpp + public header + real LLPointer/LLRefCount: '
                      'preflight count/bytes/OOM, allocation-free activation/snapshot, '
                      'terminal/reentrant/late-token ownership; model/AIS/UI are inert')
