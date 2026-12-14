"""Actual copy pacer source/dispatch, no messages are sent to a server."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME='inventory-copy-admission'
STAGE='source'
DESCRIPTION='actual copy producer/pacer: bounded lifetime admission and retained source callbacks'
GUARDS='Unbounded FIFO/timeouts, destroyed refused callbacks, popped unsent writes or duplicate completion.'
def run(ctx,result):
    root=Path(ctx.root)
    source=(root/'indra/newview/llviewerinventory.cpp').read_text()
    start=source.index('    constexpr F64 COPY_PACER_TIMEOUT')
    end=source.index('\nbool inventory_operation_admitted', start)
    methods=source[start:end]
    unit=(root/'scripts/check/inventory_copy_admission_fixture.cpp.in').read_text()
    unit=unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace('@METHODS@',methods)
    for token,mark in [('REGISTER','U32 LLInventoryCallbackManager::registerCB('),('UNREGISTER','void LLInventoryCallbackManager::unregisterCB('),('FIRE','void LLInventoryCallbackManager::fire(')]:
        unit=unit.replace('@'+token+'@',body(source,mark))
    execute(ctx,result,unit,'inventory-copy')
    result.summary='actual producer/pacer: count+bytes, admission fault sweep/rollback, held assembly OOM, bounded pause/resume, timeout credit, shutdown, reentrant/duplicate completion'
