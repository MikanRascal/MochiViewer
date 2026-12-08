"""Canonical upload dialog source sequencing with inert UI/asset/queue boundaries."""
from pathlib import Path
from checks._admission_fixture import body, header, execute

NAME = "upload-dialog-admission"
STAGE = "source"
DESCRIPTION = "upload dialogs retain drafts and bounded sound source before typed admission"
GUARDS = "A refused upload closes/discards a draft, starts progress, advances a sound part or replays an accepted write."


def fixture(root):
    root = Path(root)
    view = root / "indra/newview"
    sound = (view / "llsoundsplitupload.cpp").read_text()
    methods = "\n".join(body(sound, marker) for marker in (
        "double LLSoundSplitUpload::getSegmentSeconds(", "std::vector<LLAudioSplitPart> LLSoundSplitUpload::planFor(",
        "std::string LLSoundSplitUpload::formatPartSeconds(", "std::shared_ptr<LLSoundSplitUpload> LLSoundSplitUpload::create(",
        "LLSoundSplitUpload::LLSoundSplitUpload(", "bool LLSoundSplitUpload::retainedBytes(",
        "LLAdmission LLSoundSplitUpload::start(", "LLAdmission LLSoundSplitUpload::uploadPart(",
        "LLAdmission LLSoundSplitUpload::pumpParts(", "void LLSoundSplitUpload::onPartFinished(",
        "void LLSoundSplitUpload::reportFailure(", "std::vector<LLUUID> LLSoundSplitUpload::getAssetIds(",
        "void LLSoundSplitUpload::reportDone(",
    ))
    assert "doOnIdle" not in sound and "retryRemaining" not in sound
    name = (view / "llfloaternamedesc.cpp").read_text()
    bvh = (view / "llfloaterbvhpreview.cpp").read_text()
    pose = (view / "slposecreator.cpp").read_text()
    snapshot = (view / "llsnapshotlivepreview.cpp").read_text()
    image = (view / "llfloaterimagepreview.cpp").read_text()
    region = (view / "llregionmapcapture.cpp").read_text()
    image_ok = body(image, "void LLFloaterImagePreview::onBtnOK()")
    # Execute the exact changed submission/commit tail, with encoding and GPU
    # preparation outside the fixture. This is source extraction, not a copied guard.
    image_tail = image_ok[image_ok.index("            if (!LLViewerAssetUpload::CheckAdmission("):]
    image_tail = image_tail[:image_tail.index("        }\n        else")]
    image_close = image_ok[image_ok.index("    if (accepted) closeFloater(false);"):].removesuffix("}")
    assert 'setEnabled(false)' not in image_ok[:image_ok.index("upload_new_resource(")]
    region_upload = body(region, "void LLRegionMapCapture::uploadMap(")
    region_guard = next(line.strip() for line in region_upload.splitlines() if "CheckAdmission(upload_new_resource(info))" in line)
    snapshot_upload = body(snapshot, "bool LLSnapshotLivePreview::uploadSnapshotTexture(")
    snapshot_submit = next(line.strip() for line in snapshot_upload.splitlines() if "uploaded = LLViewerAssetUpload::CheckAdmission(" in line)
    snapshot_count = snapshot_upload[snapshot_upload.index("    if (uploaded) add("):].removesuffix("}")
    template = (root / "scripts/check/upload_dialog_admission_fixture.cpp.in").read_text()
    replacements = {
        "@ADMISSION@": header(root / "indra/llcommon/lladmission.h"),
        "@SOUNDCLASS@": body((view / "llsoundsplitupload.h").read_text(), "class LLSoundSplitUpload :").replace("private:", "public:") + ";",
        "@PARTCLASS@": body(sound, "class LLSoundPartUploadInfo :").replace("private:", "public:") + ";",
        "@SOUNDMETHODS@": methods,
        "@NAMEOK@": body(name, "void LLFloaterNameDesc::onBtnOK("),
        "@SOUNDOK@": body(name, "void LLFloaterSoundPreview::onBtnSoundOK("),
        "@BVHOK@": body(bvh, "void LLFloaterBvhPreview::onBtnOK("),
        "@POSE@": body(pose, "void SLPoseCreator::uploadAndPlay("),
        "@SAVE@": body(snapshot, "bool LLSnapshotLivePreview::saveTexture("),
        "@SNAPSHOTCALLERS@": body((view / "llfloatersnapshot.cpp").read_text(), "bool LLFloaterSnapshot::saveTexture()")
        + "\n" + body((view / "llfloatersimplesnapshot.cpp").read_text(), "bool LLFloaterSimpleSnapshot::saveTexture()")
        + "\n" + body((view / "llpanelsnapshotinventory.cpp").read_text(), "void LLPanelSnapshotInventory::performTimedAction("),
        "@IMAGE@": image_tail + image_close,
        "@REGION@": region_guard,
        "@SNAPSHOT@": snapshot_submit + "\n" + snapshot_count,
    }
    for marker, source in replacements.items():
        template = template.replace(marker, source)
    return template


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), "upload-dialog")
    result.summary = "actual dialog tails/controllers + sound root: refusal retains draft/motion/snapshot, bounded PCM/model, accepted-prefix/terminal/cancel ownership; inert UI/IO/queue"
