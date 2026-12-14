"""Actual material create/copy admission checkpoints, inert inventory/HTTP boundaries."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = 'material-upload-admission'
STAGE = 'source'
DESCRIPTION = 'actual material source before create/copy, partial metadata/upload admission and callback lifetime'
GUARDS = 'Busy reissues create/copy, discards prepared material, or invokes terminal callback on source refusal.'


def fixture(root):
    root=Path(root)
    source=(root/'indra/newview/llmaterialeditor.cpp').read_text()
    copied=body(source,'class LLMaterialEditorCopiedCallback :').replace('private:','public:')+';'
    created=body(source,'class LLObjectsMaterialItemCallback :').replace('private:','public:')+';'
    actual=body(source,'LLAdmission LLMaterialEditor::createInventoryItem(')
    ui=body(source,'void LLMaterialEditor::onSaveAsMsgCallback(')
    assert ui.index('if (!LLViewerAssetUpload::CheckAdmission(admission)) return;') < ui.index('mAssetStatus = PREVIEW_ASSET_LOADING')
    finish=body(source,'void LLMaterialEditor::finishSaveAs(')
    assert 'if (!upload_admitted && !updateInventoryItem(' in finish and 'else if(has_unsaved_changes && !upload_admitted)' in finish
    unit=(root/'scripts/check/material_upload_fixture.cpp.in').read_text()
    return unit.replace('@ADMISSION@',header(root/'indra/llcommon/lladmission.h')).replace('@COPIED@',copied).replace('@CREATED@',created).replace('@CREATE@',actual)


def run(ctx,result):
    execute(ctx,result,fixture(ctx.root),'material-upload')
    result.summary='actual create/copy controllers + create API: reserve-before-write, callback ownership, copy/create once, metadata and upload Busy checkpoints, prepared info retention, partial local refusal, timeout/late-ID and post-entry OOM no replay'
