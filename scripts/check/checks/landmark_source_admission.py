"""Actual landmark metadata/move receipt and source save guards; inert boundaries."""
from pathlib import Path
from checks._admission_fixture import body, execute, header
NAME = 'landmark-source-admission'
STAGE = 'source'
DESCRIPTION = 'Landmark source admission, metadata prefix retention and legacy move ordering'
GUARDS = 'Refused metadata publishes/clears drafts, accepted prefixes replay after local OOM, move accounting precedes dispatch.'


def fixture(root):
    actions = (root / 'indra/newview/lllandmarkactions.cpp').read_text()
    info = (root / 'indra/newview/llpanellandmarkinfo.cpp').read_text()
    declarations = (root / 'indra/newview/lllandmarkactions.h').read_text()
    unit = (root / 'scripts/check/landmark_source_admission_fixture.cpp.in').read_text()
    mapping = {
        'ADMISSION': header(root / 'indra/llcommon/lladmission.h'),
        'RECEIPT': body(declarations, '    struct EditReceipt') + ';',
        'FINISH': body(actions, '    void landmark_view_deferred(') + '\n' + body(actions, '    bool finish_landmark_move('),
        'SAVE': body(actions, 'bool LLLandmarkActions::saveLandmark('),
        'MOVE': body(info, 'void LLUpdateLandmarkParent::fire('),
    }
    for key, value in mapping.items():
        unit = unit.replace('@' + key + '@', value)
    return unit


def run(ctx, result):
    root = Path(ctx.root)
    execute(ctx, result, fixture(root), 'landmark-source', ['-Wno-unused-parameter'])
    # Canonical source guard: public callbacks are weak UI handles; the actual
    # receipt method above executes through dynamic refusal/async/OOM cases.
    for file, marker in [('llfloatercreatelandmark.cpp', 'void LLFloaterCreateLandmark::onSaveClicked('),
                         ('llpanelplaces.cpp', 'void LLPanelPlaces::onSaveButtonClicked(')]:
        saved = body((root / 'indra/newview' / file).read_text(), marker)
        if 'if (!LLLandmarkActions::saveLandmark(' not in saved or '[handle, revision]' not in saved:
            result.fail(file + ': checked receipt and weak revision completion required')
        if 'accountForUpdate' in saved or 'update_inventory_item(' in saved:
            result.fail(file + ': UI bypasses the checked shared receipt')
    result.summary = 'actual metadata/move methods: all refusal codes, async/sync callbacks, accepted-prefix model OOM, callback cap, uncertain UDP no replay, dispatch before accounting; source UI weak/revision guards, HTTP/model/UDP boundaries inert'
