"""Actual thumbnail source cursor retains unsent edits under backpressure."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = "inventory-thumbnail-admission"
STAGE = "source"
DESCRIPTION = "actual thumbnail source controller: stable unsent cursor, bounded retry/pause and close"
GUARDS = "Busy loses an edit, partially accepted rows replay, dead targets mutate, or close leaves an idle callback."


def fixture(root):
    root = Path(root)
    admission = header(root / "indra/llcommon/lladmission.h")
    source = (root / "indra/newview/llfloaterinventorythumbnailshelper.cpp").read_text()
    declaration = header(root / "indra/newview/llfloaterinventorythumbnailshelper.h")
    declaration = declaration.replace("private:", "public:")
    methods = [body(source, marker) for marker in (
        "LLFloaterInventoryThumbnailsHelper::~LLFloaterInventoryThumbnailsHelper(",
        "LLAdmission writeInventoryThumbnailID(",
        "void LLFloaterInventoryThumbnailsHelper::startThumbnailOperation(",
        "void LLFloaterInventoryThumbnailsHelper::continueThumbnailOperation(",
        "void LLFloaterInventoryThumbnailsHelper::thumbnailIdle(",
        "void LLFloaterInventoryThumbnailsHelper::updateButtonStates(")]
    template = (root / "scripts/check/inventory_thumbnail_admission_fixture.cpp.in").read_text()
    template = template.replace("@ADMISSION@", admission).replace("@CLASS@", declaration)
    template = template.replace("@METHODS@", "\n\n".join(methods))
    return template


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), "thumbnail")
    result.summary = "actual source controller: Busy/Closed/three OOM/resume, no accepted-prefix replay, target validation and idle cleanup"
