"""Canonical pending read transaction, refusal model cleanup and generation fencing."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME='viewer-asset-read-admission'
STAGE='source'
DESCRIPTION='actual asset read registration, duplicate fanout, allocation rollback and stale-owner generation'
GUARDS='A refused fetch strands a model marker or old work enters a replacement storage generation.'


def fixture(root):
    root=Path(root)
    base=(root/'indra/llmessage/llassetstorage.cpp').read_text()
    viewer=(root/'indra/newview/llviewerassetstorage.cpp').read_text()
    declaration=(root/'indra/llmessage/llassetstorage.h').read_text()
    keys=declaration[declaration.index('    struct PendingKey\n'):declaration.index('    request_list_t::iterator erasePendingDownload')]
    methods='\n'.join(body(base,s) for s in ('LLAdmission LLAssetStorage::addPendingDownload(', 'void LLAssetStorage::removeAndCallbackPendingDownloads('))
    methods+='\n'+'\n'.join(body(viewer,s) for s in ('bool LLViewerAssetStorage::isCurrentRequestOwner(', 'LLViewerAssetStorage::~LLViewerAssetStorage(', 'void LLViewerAssetStorage::queueRequestHttp(', 'bool LLViewerAssetStorage::enqueueRead(', 'void LLViewerAssetStorage::drainDeferredReads('))
    coro=body(viewer,'void LLViewerAssetStorage::assetRequestCoro(')
    assert coro.count('!isCurrentRequestOwner(this, generation)')>=3
    assert 'attempt < 240' in coro and 'suspendUntilTimeout(.25f)' in coro
    ctors='\n'.join(body(viewer,s) for s in ('LLViewerAssetStorage::LLViewerAssetStorage(LLMessageSystem *msg, LLXferManager *xfer, const LLHost &upstream_host)', 'LLViewerAssetStorage::LLViewerAssetStorage(LLMessageSystem *msg, LLXferManager *xfer)'))
    unit=(root/'scripts/check/viewer_asset_read_fixture.cpp.in').read_text()
    return unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace('@KEYS@',keys).replace('@METHODS@',methods).replace('@CTORS@',ctors)


def run(ctx,result):
    execute(ctx,result,fixture(ctx.root),'asset-read')
    result.summary='actual read/index methods: all observed registration/factory allocation faults release model marker once, duplicate bounded observer and reverse fanout despite thrown callback, quota refusal, reask and same-address generation rejection'
