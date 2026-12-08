"""Exact read producer, model predicate, pre-widget gate and original cursor."""
from pathlib import Path
import runpy
NAME = 'outfit-read-admission'
STAGE = 'source'
DESCRIPTION = 'outfit list keeps original added-category cursor on refused links reads and revalidates wakeups'
GUARDS = 'Ignored fetchFolderAndLinks refusal, lost Added cursor, raw list after yield or false fetch completion'

def run(ctx, result):
    helper = runpy.run_path(ctx.path('scripts/check/checks/_admission_fixture.py'))
    try:
        root = Path(ctx.root)
        values = (root/'scripts/check/inventory_bridge_admission_fixture.cpp.in').read_text().split('// Inspect bounded ownership')[0]
        values = values.replace('@ADMISSION@',helper['header'](root/'indra/llcommon/lladmission.h')).replace('@BYTE_CHARGE@',helper['header'](root/'indra/llmessage/lladmissionutil.h'))
        values = values.replace('    void updateItem(', '    bool categoryComplete = false;\n    bool isCategoryComplete(const LLUUID& id) const { return categoryComplete && getCategory(id); }\n    void updateItem(',1)
        values = values.replace('template<class T> struct LLHandle { T* value = nullptr; T* get() const { return value; } };',
            'inline bool fixtureOwnerClosed = false;\ntemplate<class T> struct LLHandle { T* value = nullptr; T* get() const { return fixtureOwnerClosed ? nullptr : value; } };')
        source = (root/'indra/newview/lloutfitslist.cpp').read_text()
        header = (root/'indra/newview/lloutfitslist.h').read_text()
        field_start = header.index('        F64                         AddedReadNext')
        fields = header[field_start:header.index(';', header.index('AddedReadPaused',field_start))+1]
        predicate = helper['body'](source,'static bool outfit_category_read_ready(')
        method = helper['body'](source,'bool LLOutfitsList::admitAddedCategoryRead(')
        added = helper['body'](source,'void LLOutfitsList::updateAddedCategory(')
        prefix = added[added.index('{')+1:added.index('    std::string name = cat->getName();')]
        idle = helper['body'](source,'void LLOutfitListBase::onIdleRefreshList()')
        a = idle.index('        const LLUUID cat_id = (*mRefreshListState.AddedIterator);')
        b = idle.index('        ++mRefreshListState.AddedIterator;',a)+len('        ++mRefreshListState.AddedIterator;')
        unit=(root/'scripts/check/outfit_read_admission_fixture.cpp.in').read_text()
        for token,value in {'VALUES':values,'FIELDS':fields,'PREDICATE':predicate,'METHOD':method,'PREFIX':prefix,'CURSOR':idle[a:b]}.items(): unit=unit.replace('@'+token+'@',value)
        helper['execute'](ctx,result,unit,'outfit-read')
    except (OSError,ValueError) as error:
        result.fail(str(error))
    if result.passed:
        result.summary='actual bounded read root/model predicate/pre-widget gate/cursor: Busy+OOM retain original category, child refusals retain root, failure wakeup never complete, duplicate completion, empty weak-owner protocol, three-allocation pause and model/link readiness; inert queue/BGF/UI boundaries'
