"""Actual model system-folder and confirmed purge source retention."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME='inventory-model-admission'
STAGE='source'
DESCRIPTION='actual fixed model write sources preserve system-folder readiness and confirmed purge intent'
GUARDS='Busy falsely decrements system-folder readiness, loses confirmed source, or resubmits an accepted uncertain mutation.'
def run(ctx,result):
    root=Path(ctx.root)
    source=(root/'indra/newview/llinventorymodel.cpp').read_text()
    model=(root/'indra/newview/llinventorymodel.h').read_text()
    start=model.index('    enum class FolderSourceStage')
    end=model.index('    void folderWriteWarning(LLAdmission::Code code);',start)+len('    void folderWriteWarning(LLAdmission::Code code);')
    methods='\n'.join(body(source,m) for m in (
        'void LLInventoryModel::consolidateForType(',
        'void LLInventoryModel::resetFolderWriteSources(', 'void LLInventoryModel::folderWriteWarning(',
        'void LLInventoryModel::ensureCategoryForTypeExists(', 'void LLInventoryModel::attemptSystemFolder(',
        'LLAdmission LLInventoryModel::attemptEmptyFolder(', 'void LLInventoryModel::requestEmptyFolder(',
        'void LLInventoryModel::serviceFolderWriteAdmission(', 'void LLInventoryModel::createCommonSystemCategories(',
        'bool LLInventoryModel::callbackEmptyFolderType(', 'void LLInventoryModel::emptyFolderType('))
    unit=(root/'scripts/check/inventory_model_admission_fixture.cpp.in').read_text()
    for k,v in dict(ADMISSION=header(root/'indra/llcommon/lladmission.h'),FIELDS=model[start:end],METHODS=methods,
        BOOSTCALLBACK=body((root/'indra/newview/llviewerinventory.h').read_text(),'class LLBoostFuncInventoryCallback:')+';',
        FOLDERTYPES=body((root/'indra/llinventory/llfoldertype.h').read_text(),'enum EType')+';').items():
        unit=unit.replace('@'+k+'@',v)
    execute(ctx,result,unit,'model-source')
    result.summary='actual model source methods + real folder enum/callback class: fixed116 slots, Busy/OOM retained source/readiness, accepted unknown never replayed, positive model recovery, confirmed purge refusal then once-only accept; unacknowledged UDP consolidation leaves source in Trash, zero HTTP delete; callback destructor inert'
