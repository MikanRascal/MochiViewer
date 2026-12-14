"""Actual verified-link batch/cursor and refusal destructor contract."""
from pathlib import Path
import re
from checks._admission_fixture import body,header,execute
NAME='inventory-link-admission'
STAGE='source'
DESCRIPTION='actual verified links: one bounded batch, refusal keeps cursor and suppresses false completion'
GUARDS='Ignored admission, resubmitted accepted prefix, destructor emits callback or alert on refusal.'
def run(ctx,result):
    root=Path(ctx.root)
    text=(root/'indra/newview/llviewerinventory.cpp').read_text()
    unit=(root/'scripts/check/inventory_link_admission_fixture.cpp.in').read_text()
    unit=unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace('@CLASS@',body(text,'class LLLinkBatchVerifier :')+';').replace('@METHOD@',body(text,'LLAdmission link_inventory_array_verified('))
    actual=(root/'indra/llinventory/llinventory.h').read_text()
    declaration=re.search(r'typedef[^;]+\bconst_object_list_t;',actual).group(0)
    unit=unit.replace('@OBJECT_LIST@',declaration)
    execute(ctx,result,unit,'inventory-link')
    result.summary='actual cursor/verifier: Busy/Closed/OOM unchanged source, no destructor callback/alert, accepted-prefix recovery and accepted missing-link failures once'
