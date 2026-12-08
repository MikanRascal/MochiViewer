"""Original delete must reserve fallback ownership before admission."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = 'inventory-purge-producer'
STAGE = 'source'
DESCRIPTION = 'actual purge producers reserve before callbacks/delete and preserve source on refusal'
GUARDS = 'Original deletion accepted before bounded fallback credit, or local refusal advances source/callback.'

def run(ctx, result):
    root = Path(ctx.root)
    source = (root / 'indra/newview/llviewerinventory.cpp').read_text()
    methods = '\n'.join(body(source, marker) for marker in (
        'LLAdmission remove_inventory_category(\n', 'LLAdmission purge_descendents_of('))
    unit = (root / 'scripts/check/inventory_purge_producer_fixture.cpp.in').read_text()
    unit = unit.replace('@ADMISSION@', header(root / 'indra/llcommon/lladmission.h')).replace('@METHODS@', methods)
    execute(ctx, result, unit, 'purge-producer')
    result.summary = 'actual two producer bodies: preflight Busy/OOM => zero AIS/callback/local commit; accepted/refused original holds/releases same token; definite-too-many transfers, unknown never fallback; inert transport/reservation'
