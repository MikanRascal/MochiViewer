"""Actual typed item-wear admission, source phases, receipts and callback lifetime."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = "appearance-items-source"
STAGE = "source"
DESCRIPTION = "whole wear batch owns bounded IDs/callback before COF edits and retains confirmed copy/prefix across Busy"
GUARDS = "Void wear inferred accepted, library copy replayed, COF changes before source admission, lost callback/quota, or false completion destructor."


def fixture(root):
    root=Path(root)
    source=(root/'indra/newview/llappearancemgr.cpp').read_text()
    hdr=(root/'indra/newview/llappearancemgr.h').read_text()
    declarations=[]
    for marker in ('LLAdmission tryWearItemsOnAvatar(', 'LLAdmission tryWearItemOnAvatar(',
                   'void wearItemsOnAvatar(', 'void wearItemOnAvatar('):
        start=hdr.index(marker);declarations.append(hdr[start:hdr.index(';',start)+1])
    start=hdr.index('    struct ItemWearAdmission;')
    end=hdr.index('    static bool itemWearPrompt',start)
    fields=hdr[start:hdr.index(';',end)+1]
    callback_classes='\n'.join(body(hdr,m).replace('private:','public:')+';' for m in (
        'class LLUpdateAppearanceOnDestroy:', 'class LLUpdateAppearanceAndEditWearableOnDestroy:',
        'class LLRequestServerAppearanceUpdateOnDestroy:'))
    states=body(source,'struct LLAppearanceMgr::ItemWearBudget')+';\n'+body(source,'struct LLAppearanceMgr::ItemWearAdmission')+';'
    methods='\n'.join(body(source,m) for m in (
        'LLAdmission LLAppearanceMgr::tryWearItemsOnAvatar(', 'LLAdmission LLAppearanceMgr::tryWearItemOnAvatar(',
        'void LLAppearanceMgr::wearItemsOnAvatar(', 'void LLAppearanceMgr::wearItemOnAvatar(',
        'bool LLAppearanceMgr::itemWearPrompt(', 'void LLAppearanceMgr::pauseItemWearAdmission(',
        'void LLAppearanceMgr::serviceItemWearAdmissions()', 'void LLAppearanceMgr::serviceItemWearAdmission(',
        'void LLAppearanceMgr::cleanup()',
        'LLUpdateAppearanceOnDestroy::LLUpdateAppearanceOnDestroy(', 'void LLUpdateAppearanceOnDestroy::fire(',
        'LLUpdateAppearanceOnDestroy::~LLUpdateAppearanceOnDestroy()',
        'LLUpdateAppearanceAndEditWearableOnDestroy::LLUpdateAppearanceAndEditWearableOnDestroy(',
        'LLUpdateAppearanceAndEditWearableOnDestroy::~LLUpdateAppearanceAndEditWearableOnDestroy()',
        'LLRequestServerAppearanceUpdateOnDestroy::~LLRequestServerAppearanceUpdateOnDestroy()'))
    assert 'mgr->serviceItemWearAdmissions();' in body(source,'void LLAppearanceMgr::onIdle(')
    assert 'cleanup();' in body(source,'LLAppearanceMgr::~LLAppearanceMgr()')
    wear=body(source,'void LLAppearanceMgr::serviceItemWearAdmission(')
    assert 'try_rez_attachment(' in wear and 'rez_attachment(item_to_wear' not in wear
    unit=(root/'scripts/check/appearance_items_source_fixture.cpp.in').read_text()
    for marker,value in {'ADMISSION':header(root/'indra/llcommon/lladmission.h'), 'API':'\n'.join(declarations),
                         'FIELDS':fields, 'CALLBACKS':callback_classes,'STATES':states,'METHODS':methods,
                         'CATEGORY_STATE':body(hdr,'struct WearAdmission')+' mWearAdmission;'}.items():
        unit=unit.replace('@'+marker+'@',value)
    return unit


def run(ctx,result):
    from checks.experience_cache_admission import boost_include
    execute(ctx,result,fixture(ctx.root),'appearance-items',boost_include(ctx))
    result.summary='actual source/receipt/destructor bodies: batch ownership/bounds, Busy prefix, library UUID, duplicate/late guards, typed attachments/human wait, quota lifetime, OOM'
