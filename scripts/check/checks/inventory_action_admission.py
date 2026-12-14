"""Native selected inventory UI/helper bodies; inert queue, inventory and wire."""
from pathlib import Path
from checks._admission_fixture import body, execute, header
from checks._packages import include_flags, package_include

NAME = 'inventory-action-admission'
STAGE = 'source'
DESCRIPTION = 'actual inventory action plans, creation/menu callbacks and Lua follow-up admission'
GUARDS = 'Ignored typed refusal, optimistic mutation, missing suffix, accepted-prefix replay or recreated Lua item.'


def selected_function(source, marker):
    # The common body helper starts at the first brace. Skip the parameter
    # list first so a real default argument = {} is not mistaken for the body.
    start = source.index(marker)
    cursor = source.index('(', start) + 1
    depth = 1
    while depth:
        depth += (source[cursor] == '(') - (source[cursor] == ')')
        cursor += 1
    return source[start:cursor] + body(source[cursor:], '')


def fixture(root):
    root = Path(root)
    source = (root / 'indra/newview/llviewerinventory.cpp').read_text()
    hdr = (root / 'indra/newview/llviewerinventory.h').read_text()
    wearable = (root / 'indra/newview/llagentwearables.h').read_text()
    wearable_begin = wearable.index('    static LLAdmission tryCreateWearable(')
    mapping = {
        'ADMISSION': header(root / 'indra/llcommon/lladmission.h'),
        'BOOST_CALLBACK': body(hdr, 'class LLBoostFuncInventoryCallback:') + ';',
        'COMMIT': 'template<typename Commit>\n' + body(source, 'static void inventory_commit_admitted('),
        'SCRIPT': source[source.index('// A source lease exists'):source.index('void create_script_cb(')],
        'ACTIONS': source[source.index('// Inventory action sources'):source.index('\nLLAdmission try_create_inventory_callingcard(')],
        'CONSTANTS': source[source.index('const std::string NEW_LSL_NAME'):source.index('// ! REFACTOR !')],
        'WEARABLE_DECL': wearable[wearable_begin:wearable.index(';', wearable_begin) + 1],
        'QUEUE_JOB': body((root / 'indra/newview/lluploadqueue.h').read_text(), '    struct Job\n') + ';',
    }
    for token, marker in {
        'PERMISSIONS': 'void set_default_permissions(',
        'SCRIPT_COMPAT': 'void create_script_cb(',
        'CARD_CALLBACK': 'static LLAdmission create_inventory_callingcard_callback(',
        'TRY_CARD': 'LLAdmission try_create_inventory_callingcard(',
        'CARD': 'void create_inventory_callingcard(',
        'TRY_REMOVE': 'LLAdmission try_remove_inventory_items(',
        'REMOVE': 'void remove_inventory_items(\n',
        'RLV_LINK': 'void link_inventory_items(',
        'RLV_REMOVE': 'void remove_inventory_items(const LLInventoryModel::item_array_t&',
        'FOLDER': 'void remove_folder_contents(',
        'REGENERATE': 'bool LLViewerInventoryItem::regenerateLink(',
        'NEW_ITEM': 'static LLAdmission create_new_item(',
        'MENU_BRIDGE': 'void menu_create_inventory_item(LLInventoryPanel* panel, LLFolderBridge',
        'MENU': 'void menu_create_inventory_item(LLInventoryPanel* panel, LLUUID',
    }.items():
        mapping[token] = selected_function(source, marker)
    declarations = []
    for marker in ('LLAdmission try_create_inventory_callingcard(', 'LLAdmission try_remove_inventory_items(', 'void remove_inventory_items(\n',
                   'void menu_create_inventory_item(LLInventoryPanel* root,',
                   'void menu_create_inventory_item(LLInventoryPanel* panel, LLUUID'):
        begin = hdr.index(marker)
        declarations.append(hdr[begin:hdr.index(';', begin) + 1])
    mapping['DECLARATIONS'] = '\n'.join(declarations)
    unit = (root / 'scripts/check/inventory_action_admission_fixture.cpp.in').read_text()
    for token, value in mapping.items():
        unit = unit.replace('@' + token + '@', value)
    return unit


def run(ctx, result):
    public = (Path(ctx.root) / 'indra/newview/llviewerinventory.h').read_text()
    for name in ('create_inventory_item', 'copy_inventory_item', 'link_inventory_object',
                 'remove_inventory_item', 'try_create_inventory_callingcard', 'try_remove_inventory_items'):
        if 'LLAdmission ' + name + '(' not in public:
            result.fail('actual typed public declaration missing: ' + name)
    if 'virtual LLAdmission updateServer(bool is_new) const;' not in public:
        result.fail('actual draft updateServer admission boundary is missing')
    try:
        unit = fixture(ctx.root)
    except (ValueError, FileNotFoundError) as error:
        result.fail('inventory helper source/API seam missing: ' + str(error))
        return
    boost = Path(ctx.options.get('boost_include') or package_include(ctx, 'boost/function.hpp') or '/usr/include')
    execute(ctx, result, unit, 'inventory-actions', include=('-I' + str(boost),))
    result.summary = ('actual helper/menu/controller bodies + real Boost callback: root preflight, '
                      'Busy/OOM cursor and graph retention, real synchronous callbacks, no prefix replay, '
                      'accepted-only model/UI changes and existing-ID Lua upload; inert service boundaries')
