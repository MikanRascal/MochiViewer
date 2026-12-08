"""Canonical asset/upload source admission; fake scheduler and no production traffic."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = "viewer-asset-source"
STAGE = "source"
DESCRIPTION = "actual bounded upload source table: refusal ownership, preparation, retry checkpoint and shutdown"
GUARDS = "Busy loses a write or callback, accepted prefixes replay, parent/child deadlock, or source bytes escape quota."


def fixture(root):
    root = Path(root)
    source = (root/'indra/newview/lluploadqueue.cpp').read_text()
    assert source.count('LLUploadQueue::submit(') == 2, 'stale/uncompiled submit implementation'
    declaration = header(root/'indra/newview/lluploadqueue.h')
    declaration = declaration[declaration.index('class LLUploadQueue :'):declaration.index('#endif // LL_LLUPLOADQUEUE_H')]
    declaration = declaration.replace('private:', 'public:')
    states = body(source, 'struct LLUploadQueue::Pending\n') + ';\n' + body(source, 'struct LLUploadQueue::State\n') + ';'
    methods = '\n'.join(body(source, signature) for signature in (
        'std::shared_ptr<LLUploadQueue::State>& LLUploadQueue::retainedState(',
        'LLUploadQueue::LLUploadQueue(', 'LLUploadQueue::~LLUploadQueue(',
        'void LLUploadQueue::idle(', 'S32 LLUploadQueue::waitingCount(',
        'LLAdmission LLUploadQueue::submit(const Job&',
        'LLAdmission LLUploadQueue::submit(const std::string&',
        'void LLUploadQueue::purgeCancelled(', 'void LLUploadQueue::resume(',
        'void LLUploadQueue::pump('))
    unit = (root/'scripts/check/viewer_asset_source_fixture.cpp.in').read_text()
    return unit.replace('@ADMISSION@', header(root/'indra/llcommon/lladmission.h')).replace(
        '@CLASS@', declaration).replace('@STATES@', states).replace('@METHODS@', methods)


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), 'asset-source')
    result.summary = 'actual source table: count+bytes/nested progress, untouched refusal, no accepted replay, three OOM pause/resume, prepared lifetime and shutdown retention'
