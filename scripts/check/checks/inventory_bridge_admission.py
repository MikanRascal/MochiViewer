"""Actual bridge source records, dispatch, commit and UI entry bodies; inert boundaries."""
import runpy
from pathlib import Path

NAME = "inventory-bridge-admission"
STAGE = "source"
DESCRIPTION = "Inventory UI source ownership: bounded drafts, exact accepted cursor, paused refusal"
GUARDS = "#1734: local mutation or callback loss on refusal; accepted-prefix replay on resume"


def fixture(root, code=None):
    root = Path(root)
    helper = runpy.run_path(str(root / "scripts/check/checks/_admission_fixture.py"))
    if code is None:
        code = (root / "indra/newview/llinventorybridge.cpp").read_text()
    unit = (root / "scripts/check/inventory_bridge_admission_fixture.cpp.in").read_text()
    unit = unit.replace("@ADMISSION@", helper["header"](root / "indra/llcommon/lladmission.h"))
    unit = unit.replace("@BYTE_CHARGE@", helper["header"](root / "indra/llmessage/lladmissionutil.h"))
    unit = unit.replace("@OUTFIT_GROUP@", helper["body"]((root / "indra/newview/llinventorybridge.h").read_text(), "struct LLInventoryUIOutfitGroup") + ";")
    unit = unit.replace("@SOURCE@", helper["body"](code, "class LLInventoryBridgeWriteSource") + ";")
    unit = unit.replace("@PASTE_CALLBACK@", helper["body"](code, "class LLPasteIntoFolderCallback:") + ";")
    entries = "\n".join(helper["body"](code, name) for name in (
        "void LLInvFVBridge::purgeItem(", "bool LLItemBridge::renameItem(",
        "bool LLFolderBridge::renameItem(", "bool LLObjectBridge::renameItem(",
        "void LLFolderBridge::pasteLinkFromClipboard(", "LLAdmission LLFolderBridge::dropToOutfit(",
        "LLAdmission LLFolderBridge::dropToMyOutfits(", "LLAdmission LLFolderBridge::dropToMyOutfitsSubfolder("))
    import re
    facades = []
    for match in re.finditer(r"^(?:static )?LLAdmission inventory_ui_", code, re.M):
        text = code[match.start():]
        facades.append(helper["body"](text, text[:text.index("(") + 1]))
    declarations = """LLAdmission inventory_ui_copy(const LLUUID&, const std::vector<LLUUID>&, const LLPointer<LLInventoryCallback>&, S32 = -1);
LLAdmission inventory_ui_copy(const std::vector<LLUUID>&, const std::vector<LLUUID>&, const LLPointer<LLInventoryCallback>&, S32 = -1);
LLAdmission inventory_ui_links(const LLUUID&, const std::vector<LLUUID>&, const LLPointer<LLInventoryCallback>&, S32 = -1);
LLAdmission inventory_ui_links(const std::vector<LLUUID>&, const std::vector<LLUUID>&, const LLPointer<LLInventoryCallback>&, S32 = -1);
"""
    return unit.replace("@ENTRIES@", entries).replace("@FACADES@", declarations + "\n" + "\n".join(facades))


def run(ctx, result):
    helper = runpy.run_path(ctx.path("scripts/check/checks/_admission_fixture.py"))
    try:
        helper["execute"](ctx, result, fixture(ctx.root), "bridge-ui")
    except (OSError, ValueError) as error:
        result.fail(str(error))
    if result.passed:
        result.summary = "actual source/dispatch/commit/rename/purge: second-write Busy, OOM, cancel/reopen, stale completion, slots/bytes and unchanged UI refusal"
