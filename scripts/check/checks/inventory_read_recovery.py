"""Actual model-backed read recovery, coalescer and legacy read lease."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME='inventory-read-recovery'
STAGE='source'
DESCRIPTION='actual bounded model-intent traversal, coalescing generations and legacy admission'
GUARDS='Local refusal loses dirty model intent, old read consumes newer demand, or hidden overflow/retry history grows.'

def fixture(root):
    root=Path(root)
    source=(root/'indra/newview/llinventorymodelbackgroundfetch.cpp').read_text()
    model=(root/'indra/newview/llviewerinventory.h').read_text()
    declarations=header(root/'indra/newview/llinventorymodelbackgroundfetch.h').replace('protected:', 'public:').replace('private:', 'public:')
    methods='\n'.join(body(source, marker) for marker in (
        'LLInventoryReadIntent* LLInventoryModelBackgroundFetch::readIntent(',
        'void LLInventoryModelBackgroundFetch::deferDescendantReads(',
        'void LLInventoryModelBackgroundFetch::onAISContentCalback(',
        'void LLInventoryModelBackgroundFetch::onAISFolderCalback(',
        'void LLInventoryModelBackgroundFetch::readAdmissionWarning(',
        'bool LLInventoryModelBackgroundFetch::ensureReadDriver(',
        'void LLInventoryModelBackgroundFetch::noteReadAllocationFailure(',
        'void LLInventoryModelBackgroundFetch::serviceReadAdmission(',
        'bool LLInventoryModelBackgroundFetch::queueRead(',
        'LLInventoryModelBackgroundFetch::FetchQueueInfo LLInventoryModelBackgroundFetch::modelReadInfo(',
        'void LLInventoryModelBackgroundFetch::consumeRead(',
        'void LLInventoryModelBackgroundFetch::abandonRead(',
        'void LLInventoryModelBackgroundFetch::recoverModelReads(',
        'bool LLInventoryModelBackgroundFetch::folderReadInFlight(',
        'LLAdmission LLInventoryModelBackgroundFetch::requestFolderResync(',
        'void LLInventoryModelBackgroundFetch::scheduleFolderFetch(',
        'void LLInventoryModelBackgroundFetch::scheduleItemFetch(',
        'LLAdmission LLInventoryModelBackgroundFetch::requestItemFetch(',
        'void LLInventoryModelBackgroundFetch::coalesceItemFetchesViaAis(',
        'void LLInventoryModelBackgroundFetch::onAISCoalescedItemsCallback(',
        'void LLInventoryModelBackgroundFetch::retainPoppedRead(',
        'bool LLInventoryModelBackgroundFetch::postLegacyRead(',
        'void LLInventoryModelBackgroundFetch::bulkFetch()',
        'void LLInventoryModelBackgroundFetch::backgroundFetch()',
        'LLAdmission LLInventoryModelBackgroundFetch::bulkFetchViaAis(const FetchQueueInfo&'))
    lease=body(source,'class LLInventoryModelBackgroundFetch::PendingRead\n')+';\n'+body(source,'class LLInventoryModelBackgroundFetch::ReadLease\n')+';\n'
    lease+=body(source,'std::shared_ptr<LLInventoryModelBackgroundFetch::ReadLease>\nLLInventoryModelBackgroundFetch::reserveLegacyRead(')
    unit=(root/'scripts/check/inventory_read_recovery_fixture.cpp.in').read_text()
    for key,value in dict(ADMISSION=header(root/'indra/llcommon/lladmission.h'),
        INTENT=body(model,'struct LLInventoryReadIntent\n')+';\n'+body(model,'struct LLInventoryCategoryReadIntent :')+';',
        DECLARATIONS=declarations, LEASE=lease,METHODS=methods).items():
        unit=unit.replace('@'+key+'@',value)
    return unit

def run(ctx,result):
    execute(ctx,result,fixture(ctx.root),'read-recovery')
    result.summary='actual header/helpers/gate/coalescer/legacy submit: model overflow/OOM recovery, bounded traversal, owner epoch, old-response fresh-generation preservation, original source nodes, abandonment/duplicate/shutdown and legacy local refusal; inert HTTP/model boundaries'
