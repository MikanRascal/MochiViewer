"""Actual material texture UI admission/callback gate with fake image/transport boundaries."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME='material-texture-admission'
STAGE='source'
DESCRIPTION='actual material texture gate: synchronous completion, partial Busy, counters and draft lifetime'
GUARDS='A synchronous callback loses a counter, closes over source pixels, or saves partial material after Busy.'


def fixture(root):
    root=Path(root)
    source=(root/'indra/newview/llmaterialeditor.cpp').read_text()
    h=(root/'indra/newview/llmaterialeditor.h').read_text()
    slot=body(h,'struct UploadSlot\n')+';'
    actual='\n'.join(body(source,s) for s in ('LLAdmission LLMaterialEditor::saveTexture(', 'void LLMaterialEditor::onTextureUploaded(', 'void LLMaterialEditor::setFailedToUploadTexture(', 'S32 LLMaterialEditor::saveTextures('))
    unit=(root/'scripts/check/material_texture_fixture.cpp.in').read_text()
    return unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace('@SLOT@',slot).replace('@METHODS@',actual)


def run(ctx,result):
    execute(ctx,result,fixture(ctx.root),'material-texture')
    result.summary='actual texture gate/save loop: untouched local refusal, accepted async exact counters, synchronous success/failure after admission, partial prefix Busy retains unsent pixels/draft without JSON save or callback recursion, explicit reask skips saved prefix'
