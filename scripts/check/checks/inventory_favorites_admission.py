"""Actual favorites source/folder controllers, bounded source retention."""
from pathlib import Path
import re
from checks._admission_fixture import body,header,execute
NAME='inventory-favorites-admission'
STAGE='source'
DESCRIPTION='actual favorites source keeps selection/cursor through folder and link admission pressure'
GUARDS='Lost create-folder callback, unbounded waiters, replay of accepted link prefix, source discarded on Busy.'
def run(ctx,result):
    root=Path(ctx.root);text=(root/'indra/newview/slwearablefavorites.cpp').read_text()
    folder=text[text.index('    // One bounded source controller'):text.index('\nLLUUID SLWearableFavorites::getFolderID()')]
    add=text[text.index('namespace\n{\n    // Current favorites selection'):len(text)]
    unit=(root/'scripts/check/inventory_favorites_admission_fixture.cpp.in').read_text()
    unit=unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace('@FOLDER@',folder).replace('@ENSURE@',body(text,'LLAdmission SLWearableFavorites::ensureFolder(')).replace('@ADD@',add)
    actual=(root/'indra/llinventory/llinventory.h').read_text()
    declaration=re.search(r'typedef[^;]+\bconst_object_list_t;',actual).group(0)
    unit=unit.replace('@OBJECT_LIST@',declaration)
    execute(ctx,result,unit,'inventory-favorites')
    result.summary='actual folder/add controllers: bounded callback source, Busy/Closed/OOM retention, parent-before-folder, uncertain failure no replay,50/50/20 prefix recovery, oversized source refusal'
