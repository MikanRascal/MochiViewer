"""Actual observer start, local admission cursor, timeout and destructor bodies."""
from pathlib import Path
import runpy
NAME = 'inventory-observer-admission'
STAGE = 'source'
DESCRIPTION = 'unknown-ID fetch observer retains refused reads and cannot timeout into false completion'
GUARDS = 'Void item admission inferred Accepted, missing read lost on full queue, false done, or idle callback after source destruction'

def run(ctx, result):
    helper = runpy.run_path(ctx.path('scripts/check/checks/_admission_fixture.py'))
    try:
        root = Path(ctx.root)
        values = (root / 'scripts/check/inventory_bridge_admission_fixture.cpp.in').read_text().split('// Inspect bounded ownership')[0]
        values = values.replace('@ADMISSION@', helper['header'](root / 'indra/llcommon/lladmission.h'))
        values = values.replace('@BYTE_CHARGE@', helper['header'](root / 'indra/llmessage/lladmissionutil.h'))
        header = (root / 'indra/newview/llinventoryobserver.h').read_text()
        api = '\n'.join(helper['body'](header, marker)+';' for marker in (
            'class LLInventoryFetchObserver :', 'class LLInventoryFetchItemsObserver :'))
        source = (root / 'indra/newview/llinventoryobserver.cpp').read_text()
        markers = ['LLInventoryFetchObserver::LLInventoryFetchObserver(const LLUUID&',
                   'LLInventoryFetchObserver::LLInventoryFetchObserver(const uuid_vec_t&',
                   'bool LLInventoryFetchObserver::isFinished()',
                   'void LLInventoryFetchObserver::setFetchIDs(', 'void LLInventoryFetchObserver::setFetchID(',
                   'LLInventoryFetchItemsObserver::LLInventoryFetchItemsObserver(const LLUUID&',
                   'LLInventoryFetchItemsObserver::LLInventoryFetchItemsObserver(const uuid_vec_t&',
                   'LLInventoryFetchItemsObserver::~LLInventoryFetchItemsObserver()',
                   'void LLInventoryFetchItemsObserver::onItemAdmissionIdle(',
                   'void LLInventoryFetchItemsObserver::pauseItemAdmission()',
                   'void LLInventoryFetchItemsObserver::serviceItemAdmissions()',
                   'void LLInventoryFetchItemsObserver::startFetch()',
                   'void LLInventoryFetchItemsObserver::changed(']
        methods = '\n'.join(helper['body'](source, marker) for marker in markers)
        template = (root / 'scripts/check/inventory_observer_admission_fixture.cpp.in').read_text()
        unit = template.replace('@VALUES@', values).replace('@API@', api).replace('@METHODS@', methods)
        helper['execute'](ctx, result, unit, 'observer', include=('-Wno-unused-parameter', '-Wno-sign-compare'))
    except (OSError, ValueError) as error:
        result.fail(str(error))
    if result.passed:
        result.summary = 'actual start/cursor/changed/destructor: unknown second Busy/OOM, paused timeout retains source, read-only resume, duplicate completion, 65536 bound/no truncate and idle unregister; inert BGF admission boundary'
