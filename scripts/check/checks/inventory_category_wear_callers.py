"""Actual boolean category-drag branches with an explicit typed appearance boundary."""
from pathlib import Path
import runpy
NAME = 'inventory-category-wear-callers'
STAGE = 'source'
DESCRIPTION = 'category drag handlers consume whole-wear admission without fake bool or callback success'
GUARDS = 'Boolean success or immediate callback on refused category wear, lost original callback, uncharged graph'

def fixture(root):
    root=Path(root)
    helper=runpy.run_path(str(root/'scripts/check/checks/_admission_fixture.py'))
    bridge=runpy.run_path(str(root/'scripts/check/checks/inventory_bridge_admission.py'))
    prefix=bridge['fixture'](root).split('int main()')[0]
    header=(root/'indra/newview/llappearancemgr.h').read_text()
    start=header.index('LLAdmission tryWearInventoryCategory(')
    api=header[start:header.index(';',start)+1]
    prefix=prefix.replace('struct LLAppearanceMgr\n{','struct LLAppearanceMgr\n{\n    '+api,1)
    source=(root/'indra/newview/llinventorybridge.cpp').read_text()
    methods=helper['body'](source,'static size_t inventory_ui_callback_bytes(')
    for kind,path,marker in (
        ('bridge','llinventorybridge.cpp','bool LLFolderBridge::dragCategoryIntoFolder('),
        ('gallery','llinventorygallery.cpp','bool dragCategoryIntoFolder(')):
        code=(root/'indra/newview'/path).read_text()
        actual=helper['body'](code,marker)
        # Select the two actual production branches; all unrelated drag services
        # and hover admission checks remain outside this fixture's boundary.
        target=actual[actual.index('// if target is current outfit folder we use link'):]
        agent=helper['body'](target,'else if (move_is_into_current_outfit &&')
        library=actual[actual.index('else if (LLToolDragAndDrop::SOURCE_LIBRARY == source)'):]
        library=helper['body'](library,'if (accept && drop)')
        callback=', const LLPointer<LLInventoryCallback>& cb' if kind=='bridge' else ''
        methods+='\nbool '+kind+'Agent(LLInventoryCategory* inv_cat, bool move_is_into_current_outfit'+callback+') { if (false) {} '+agent+' return true; }'
        methods+='\nbool '+kind+'Library(LLInventoryCategory* inv_cat, bool accept, bool drop'+callback+') { '+library+' return accept; }'
    unit=(root/'scripts/check/inventory_category_wear_callers_fixture.cpp.in').read_text()
    return unit.replace('@BRIDGE@',prefix).replace('@METHODS@',methods)

def run(ctx,result):
    helper=runpy.run_path(ctx.path('scripts/check/checks/_admission_fixture.py'))
    try:
        helper['execute'](ctx,result,fixture(ctx.root),'category-wear-callers')
    except (OSError,ValueError) as error:
        result.fail(str(error))
    if result.passed:
        result.summary='actual bridge/gallery agent+library branches, real API declaration/selection receiver: Busy/Closed/OOM false with no callback; Accepted retains original callback+budget until terminal delivery; flags and opaque/hover behavior; inert appearance source boundary'
