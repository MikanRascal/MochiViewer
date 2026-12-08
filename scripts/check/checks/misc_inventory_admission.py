"""Canonical misc inventory caller admission/state fixtures; no server or viewer."""
from pathlib import Path
from checks._admission_fixture import body, header, execute

NAME = "misc-inventory-admission"
STAGE = "source"
DESCRIPTION = "misc inventory callers retain UI/model source on typed refusal"
GUARDS = "Inventory refusal advances local model/pending flags, closes a dialog, accepts a drop or replays a folder create."


def fixture(root):
    root = Path(root)
    view = root / "indra/newview"
    def source(name):
        return (view / (name + ".cpp")).read_text()
    panel, side = source("llpanelpermissions"), source("llsidepaneliteminfo")
    friends, market, mesh = source("llfriendcard"), source("llfloatermarketplacelistings"), source("llfloatermeshbulkupload")
    opened, drag, menu = source("llfloateropenobject"), source("lltooldraganddrop"), source("llviewermenu")
    methods = [body(panel, "void LLPanelPermissions::" + name + "(") for name in ("onCommitName", "onCommitDesc")]
    methods += [body(side, "void LLSidepanelItemInfo::" + name + "(") for name in (
        "onCommitChanges", "onUpdateCallback", "onCommitPermissions", "onCommitSaleInfo")]
    methods += [body(friends, "void LLFriendCardsManager::" + name + "(") for name in (
        "ensureFriendsFolderExists", "ensureFriendsAllFolderExists")]
    methods += [body(market, "void LLPanelMarketplaceListings::onAddButtonClicked("),
                body(market, "void LLFloaterMarketplaceListings::setRootFolder("),
                body(mesh, "void LLFloaterMeshBulkUpload::ensureFolder("),
                body(opened, "bool LLFloaterOpenObject::moveToInventory("),
                body(opened, "void LLFloaterOpenObject::onClickMoveToInventory(")]
    start = body(menu, "void handle_grab_baked_texture(EBakedTextureIndex baked_tex_index)\n")
    menu_tail = start[start.index("        if (!inventory_operation_admitted(item->updateServer(true)))"):]
    menu_tail = menu_tail[:menu_tail.index("    }\n    else")]
    drops = []
    cursor = 0
    for index in range(2):
        cursor = drag.index("if (!inventory_operation_admitted(copy_inventory_item(", cursor)
        end = drag.index("return ACCEPT_NO;", cursor) + len("return ACCEPT_NO;")
        drops.append("int drop" + str(index) + "(LLViewerInventoryItem* item, LLPointer<LLInventoryCallback> cb) {\n"
                     + drag[cursor:end] + "\nreturn ACCEPT_YES_SINGLE;\n}")
        cursor = end
    login = source("llpanellogin")
    # updateServer here is a local void grid/login UI method, not typed inventory I/O.
    assert "void LLPanelLogin::updateServer()" in login
    assert "update_inventory_item(" not in login and "createNewCategory(" not in login
    assert "mFolderCreationFailed = false;" in mesh
    callback = body(opened, "void LLFloaterOpenObject::callbackCreateInventoryCategory(")
    callback_guard = callback[callback.index("{") + 1:callback.index("    LLCatAndWear*")]
    recovery = next(line.strip() for line in friends.splitlines() if "if (cards_manager.getManagerState() == INIT)" in line)
    template = (root / "scripts/check/misc_inventory_admission_fixture.cpp.in").read_text()
    for marker, value in {
        "@ADMISSION@": header(root / "indra/llcommon/lladmission.h"),
        "@PROPERTIES@": body(side, "class PropertiesChangedCallback :") + ";",
        "@FRIENDSTATES@": body((view / "llfriendcard.h").read_text(), "enum EManagerState") + ";",
        "@METHODS@": "\n\n".join(methods),
        "@MENU@": menu_tail,
        "@DROPS@": "\n".join(drops),
        "@OPENCALLBACK@": callback_guard,
        "@FRIENDRECOVERY@": recovery,
    }.items():
        template = template.replace(marker, value)
    return template


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), "misc-inventory")
    result.summary = "actual caller methods/tails: refused draft/pending/close/drop, weak synchronous callbacks, nested folder source recovery, accepted-failure no replay; inert inventory/UI"
