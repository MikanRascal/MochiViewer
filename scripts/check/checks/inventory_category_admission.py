"""Actual category creation caller preserves callback and model on refusal."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = 'inventory-category-admission'
STAGE = 'source'
DESCRIPTION = 'actual model AIS/legacy category creation: typed refusal and bounded write factory'
GUARDS = 'Busy falsely completes a creation, destructs its source callback or creates a local folder before admission.'
def run(ctx,result):
    root=Path(ctx.root)
    source=(root/'indra/newview/llinventorymodel.cpp').read_text()
    unit=(root/'scripts/check/inventory_category_admission_fixture.cpp.in').read_text()
    unit=unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace('@METHOD@',body(source,'LLAdmission LLInventoryModel::createNewCategory(')).replace('@LEGACY@',body(source,'void LLInventoryModel::createNewCategoryCoro('))
    execute(ctx,result,unit,'category')
    result.summary='actual AIS+legacy producer/completion: Busy/Closed/OOM preserve callback/model; accepted legacy publication, retries0, proved local busy only, no uncertain replay'
