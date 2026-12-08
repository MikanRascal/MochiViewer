"""Actual environment settings upload producers; inert inventory/transport boundaries."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = 'environment-settings-admission'
STAGE = 'source'
DESCRIPTION = 'Actual settings producers: graph charge, typed metadata/upload refusal and confirmed create prefix'
GUARDS = 'Dirty source is lost, accepted metadata/create prefix replays, or callback-held settings graph escapes charging.'


def fixture(root):
    root = Path(root)
    source = (root / 'indra/newview/llsettingsvo.cpp').read_text()
    declaration = (root / 'indra/newview/llsettingsvo.h').read_text()
    template = (root / 'scripts/check/environment_settings_admission_fixture.cpp.in').read_text()
    methods = '\n\n'.join(body(source, marker) for marker in (
        'void LLSettingsVOBase::createNewInventoryItem(LLSettingsType::type_e stype, const LLUUID& parent_id,',
        'void LLSettingsVOBase::createNewInventoryItem(LLSettingsType::type_e stype, const LLUUID &parent_id,',
        'void LLSettingsVOBase::createInventoryItem(const LLSettingsBase::ptr_t &settings, const LLUUID &parent_id,',
        'void LLSettingsVOBase::createInventoryItem(const LLSettingsBase::ptr_t &settings, U32 next_owner_perm,',
        'void LLSettingsVOBase::onInventoryItemCreated(',
        'LLAdmission LLSettingsVOBase::updateInventoryItem(const LLSettingsBase::ptr_t &settings, LLUUID inv_item_id,',
        'LLAdmission LLSettingsVOBase::updateInventoryItem(const LLSettingsBase::ptr_t &settings, LLUUID object_id,',
        'void LLSettingsVOBase::onAgentAssetUploadComplete(',
        'void LLSettingsVOBase::onTaskAssetUploadComplete('))
    inventory = (root / 'indra/newview/llviewerinventory.h').read_text()
    start = inventory.index('LLAdmission create_inventory_settings(')
    template = template.replace('@CREATEDECL@', inventory[start:inventory.index(';', start) + 1])
    return template.replace('@ADMISSION@', header(root / 'indra/llcommon/lladmission.h')).replace(
        '@SETTINGSCLASS@', body(declaration, 'class LLSettingsVOBase : public LLSettingsBase') + ';').replace(
        '@INVENTORYCALLBACK@', body(source, 'class LLSettingsInventoryCB : public LLInventoryCallback') + ';').replace(
        '@REFUSED@', body(source, 'void settings_save_refused(')).replace('@METHODS@', methods)


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), 'environment-settings', ['-Wno-unused-parameter', '-Wno-misleading-indentation'])
    result.summary = 'actual agent/task producers, retained-capacity charge, metadata Busy/OOM/accepted-prefix receipt, confirmed create then upload Busy/reask existing ID; inert HTTP/model/LLSD boundaries'
