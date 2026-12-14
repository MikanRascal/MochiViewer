"""Actual fixed attachment records, producer, packet builder and arrival hook."""
from pathlib import Path
import runpy

NAME = "inventory-attachment-admission"
STAGE = "source"
DESCRIPTION = "Attachment source: fixed records, atomic admission, packet-prefix ownership and no uncertain replay"
GUARDS = "#1734: unbounded attachment queue, refused side effects, popped unsent packet or replay after ambiguous send"


def fixture(root):
    root = Path(root)
    helper = runpy.run_path(str(root / "scripts/check/checks/_admission_fixture.py"))
    source = (root / "indra/newview/llattachmentsmgr.cpp").read_text()
    header = (root / "indra/newview/llattachmentsmgr.h").read_text()
    unit = (root / "scripts/check/inventory_attachment_admission_fixture.cpp.in").read_text()
    unit = unit.replace("@ADMISSION@", helper["header"](root / "indra/llcommon/lladmission.h"))
    for token, marker in (("INFO", "struct AttachmentsInfo"), ("QUEUE", "class attachments_vec_t"),
                          ("TIMES", "class LLItemRequestTimes:")):
        unit = unit.replace("@" + token + "@", helper["body"](header, marker) + ";")
    methods = []
    for marker in ("LLAdmission LLAttachmentsMgr::tryAddAttachmentRequest(",
                   "void LLAttachmentsMgr::addAttachmentRequest(",
                   "void LLAttachmentsMgr::resumeAttachmentRequest(",
                   "void LLAttachmentsMgr::pauseAttachmentRequest(",
                   "bool LLAttachmentsMgr::prepareAttachmentRequest(",
                   "void LLAttachmentsMgr::requestAttachments(",
                   "void LLAttachmentsMgr::onAttachmentArrived(",
                   "LLAttachmentsMgr::LLItemRequestTimes::LLItemRequestTimes(",
                   "void LLAttachmentsMgr::LLItemRequestTimes::removeTime(",
                   "bool LLAttachmentsMgr::LLItemRequestTimes::getTime("):
        methods.append(helper["body"](source, marker))
    return unit.replace("@METHODS@", "\n".join(methods))


def run(ctx, result):
    helper = runpy.run_path(ctx.path("scripts/check/checks/_admission_fixture.py"))
    try:
        # Existing LLItemRequestTimes constructor order predates this change.
        helper["execute"](ctx, result, fixture(ctx.root), "attachment-source", include=("-Wno-reorder",))
    except (OSError, ValueError) as error:
        result.fail(str(error))
    if result.passed:
        result.summary = "actual queue/tryAdd/RLVa/packet/arrival: capacity+ID bytes, producer OOM, pre-send packet OOM, ambiguous handoff no replay, paused metadata, stale resume and arrival credit"
