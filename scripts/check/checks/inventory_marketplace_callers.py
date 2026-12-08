"""Exact marketplace caller excerpts plus the real bounded selection receiver."""
from pathlib import Path
import runpy
NAME = 'inventory-marketplace-callers'
STAGE = 'source'
DESCRIPTION = 'marketplace UI submits whole mixed selection, retains refused callback and never fabricates completion'
GUARDS = 'Per-row accepted-prefix replay, premature clipboard clear, callback loss or opaque graph undercharge'

def run(ctx, result):
    helper = runpy.run_path(ctx.path('scripts/check/checks/_admission_fixture.py'))
    bridge = runpy.run_path(ctx.path('scripts/check/checks/inventory_bridge_admission.py'))
    try:
        root = Path(ctx.root)
        source = (root/'indra/newview/llinventorybridge.cpp').read_text()
        prefix = bridge['fixture'](root).split('int main()')[0]
        methods = helper['body'](source, 'static size_t inventory_ui_callback_bytes(')
        paste = helper['body'](source, 'void LLFolderBridge::perform_pasteFromClipboard()')
        paste = paste[paste.index('        const LLUUID parent_id(mUUID);'):]
        branch = helper['body'](paste, 'if (move_is_into_marketplacelistings)')
        methods += '\nvoid clipboardMarket(const std::vector<LLUUID>& objects, const LLUUID& parent_id, const LLPointer<LLInventoryCallback>& cb, S32 clipboard_generation) { bool move_is_into_marketplacelistings = true; '+branch+' }'
        unit = (root/'scripts/check/inventory_marketplace_callers_fixture.cpp.in').read_text()
        helper['execute'](ctx, result, unit.replace('@BRIDGE@', prefix).replace('@METHODS@', methods), 'marketplace-callers')
    except (OSError, ValueError) as error:
        result.fail(str(error))
    if result.passed:
        result.summary = 'actual clipboard marketplace branch + selection callback: whole mixed vector once, Busy/OOM keep source+clipboard, accepted root retains exact callback without firing, stale clipboard protection, measured graph/opaque refusal; root transport tested separately'
