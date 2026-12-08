"""Native legacy asset admission transaction with inert message/cache/file boundaries."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = "viewer-asset-legacy-admission"
STAGE = "source"
DESCRIPTION = "actual legacy store admission: count/bytes, prepare failure, transfer proof, uncertain send and source-file lifetime"
GUARDS = "A retryable refusal follows possible send, callback fires on refusal, or tempfile disappears before success."


def fixture(root):
    root = Path(root)
    source = (root/'indra/newview/llviewerassetstorage.cpp').read_text()
    definitions = '\n'.join(body(source, signature) for signature in (
        'LLAdmission LLViewerAssetStorage::tryStoreAssetData(const LLTransactionID&',
        'LLAdmission LLViewerAssetStorage::tryStoreAssetData(const std::string&'))
    unit = (root/'scripts/check/viewer_asset_legacy_fixture.cpp.in').read_text()
    return unit.replace('@ADMISSION@', header(root/'indra/llcommon/lladmission.h')).replace('@METHODS@', definitions)


def run(ctx, result):
    execute(ctx,result,fixture(ctx.root),'asset-legacy')
    result.summary = 'actual native legacy overloads: every observed allocation, count/bytes/invalid-cache refusal, inline+xfer protocol, send-entry uncertainty, tempfile success-only deletion'
