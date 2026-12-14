"""Actual bulk source/cursor and material texture child checkpoints."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME='bulk-upload-admission'
STAGE='source'
DESCRIPTION='actual bulk source reservation, scan cursor and material child admission checkpoint'
GUARDS='Busy loses a scan/prepared texture or replays any accepted prefix/callback.'


def fixture(root):
    root=Path(root)
    source=(root/'indra/newview/llbulkupload.cpp').read_text()
    decl=header(root/'indra/newview/llbulkupload.h')
    structs=body(source,'struct Tex\n')+';\n'+body(source,'struct Mat\n')+';'
    methods='\n'.join(body(source,s) for s in ('LLAdmission after(', 'LLAdmission startNext(', 'LLAdmission startMaterial(', 'void onTexture(', 'void materialFinished('))
    unit=(root/'scripts/check/bulk_upload_fixture.cpp.in').read_text()
    return unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace('@HEADER@',decl).replace('@MATSTRUCTS@',structs).replace('@MATMETHODS@',methods).replace('@ROOT@',body(source,'class BulkUploadSource\n')+';').replace('@START@',body(source,'LLAdmission LLBulkUpload::start('))


def run(ctx,result):
    execute(ctx,result,fixture(ctx.root),'bulk-upload')
    result.summary='actual bulk start/root and material admission methods: source-count/bytes/refusal, eight-child turn bound, accepted-prefix cursor including synchronous failure, held prepared child, explicit suffix cancel, texture Busy and partial not-submitted masks, create once and terminal release'
