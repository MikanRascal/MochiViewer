"""Extracted production appearance producer source, prefix and receipt ownership."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME='appearance-mutation-source'
STAGE='source'
DESCRIPTION='actual bounded outfit mutation source and COF remove/swap producer bodies'
GUARDS='Loop-tail loss, accepted-prefix replay, swap model mutation before admission, lost/duplicate callback or uncharged payload.'
def fixture(root):
    root=Path(root)
    src=(root/'indra/newview/llappearancemgr.cpp').read_text();hdr=(root/'indra/newview/llappearancemgr.h').read_text()
    a=hdr.index('    struct MutationSource;'); b=hdr.index(';',hdr.index('    static bool mutationPrompt(',a))+1
    fields=hdr[a:b]
    states=body(src,'struct LLAppearanceMgr::MutationBudget')+';\n'+body(src,'struct LLAppearanceMgr::MutationSource')+';'
    methods='\n'.join(body(src,m) for m in ('LLAdmission LLAppearanceMgr::mutationAdmissionResult(',
        'LLAdmission LLAppearanceMgr::admitMutationSource(',
        'bool LLAppearanceMgr::mutationPrompt(', 'void LLAppearanceMgr::pauseMutationSource(',
        'void LLAppearanceMgr::serviceMutationSources()', 'void LLAppearanceMgr::promoteWaitingMutationSources()',
        'void LLAppearanceMgr::serviceMutationSource(',
        'void LLAppearanceMgr::cleanupMutationSources()',
        '\nvoid LLAppearanceMgr::removeCOFItemLinks(',
        'LLAdmission LLAppearanceMgr::tryWearInventoryCategory(',
        'LLAdmission LLAppearanceMgr::tryFetchCategoryLinks(',
        'LLAdmission LLAppearanceMgr::tryUpdateWearableAsset(',
        'LLAdmission LLAppearanceMgr::tryAddCOFItemLink(const LLUUID',
        'LLAdmission LLAppearanceMgr::tryAddCOFItemLink(const LLInventoryItem',
        'void callAfterCOFFetch(', 'void callAfterCategoryLinksFetch(',
        'void LLAppearanceMgr::wearInventoryCategory(',
        'void LLAppearanceMgr::shallowCopyCategory(',
        'void LLAppearanceMgr::shallowCopyCategoryContents(',
        'void LLAppearanceMgr::wearCategoryFinal(',
        'void LLAppearanceMgr::makeNewOutfitLinks(',
        'void LLAppearanceMgr::addCOFItemLink(const LLUUID',
        'void LLAppearanceMgr::addCOFItemLink(const LLInventoryItem', 'bool LLAppearanceMgr::moveWearable('))
    unit=(root/'scripts/check/appearance_mutation_source_fixture.cpp.in').read_text()
    for key,value in {'ADMISSION':header(root/'indra/llcommon/lladmission.h'),'FIELDS':fields,'STATES':states,'AFTER':body(src,'class LLAppearanceAfterMutation :')+';', 'API':'\n'.join(hdr[hdr.index(marker):hdr.index(';',hdr.index(marker))+1] for marker in ('    LLAdmission tryWearInventoryCategory(', '    LLAdmission tryFetchCategoryLinks(', '    LLAdmission tryAddCOFItemLink(const LLUUID', '    LLAdmission tryAddCOFItemLink(const LLInventoryItem')), 'METHODS':methods}.items():unit=unit.replace('@'+key+'@',value)
    return unit

def run(ctx,result):
    execute(ctx,result,fixture(ctx.root),'appearance-mutation')
    result.summary='actual source+COFremove+swap: whole batch ownership, native Busy/OOM prefix, clone-before-mutation, weak receipts, count/actual capacities, unknown hold and shutdown'
