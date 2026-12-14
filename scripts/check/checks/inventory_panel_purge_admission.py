"""Actual inventory panel purge confirmation/controller, inert model and native API."""
from pathlib import Path
from checks._admission_fixture import body, header, execute

NAME = "inventory-panel-purge-admission"
STAGE = "source"
DESCRIPTION = "purge selection retains refused suffix and deselects only admitted rows"
GUARDS = "Ignored purge admission loses unsubmitted selection, replays accepted rows or touches a stale panel/row."


def fixture(root):
    root = Path(root)
    source = (root / "indra/newview/llinventorypanel.cpp").read_text()
    methods = "\n".join(body(source, marker) for marker in (
        "void LLInventoryPanel::purgeSelectedItems()",
        "void LLInventoryPanel::callbackPurgeSelectedItems("))
    template = (root / "scripts/check/inventory_panel_purge_admission_fixture.cpp.in").read_text()
    return template.replace("@ADMISSION@", header(root / "indra/llcommon/lladmission.h")).replace("@METHODS@", methods)


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), "panel-purge")
    result.summary = "actual confirmation/callback: first refusal retains suffix, accepted rows never replayed, weak owner/fresh row lookup, 512-ID bound; inert UI/model/transport"
