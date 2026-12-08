"""Actual wearable UI entry and its actual two-stage retained source."""
from pathlib import Path
import runpy
NAME = "inventory-wearable-ui-admission"
STAGE = "source"
DESCRIPTION = "wearable UI transfers save plus COF refresh to one typed source and retains refused drafts"
GUARDS = "save/clear before source admission, old-link loss, accepted replacement replay or false success callback"

def run(ctx, result):
    helper = runpy.run_path(ctx.path("scripts/check/checks/_admission_fixture.py"))
    bridge = runpy.run_path(ctx.path("scripts/check/checks/inventory_bridge_admission.py"))
    try:
        prefix = bridge["fixture"](ctx.root).split("int main()")[0]
        source = Path(ctx.path("indra/newview/llpaneleditwearable.cpp")).read_text()
        entry = helper["body"](source, "void LLPanelEditWearable::saveChanges(")
        template = Path(ctx.path("scripts/check/inventory_wearable_ui_admission_fixture.cpp.in")).read_text()
        helper["execute"](ctx, result, template.replace("@BRIDGE@", prefix).replace("@ENTRY@", entry), "wearable-ui")
    except (OSError, ValueError) as error:
        result.fail(str(error))
    if result.passed:
        result.summary = "actual saveChanges: Busy/AllocationDeferred preserve draft/callback; save+COF refresh is one typed call with original description; Save As clears only Accepted; concrete receipt state machine covered separately"
