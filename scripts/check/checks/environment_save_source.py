"""Actual environment source/receipt methods and fixed/daycycle save branches."""
from pathlib import Path
from checks._admission_fixture import body, execute
from checks.environment_settings_admission import fixture as settings_fixture
NAME = 'environment-save-source'
STAGE = 'source'
DESCRIPTION = 'Actual environment UI save ownership: dirty/refusal, confirmed ID, weak callback and no prefix replay'
GUARDS = 'Refused saves clear drafts, callbacks dereference dead UI, or accepted create/metadata prefixes are reissued.'


def run(ctx, result):
    root = Path(ctx.root)
    source = (root / 'indra/newview/llfloatereditenvironmentbase.cpp').read_text()
    methods = '\n\n'.join(body(source, marker) for marker in (
        'void LLFloaterEditEnvironmentBase::onSaveAsCommit(',
        'bool LLFloaterEditEnvironmentBase::prepareInventorySave(',
        'void LLFloaterEditEnvironmentBase::onInventoryCreateConfirmed(',
        'void LLFloaterEditEnvironmentBase::doApplyCreateNewInventory(',
        'void LLFloaterEditEnvironmentBase::doApplyUpdateInventory(',
        'void LLFloaterEditEnvironmentBase::onInventoryCreated(LLUUID asset_id, LLUUID inventory_id, LLSD results)',
        'void LLFloaterEditEnvironmentBase::onInventoryCreated(LLUUID asset_id, LLUUID inventory_id)\n',
        'void LLFloaterEditEnvironmentBase::onInventoryUpdated('))
    derived = []
    for cls, file in (('LLFloaterFixedEnvironment', 'llfloaterfixedenvironment.cpp'), ('LLFloaterEditExtDayCycle', 'llfloatereditextdaycycle.cpp')):
        text = (root / 'indra/newview' / file).read_text()
        for signature in ('onInventoryCreated(LLUUID asset_id, LLUUID inventory_id, LLSD results)', 'onInventoryCreated(LLUUID asset_id, LLUUID inventory_id)', 'onInventoryUpdated(LLUUID asset_id, LLUUID inventory_id, LLSD results)'):
            derived.append(body(text, 'void ' + cls + '::' + signature))
    branches = []
    save_as = []
    for path in ('llfloaterfixedenvironment.cpp', 'llfloatereditextdaycycle.cpp'):
        text = (root / 'indra/newview' / path).read_text()
        branches.append(body(text, 'if (ctrl_action == ACTION_SAVE)'))
        save_as.append(body(text, 'if (ctrl_action == ACTION_SAVEAS)'))
    template = (root / 'scripts/check/environment_save_source_fixture.cpp.in').read_text()
    common = settings_fixture(root).split('// STANDALONE SETTINGS TESTS')[0]
    inventory = (root / 'indra/newview/llviewerinventory.h').read_text()
    start = inventory.index('LLAdmission copy_inventory_item(')
    template = template.replace('@COPYDECL@', inventory[start:inventory.index(';', start) + 1])
    template = template.replace('@COPIEDCALLBACK@', body(source, 'class LLFixedSettingCopiedCallback : public LLInventoryCallback') + ';')
    template = template.replace('@DERIVEDRECEIPTS@', '\n\n'.join(derived))
    template = template.replace('@HOST@', common).replace('@UIMETHODS@', methods)
    template = template.replace('@FIXEDSAVE@', branches[0]).replace('@DAYSAVE@', branches[1])
    template = template.replace('@FIXEDSAVEAS@', save_as[0]).replace('@DAYSAVEAS@', save_as[1])
    execute(ctx, result, template, 'environment-save', ['-Wno-unused-parameter', '-Wno-misleading-indentation'])
    result.summary = 'actual base/derived save branches: Busy/Closed/OOM preserve dirty/draft, creation ID adoption without reload, reask existing item, accepted-prefix no replay, weak/dead UI callback; renderer and HTTP boundaries inert'
