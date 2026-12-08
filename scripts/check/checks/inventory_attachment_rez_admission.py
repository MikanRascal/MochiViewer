"""Actual typed rez/confirmation receipts connected to the actual child producer."""
from pathlib import Path
import runpy

NAME = "inventory-attachment-rez-admission"
STAGE = "source"
DESCRIPTION = "Typed attachment UI: bounded confirmation receipts, real child admission and no false advancement"
GUARDS = "#1734: Accepted inferred from void, duplicate replace response, lost Busy source or false refusal after admission"


def run(ctx, result):
    helper = runpy.run_path(ctx.path("scripts/check/checks/_admission_fixture.py"))
    child = runpy.run_path(ctx.path("scripts/check/checks/inventory_attachment_admission.py"))
    try:
        boundary = child["fixture"](ctx.root)
        boundary = boundary[:boundary.index("int main()")].replace("\nvoid reset()", "\nvoid resetAttachmentData()")
        code = Path(ctx.path("indra/newview/llinventorybridge.cpp")).read_text()
        if code.count("bool confirm_attachment_rez(const LLSD& notification, const LLSD& response)\n{") != 1:
            raise ValueError("expected exactly one registered confirmation handler definition")
        methods = helper["body"](code, "class LLAttachmentRezAdmission\n{") + ";\n"
        for marker in ("bool attachment_rez_waiting_for_user(", "bool attachment_rez_has_admission(",
                       "static LLAdmission try_rez_attachment_impl(",
                       "LLAdmission try_rez_attachment(const LLUUID&", "LLAdmission try_rez_attachment(LLViewerInventoryItem*",
                       "void rez_attachment(LLViewerInventoryItem*", "bool confirm_attachment_rez(const LLSD& notification, const LLSD& response)\n{"):
            methods += "\n" + helper["body"](code, marker)
        unit = Path(ctx.path("scripts/check/inventory_attachment_rez_admission_fixture.cpp.in")).read_text()
        unit = unit.replace("@CHILD@", boundary).replace("@METHODS@", methods)
        helper["execute"](ctx, result, unit, "attachment-rez", include=("-Wno-reorder",))
    except (OSError, ValueError) as error:
        result.fail(str(error))
    if result.passed:
        result.summary = "actual typed rez/receipts + actual tryAdd: user wait/cancel, Busy retention, positive receipt, duplicate/stale response, UI OOM after acceptance, RLVa, legacy confirmed-source retention"
