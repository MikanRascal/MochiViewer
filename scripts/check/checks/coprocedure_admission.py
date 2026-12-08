"""Actual pool admission, AIS handoff and immediate-delete contract."""
from pathlib import Path
import re
from checks._admission_fixture import body, execute
NAME = "coprocedure-admission"
STAGE = "source"
DESCRIPTION = "actual count/byte pool reservation, borrowed callback factory and AIS immediate-delete handoff"
GUARDS = "Failed enqueue consumes a callback, frees active-work quota early, or locally deletes an unaccepted mutation."


def fixture(root):
    root = Path(root)
    source = (root / "indra/llmessage/llcoproceduremanager.cpp").read_text()
    template = (root / "scripts/check/coprocedure_admission_fixture.cpp.in").read_text()
    admission = (root / "indra/llcommon/lladmission.h").read_text()
    admission = re.sub(r'^#include[^\n]*', '', admission, flags=re.M)
    pool = body(source, "class LLCoprocedurePool:").replace("private:", "public:") + ";"
    manager_header = (root / "indra/llmessage/llcoproceduremanager.h").read_text()
    template = template.replace("@KIND@", body(manager_header, "enum class WorkClass") + ";")
    ais_header = (root / "indra/newview/llaisapi.h").read_text()
    commands = re.search(r'typedef enum \{\s*COPYINVENTORY,.*?\} COMMAND_TYPE;', ais_header, re.S)[0]
    template = template.replace("@COMMANDS@", commands)
    template = template.replace("@FACTORY@", body(manager_header, "class CoProcedureFactory") + ";")
    template = template.replace("@ADMISSION@", admission).replace("@POOL@", pool)
    template = template.replace("@ENQUEUE@", body(source, "LLAdmission LLCoprocedurePool::enqueueCoprocedure("))
    template = template.replace("@CLOSE@", body(source, "void LLCoprocedurePool::close("))
    template = template.replace("@WORKER@", body(source, "void LLCoprocedurePool::coprocedureInvokerCoro("))
    ais = (root / "indra/newview/llaisapi.cpp").read_text()
    assert "sPostponedQuery" not in ais and "void AISAPI::onIdle" not in ais
    template = template.replace("@AISENQUEUE@", body(ais, "LLAdmission AISAPI::EnqueueAISCommand("))
    caller = (root / "indra/newview/llviewerinventory.cpp").read_text()
    template = template.replace("@COMMITHELPER@", body(caller,
        "template<class Commit>\nstatic void inventory_commit_admitted("))
    template = template.replace("@REMOVECALLER@", body(caller,
        "LLAdmission remove_inventory_item(\n    LLPointer<LLInventoryObject>"))
    return template


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), "pool")
    result.summary = "actual quota/enqueue/worker/delete: refusal intact, uncertain write frame/bytes held under OOM, shutdown starts no queued write, rederivable read release"
