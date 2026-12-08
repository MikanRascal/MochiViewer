"""Actual legacy wire create and AIS compile-time route, with typed wrappers."""
from pathlib import Path
from checks._admission_fixture import body,header,execute
NAME='inventory-create-admission'
STAGE='source'
DESCRIPTION='actual settings/wearable/item create: typed admission, legacy wire retained and bounded callback owners'
GUARDS='Inferring accepted from void, deleting non-AIS route, callback loss on assembly OOM, uncertain send replay.'
def run(ctx,result):
    root=Path(ctx.root);text=(root/'indra/newview/llviewerinventory.cpp').read_text()
    creditBegin=text.index('    // Legacy create messages keep one registry-owned credit')
    creditEnd=text.index('LLAdmission create_inventory_item(',creditBegin)
    unit=(root/'scripts/check/inventory_create_admission_fixture.cpp.in').read_text()
    hdr=(root/'indra/newview/llviewerinventory.h').read_text()
    prototypes=[]
    for name in ['item','wearable','settings']:
        begin=hdr.index('LLAdmission create_inventory_'+name+'(')
        prototypes.append(hdr[begin:hdr.index(';',begin)+1])
    mapping={'PROTOTYPES':'\n'.join(prototypes),'ADMISSION':header(root/'indra/llcommon/lladmission.h'),'CREDIT':text[creditBegin:creditEnd],
      'CREATE':body(text,'LLAdmission create_inventory_item('),
      'WEARABLE':body(text,'LLAdmission create_inventory_wearable('),
      'SETTINGS':body(text,'LLAdmission create_inventory_settings('),
      'REGISTER':body(text,'U32 LLInventoryCallbackManager::registerCB('),
      'UNREGISTER':body(text,'void LLInventoryCallbackManager::unregisterCB('),
      'FIRE':body(text,'void LLInventoryCallbackManager::fire(')}
    for marker,code in mapping.items():unit=unit.replace('@'+marker+'@',code)
    execute(ctx,result,unit,'inventory-create-legacy')
    execute(ctx,result,unit,'inventory-create-ais',['-DUSE_AIS_FOR_NC'])
    result.summary='actual3 producers, both legacy+AIS builds: wire/name localization, exact wrapper statuses+declared graph bytes,256 lifetime cap/recovery, OOM rollback, source graph preserved on refusal/no uncertain send replay'
