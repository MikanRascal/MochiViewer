"""Actual inventory read tracking transaction and last-callback ownership."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = "inventory-read-ownership"
STAGE = "source"
DESCRIPTION = "actual inventory PendingRead and COF/link admission: rollback, completion, abandonment, owner expiry"
GUARDS = "Read refusal/abandoned callback strands fetching flags or credits; duplicate/throwing callbacks corrupt tracking."


def fixture(root):
    root = Path(root)
    source = (root / 'indra/newview/llinventorymodelbackgroundfetch.cpp').read_text()
    methods = '\n'.join(body(source, marker) for marker in (
        'LLAdmission LLInventoryModelBackgroundFetch::fetchFolderAndLinks(',
        'LLAdmission LLInventoryModelBackgroundFetch::fetchCOF('))
    unit = (root / 'scripts/check/inventory_read_ownership_fixture.cpp.in').read_text()
    intent = body((root / 'indra/newview/llviewerinventory.h').read_text(), 'struct LLInventoryReadIntent\n') + ';'
    return unit.replace('@INTENT@', intent).replace('@ADMISSION@', header(root / 'indra/llcommon/lladmission.h')).replace(
        '@PENDING@', body(source, 'class LLInventoryModelBackgroundFetch::PendingRead\n') + ';').replace('@METHODS@', methods)


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), 'read-owner')
    result.summary = 'actual gate + COF/link methods: Busy/OOM, bounded40/128/2048, accepted abandonment, duplicate/throwing callback, deleted category, late-owner shutdown and recovery'
