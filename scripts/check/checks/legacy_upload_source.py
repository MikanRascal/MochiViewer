"""Actual legacy upload source preserves accepted store/charge/create prefixes."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME='legacy-upload-source'
STAGE='source'
DESCRIPTION='actual legacy helper root: native store evidence, charge/create checkpoints, custom userdata and picker cursor'
GUARDS='Busy re-stores/recharges a confirmed asset, loses a selected file, or calls a custom callback on refusal.'


def fixture(root):
    root=Path(root)
    source=(root/'indra/newview/llviewermenufile.cpp').read_text()
    callback=body(source,'void upload_done_callback(')
    controller=body(source,'class LLLegacyUploadSource\n')+';'
    helper=body(source,'LLAdmission upload_new_resource(const LLResourceUploadInfo::ptr_t&')
    unit=(root/'scripts/check/legacy_upload_source_fixture.cpp.in').read_text()
    return unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace('@DATA@',header(root/'indra/newview/llresourcedata.h')).replace('@CALLBACK@',callback).replace('@CONTROLLER@',controller).replace('@HELPER@',helper)


def run(ctx,result):
    execute(ctx,result,fixture(ctx.root),'legacy-upload-source')
    result.summary='actual legacy source/helper: reserve before prepare/store, Busy preserves custom callback+userdata, synchronous terminal once, confirmed store/charge not repeated on create Busy/OOM, charge zero/throw uncertain-held, pre-send allocation retry, picker peek/retained next-info/no cursor advance until Accepted'
