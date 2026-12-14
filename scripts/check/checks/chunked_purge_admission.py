"""Actual purge planner/submit/reply controller, bounded history contract."""
from pathlib import Path
import re
from checks._admission_fixture import body, execute
NAME = "chunked-purge-admission"
STAGE = "source"
DESCRIPTION = "actual purge threshold/planner/admission: bounded history, strict smaller refusal, retained Busy and no uncertain replay"
GUARDS = "Per-deleted-folder history grows without bound, unchanged refusal replays, or Busy discards the source job/callback."


def fixture(root):
    root = Path(root)
    source = (root / 'indra/newview/llchunkedpurge.cpp').read_text()
    constants = source[source.index('    constexpr S32 CHUNK_INITIAL_THRESHOLD'):source.index('    enum EPhase')]
    parts = {"CONSTANTS": constants}
    ais = (root / 'indra/newview/llaisapi.cpp').read_text()
    parts['TOOMANY'] = body(ais, 'bool AISAPI::isTooManySubcategories(')
    for name, marker in {
        'PHASE': 'enum EPhase', 'REQUEST': 'enum ERequest', 'JOB': 'struct Job\n', 'STATE': 'struct State\n',
        'NODE': 'struct Node\n', 'PLAN': 'struct Plan\n', 'MAYTARGET': 'bool may_target(', 'MAKEPLAN': 'Plan make_plan(',
        'RECHECK': 'std::string recheck_target(', 'ONREPLY': 'void on_reply(', 'SEND': 'void send_request(',
        'HANDLE': 'void handle_reply(',
    }.items():
        parts[name] = body(source, marker) + (';' if name in {'PHASE','REQUEST','JOB','STATE','NODE','PLAN'} else '')
    unit = (root / 'scripts/check/chunked_purge_admission_fixture.cpp.in').read_text()
    for name, value in parts.items(): unit = unit.replace('@' + name + '@', value)
    return unit


def run(ctx, result):
    source = Path(ctx.path('indra/newview/llchunkedpurge.cpp')).read_text()
    for history in ('mRefusedAt', 'mSucceeded', 'mSkipped'):
        if history in source:
            result.fail('per-folder history must not be retained: ' + history)
    if 'mReplyError' in source:
        result.fail('reply bookkeeping must retain typed bounded state, not raw server error text')
    for log in re.findall(r'LL_(?:INFOS|WARNS)\("ChunkedPurge"\).*?LL_ENDL;', source, re.S):
        if any(field in log for field in ('mRootName', 'job.mRoot', 'root_id', 'mReplyError', 'reason')):
            result.fail('purge log contains source identifier or untrusted reason')
    from checks._admission_fixture import header
    unit = fixture(ctx.root).replace('@ADMISSION@', header(Path(ctx.path('indra/llcommon/lladmission.h'))))
    execute(ctx, result, unit, 'purge')
    result.summary = 'actual plan/submit/reply: monotone strict-size proof, leaf stop, model-absence success, Busy/three OOM/manual resume, duplicate reply and terminal uncertain failure; inert snapshot/HTTP'
