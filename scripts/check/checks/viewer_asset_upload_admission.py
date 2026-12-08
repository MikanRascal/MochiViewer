"""Canonical upload checkpoint with inert transport/UI; no real writes."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = 'viewer-asset-upload-admission'
STAGE = 'source'
DESCRIPTION = 'actual typed upload admission, retained payload and slot/file local-refusal checkpoints'
GUARDS = 'Write refusal consumes a callback, replays a submitted slot/file, or changes progress before admission.'


def fixture(root):
    root = Path(root)
    source = (root/'indra/newview/llviewerassetupload.cpp').read_text()
    methods = '\n'.join(body(source, signature) for signature in (
        'bool addUploadRetained(', 'LLAdmission::Code uploadLocalCode(',
        'void LLResourceUploadInfo::deferAdmission(',
        'void LLResourceUploadInfo::resetAdmissionForRetry(',
        'bool LLResourceUploadInfo::retainedBytes(',
        'bool LLNewFileResourceUploadInfo::retainedBytes(',
        'bool LLNewBufferedResourceUploadInfo::retainedBytes(',
        'bool LLBufferedAssetUploadInfo::retainedBytes(',
        'bool LLScriptAssetUpload::retainedBytes(',
        'bool LLViewerAssetUpload::CheckAdmission(',
        'LLAdmission LLViewerAssetUpload::EnqueueInventoryUpload(',
        'LLAdmission LLViewerAssetUpload::EnqueueUploadCoproc('))
    assert 'mUploadPhase = LLResourceUploadInfo::UploadPhase::Finished' in body(source, 'void LLViewerAssetUpload::HandleUploadError(')
    info = (root/'indra/newview/llviewerassetupload.h').read_text()
    state = info[info.index('    bool mSourceQueued'):info.index('    LLTransactionID     mTransactionId;')]
    unit = (root/'scripts/check/viewer_asset_upload_fixture.cpp.in').read_text()
    return unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace(
        '@STATE@',state).replace('@METHODS@', methods).replace(
        '@SCOPE@',body(source,'struct UploadCoprocScope\n')+';').replace(
        '@CORO@',body(source,'void LLViewerAssetUpload::AssetInventoryUploadCoproc('))


def run(ctx,result):
    execute(ctx,result,fixture(ctx.root),'asset-upload')
    result.summary = 'actual upload entry/checkpoint: capacity/factory/OOM refusal, declared capacities, UI-only notice, slot/file not-submitted resumption, no timeout replay, callback exception and oversized uploader'
