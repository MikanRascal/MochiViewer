"""Selected production GLTF upload controller and preview admission source order.

The CPU fixture compiles the exact submitUploadPart, abortPendingUpload and
pumpUploadParts bodies, including their real weak-generation callbacks. Resource
accounting, image encoding, cache, UI and upload transport are inert boundaries.
The host assumes LLAdmission refusal means NO callback/ownership transfer;
Accepted may complete synchronously and retains its argument while doing so.
One terminal callback per accepted info and main-thread singleton lifetime are
required. This does not compile/verify the upstream upload queue or its ABI.
JSON serialization/finish and actual preview UI lifetime are outside this check.
No canned production bodies: the target functions must exist in the source tree.
"""
from pathlib import Path
import re
from checks._admission_fixture import body, execute, header

NAME = "upload-ui-admission"
STAGE = "source"
DESCRIPTION = "selected GLTF submit/cursor/weak-callback CPU fixture and preview accepted-only source order"
GUARDS = "Upload refusal loses prepared source, Accepted rolls counters back twice, accepted prefixes replay, or stale callbacks touch a replacement source."


def fixture(root):
    root = Path(root)
    source = (root / "indra/newview/gltfscenemanager.cpp").read_text()
    unit = (root / "scripts/check/upload_ui_admission_fixture.cpp.in").read_text()
    parts = {
        "ADMISSION": header(root / "indra/llcommon/lladmission.h"),
        "SUBMIT": body(source, "bool GLTFSceneManager::submitUploadPart("),
        "ABORT": body(source, "void GLTFSceneManager::abortPendingUpload("),
        "PUMP": body(source, "void GLTFSceneManager::pumpUploadParts("),
    }
    for name, value in parts.items():
        unit = unit.replace('@' + name + '@', value)
    return unit


def preview_errors(root):
    root = Path(root) / "indra/newview"
    bad = []
    for filename, signature, effects in (
        ("llpreviewnotecard.cpp", "bool LLPreviewNotecard::saveIfNeeded(",
         ("mEditor->makePristine();", "mAssetStatus = PREVIEW_ASSET_LOADING;", "setEnabled(false);")),
        ("llpreviewgesture.cpp", "void LLPreviewGesture::saveIfNeeded(",
         ("delayedUpload = true;", "item->setComplete(false);", "mDirty = false;")),
        ("llpreviewscript.cpp", "void LLPreviewLSL::saveIfNeeded(",
         ("getWindow()->incBusyCount();", "++mPendingUploads;", "mScriptEd->enableSave(false);",
          "mScriptEd->mEditor->makePristine();", "mScriptEd->mCompiling = true;")),
        ("llpreviewscript.cpp", "void LLLiveLSLEditor::saveIfNeeded(",
         ("getWindow()->incBusyCount();", "++mPendingUploads;", "mScriptEd->enableSave(false);",
          "mScriptEd->mEditor->makePristine();", "mScriptEd->mCompiling = true;")),
    ):
        selected = body((root / filename).read_text(), signature)
        selected = re.sub(r'//[^\n]*|/\*.*?\*/', '', selected, flags=re.S)
        gate = re.search(r'if\s*\(!LLViewerAssetUpload::CheckAdmission\(\s*'
                         r'LLViewerAssetUpload::EnqueueInventoryUpload\(url,\s*uploadInfo\)\)\)'
                         r'\s*(?:\{\s*delete gesture;\s*return;\s*\}|return(?: false)?;)', selected)
        if not gate:
            bad.append(signature + " must return on refused upload admission")
            continue
        for effect in effects:
            at = selected.find(effect)
            if at < gate.end():
                bad.append(signature + " must apply only after admission: " + effect)
        if "mPendingUploads = 0;" in selected:
            bad.append(signature + " must not reset outstanding accepted uploads")
    selected = body((root / "llpreview.cpp").read_text(), "void LLPreview::onCommit(")
    if not re.search(r'if\s*\(!inventory_operation_admitted\(new_item->updateServer\(false\)\)\)'
                     r'\s*return;\s*gInventory.updateItem\(new_item\);', selected):
        bad.append("preview description must stop before local commit on updateServer refusal")
    return bad


def run(ctx, result):
    try:
        for error in preview_errors(ctx.root):
            result.fail(error)
        declaration = Path(ctx.path("indra/newview/gltfscenemanager.h")).read_text()
        for member in ("bool submitUploadPart(U32& pending);", "size_t mUploadImageCursor",
                       "size_t mUploadBufferCursor", "std::shared_ptr<LLResourceUploadInfo> mDeferredUploadInfo"):
            if member not in declaration:
                result.fail("selected controller header boundary missing: " + member)
        unit = fixture(ctx.root)
    except (ValueError, FileNotFoundError) as error:
        result.fail("requires paired GLTF/preview admission production changes: " + str(error))
        return
    # These warnings exist in the selected production callback signatures/index
    # comparisons; keep all other compiler warnings fatal in the reduced host.
    execute(ctx, result, unit, "upload-ui", include=("-DGLTF_SIM_SUPPORT=1",
                                                  "-Wno-unused-parameter", "-Wno-sign-compare"))
    result.summary = ("actual GLTF submit/abort/pump: retained refusal/cursors, synchronous Accepted, "
                      "32MiB boundary, accepted-prefix and stale weak callbacks; preview source order; "
                      "typed/no-callback-refusal transport boundary is assumed")
