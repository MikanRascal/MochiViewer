"""Production wearable source ownership and confirmed Save As replacement."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = 'wearable-inventory-source'
STAGE = 'source'
DESCRIPTION = 'actual wearable sources retain callback/payload through local refusal and link before deleting old COF'
GUARDS = 'Ignored wearable admission, source/model mutation on Busy, prefix replay, unbounded graph or false Save As completion.'

def fixture(root):
    root = Path(root)
    src = (root/'indra/newview/llagentwearables.cpp').read_text()
    hdr = (root/'indra/newview/llagentwearables.h').read_text()
    a = hdr.index('    struct InventorySource;')
    b = hdr.index('\n}; // LLAgentWearables', a)
    methods = '\n'.join(body(src, marker) for marker in (
        'LLAdmission LLAgentWearables::admitInventorySource(',
        'bool LLAgentWearables::inventorySourcePrompt(',
        'void LLAgentWearables::pauseInventorySource(',
        'void LLAgentWearables::serviceInventoryAdmissions()',
        'void LLAgentWearables::serviceInventorySource(',
        'LLAdmission LLAgentWearables::trySaveWearableAs(',
        'LLAdmission LLAgentWearables::trySaveWearable(',
        'void LLAgentWearables::saveWearable(',
        'void LLAgentWearables::createStandardWearables()',
        'LLAdmission LLAgentWearables::tryCreateWearable(',
        'LLAdmission LLAgentWearables::tryCreateWearableForRecovery(',
        'void LLAgentWearables::saveWearableAs(',
        'void LLAgentWearables::createWearable(',
        'void LLAgentWearables::cleanup()'))
    api=[]
    for marker in ('static LLAdmission tryCreateWearable(', 'static void     createWearable(', 'static LLAdmission tryCreateWearableForRecovery(', 'LLAdmission trySaveWearableAs(', 'LLAdmission trySaveWearable('):
        pos = hdr.index(marker); api.append(hdr[pos:hdr.index(';',pos)+1])
    assert 'gAgentWearables.serviceInventoryAdmissions();' in body((root/'indra/newview/llappearancemgr.cpp').read_text(),'void LLAppearanceMgr::onIdle(')
    appearance=(root/'indra/newview/llappearancemgr.cpp').read_text()
    begin=appearance.index('    struct RecoverySource',appearance.index('class LLWearableHoldingPattern'))
    end=appearance.index(';',appearance.index('    static LLWearableHoldingPattern* sRecoveryOwner;',begin))+1
    recovery_fields=appearance[begin:end]
    recovery_methods='\n'.join(body(appearance,m) for m in (
        'void recovered_item_cb(', 'void LLWearableHoldingPattern::recoverMissingWearable(',
        'void LLWearableHoldingPattern::serviceRecoveries()', 'void LLWearableHoldingPattern::queueRecoveredLink(',
        'void LLWearableHoldingPattern::serviceRecoverySources()',
        'LLAdmission LLWearableHoldingPattern::prepareDuplicateAsset(',
        'LLAdmission LLWearableHoldingPattern::pauseDuplicateAsset(',
        'void LLWearableHoldingPattern::commitDuplicateAsset(',
        'void LLWearableHoldingPattern::onWearableAssetFetch('))
    unit=(root/'scripts/check/wearable_inventory_source_fixture.cpp.in').read_text()
    for key,value in {'ADMISSION':header(root/'indra/llcommon/lladmission.h'),
                      'FIELDS':hdr[a:b], 'API':'\n'.join(api),
                      'STATES':body(src,'struct LLAgentWearables::InventoryBudget')+';\n'+body(src,'struct LLAgentWearables::InventorySource')+';',
                      'FOUND':body(appearance,'struct LLFoundData')+';', 'RECOVERY_FIELDS':recovery_fields,'RECOVERY_METHODS':recovery_methods,'METHODS':methods}.items():
        unit=unit.replace('@'+key+'@',value)
    return unit

def run(ctx,result):
    execute(ctx,result,fixture(ctx.root),'wearable-inventory')
    result.summary='actual source/typed API/weak receipt bodies: refused source, graph/count/byte bounds, confirmed copy+link ordering, prefix retention, NULL/late receipts, OOM, shutdown'
