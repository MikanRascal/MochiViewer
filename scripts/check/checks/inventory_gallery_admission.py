"""Actual gallery paste/fanout and menu excerpts, with declared inert UI/model."""
from pathlib import Path
import runpy

NAME = "inventory-gallery-admission"
STAGE = "source"
DESCRIPTION = "Gallery whole-selection admission: mixed folders, fanout, purge, rename and unchanged refusal"
GUARDS = "#1734: accepted-prefix replay, ignored typed gallery writes or premature selection loss"

def run(ctx, result):
    helper = runpy.run_path(ctx.path("scripts/check/checks/_admission_fixture.py"))
    bridge = runpy.run_path(ctx.path("scripts/check/checks/inventory_bridge_admission.py"))
    try:
        prefix = bridge["fixture"](ctx.root).split("int main()")[0]
        code = Path(ctx.path("indra/newview/llinventorygallery.cpp")).read_text()
        entries = "\n".join(helper["body"](code, marker) for marker in (
            "void LLInventoryGallery::paste()", "void LLInventoryGallery::paste(const LLUUID&",
            "void LLInventoryGallery::pasteAsLink()", "void LLInventoryGallery::pasteAsLink(const LLUUID&"))
        menu = Path(ctx.path("indra/newview/llinventorygallerymenu.cpp")).read_text()
        # The exact purge branch is executable production text, not a lexical
        # call count; unrelated upload/open menu services are not simulated.
        purge = helper["body"](menu, 'else if ("purge" == action)')
        purge = purge[purge.index("{"):]
        entries += "\nvoid LLInventoryGalleryContextMenu::purge() " + purge
        entries += "\n" + helper["body"](menu, "void LLInventoryGalleryContextMenu::onRename(")
        outfits = Path(ctx.path("indra/newview/lloutfitslist.cpp")).read_text()
        entries += "\n" + helper["body"](outfits, "void LLOutfitListBase::groupOutfitsByPrefix()")
        unit = Path(ctx.path("scripts/check/inventory_gallery_admission_fixture.cpp.in")).read_text()
        helper["execute"](ctx, result, unit.replace("@BRIDGE@", prefix).replace("@ENTRIES@", entries), "gallery")
    except (OSError, ValueError) as error:
        result.fail(str(error))
    if result.passed:
        result.summary = "actual gallery paste/pasteAsLink + purge/rename excerpts with actual source/facades: mixed folder/item, second Busy/OOM, multi-destination cursor, slots/bytes/full unchanged selection, original callback"
