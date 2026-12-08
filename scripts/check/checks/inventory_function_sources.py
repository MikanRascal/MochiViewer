"""Actual narrow caller retention and marketplace repair plan, inert boundaries."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME='inventory-function-sources'
STAGE='source'
DESCRIPTION='actual rename/favorite/new-subfolder/marketplace validation bounded sources and retained write receipts'
GUARDS='Ignored child refusal, repeated accepted prefix, false completion/empty-folder delete, or unbounded merchant validation queue.'
def fixture(root):
    root=Path(root);source=(root/'indra/newview/llinventoryfunctions.cpp').read_text();h=(root/'indra/newview/llinventoryfunctions.h').read_text();cb=(root/'indra/newview/llviewerinventory.h').read_text()
    unit=(root/'scripts/check/inventory_function_sources_fixture.cpp.in').read_text()
    methods='\n'.join(body(source,m) for m in ('void rename_category(LLInventoryModel* model, const LLUUID& cat_id, const std::string& new_name, LLPointer<LLInventoryCallback> cb, size_t retainedCallbackBytes)', 'void move_items_to_new_subfolder(', 'void favorite_send(', 'LLAdmission LLMarketplaceValidator::tryValidateMarketplaceListings(', 'void LLMarketplaceValidator::validateMarketplaceListings('))
    audit='typedef boost::function<void(S32 pending_callbacks, bool result)> validation_result_callback_t;\n'+body(source,'void validate_marketplacelistings(')
    methods+='\nLLMarketplaceValidator::LLMarketplaceValidator()=default;\nLLMarketplaceValidator::~LLMarketplaceValidator()=default;\n'
    for k,v in dict(ADMISSION=header(root/'indra/llcommon/lladmission.h'),CALLBACK_BASE=body(cb,'class LLInventoryCallback :')+';',CALLBACK_FUNCTION=body(cb,'class LLBoostFuncInventoryCallback:')+';',VALIDATOR_CLASS=body(h,'class LLMarketplaceValidator:')+';',PRODUCTION=body(source,'namespace InventoryFunctionSource'),AUDIT='bool sort_alpha(const LLViewerInventoryCategory*a,const LLViewerInventoryCategory*b){return a->getName()<b->getName();}\n'+audit,VALIDATION=body(source,'namespace InventoryValidationSource'),METHODS=methods,FAVORITE_CLASS=body(source,'class LLUpdateFavorite :')+';',UPLOAD_JOB=body((root/'indra/newview/lluploadqueue.h').read_text(),'struct Job\n')+';').items():unit=unit.replace('@'+k+'@',v)
    return unit

def run(ctx,result):
    source=(Path(ctx.root)/'indra/newview/llinventoryfunctions.cpp').read_text()
    h=(Path(ctx.root)/'indra/newview/llinventoryfunctions.h').read_text()
    if 'mValidationQueue' in h:result.fail('legacy unbounded validator queue remains')
    if 'removeCategory(' in body(source,'void validate_marketplacelistings('):result.fail('validator must not delete from optimistic local emptiness')
    execute(ctx,result,fixture(ctx.root),'function-sources',('-Wno-unused-parameter',))
    result.summary='actual4 function families + header/Job/callbacks:100 allocation faults; Busy/same callback, confirmed create prefix, UDP ACK/duplicate/zero/late/timeout, bounded overlap/bytes/tokens, stock/version repair, no optimistic deletion; inert transport/model/source table'
