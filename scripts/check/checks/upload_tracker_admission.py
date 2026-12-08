"""Actual upload retry metadata ownership and bounded graph retention."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = 'upload-tracker-admission'
STAGE = 'source'
DESCRIPTION = 'actual upload tracker count/metadata/retry-byte bounds and toast ID-only lifetime'
GUARDS = 'Retry toasts retain uncharged payloads, progress batches grow at capacity, or unknown outcomes replay.'


def fixture(root):
    root=Path(root)
    source=(root/'indra/newview/lluploadqueue.cpp').read_text()
    declaration=header(root/'indra/newview/lluploadqueue.h')
    declaration=declaration[declaration.index('class LLUploadTracker :'):declaration.index('// The worker side')].replace('private:','public:')
    start=source.index('LLUploadTracker::batch_t LLUploadTracker::begin(')
    end=source.index('//=============================================================================\n// LLUploadQueue',start)
    actual=source[start:end]
    assert '[item, id, can_show]' in actual and '[item, retries' not in actual
    unit=(root/'scripts/check/upload_tracker_fixture.cpp.in').read_text()
    return unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace('@CLASS@',declaration).replace('@METHODS@',actual)


def run(ctx,result):
    execute(ctx,result,fixture(ctx.root),'upload-tracker')
    result.summary = 'actual tracker: 256 batch cap, bounded display strings, 32MiB declared retry graph cap before copy, unknown/undeclared rejection, ID-only toast lifetime, explicit retry once, eviction notice and callback relookup'
