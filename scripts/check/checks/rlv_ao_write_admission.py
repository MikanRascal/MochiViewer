"""Selected production RLV/AO/attachment write controllers, with inert inventory."""
from pathlib import Path
from checks._admission_fixture import body, execute, header
from checks._packages import include_flags, package_include

NAME = "rlv-ao-write-admission"
STAGE = "source"
DESCRIPTION = "actual RLV/AO/attach sources: refused draft/cursor ownership, callback results and accepted-prefix fencing"
GUARDS = "Local admission refusal mutates live names/options, strands coalesced callbacks, loses AO pending links or replays accepted work."


def fixture(root):
    root = Path(root)
    mapping = {"ADMISSION": header(root / "indra/llcommon/lladmission.h")}
    mapping['BOOST_CALLBACK'] = body((root / 'indra/newview/llviewerinventory.h').read_text(),
                                     'class LLBoostFuncInventoryCallback:') + ';'
    for filename, methods in {
        'rlvinventory.cpp': {
            'RENAME': 'void RlvRenameOnWearObserver::doneIdle(',
            'RLVROOT': 'bool RlvGiveToRLVOffer::createDestinationFolder(',
            'RLVCREATE': 'void RlvGiveToRLVOffer::onCategoryCreateCallback(',
            'RLVMOVE': 'void RlvRenameOnWearObserver::onCategoryCreate(',
            'RLVFINAL': 'void RlvGiveToRLVOffer::moveAndRename(',
        },
        'slaosets.cpp': {
            'ROOT': 'void SLAOSets::ensureRootFolder(', 'SET': 'void SLAOSets::createSet(',
            'QUEUE': 'void SLAOSets::queueLinks(', 'FLUSH': 'void SLAOSets::flushPendingLinks(',
            'REMOVE': 'void SLAOSets::removeAnimation(', 'COPIES': 'void SLAOSets::ensureCopiesFolder(',
            'ADD': 'void SLAOSets::addAnimations(',
            'CLEANUP': 'void SLAOSets::cleanupSingleton(', 'RENAMESET': 'void SLAOSets::renameSet(',
        },
        'llviewerattachmenu.cpp': {'ATTACH': 'void LLViewerAttachMenu::attachObjects('},
    }.items():
        source = (root / 'indra/newview' / filename).read_text()
        if filename == 'slaosets.cpp':
            mapping['AO_LIMITS'] = source[source.index('    constexpr size_t MAX_AO_WAITERS'):source.index('\n', source.index('    constexpr size_t MAX_SET_NAME'))]
        for name, marker in methods.items():
            mapping[name] = body(source, marker)
    unit = (root / 'scripts/check/rlv_ao_write_admission_fixture.cpp.in').read_text()
    for name, value in mapping.items():
        unit = unit.replace('@' + name + '@', value)
    return unit


def run(ctx, result):
    try:
        unit = fixture(ctx.root)
    except (ValueError, FileNotFoundError) as error:
        result.fail('selected source controller missing: ' + str(error))
        return
    boost = Path(ctx.options.get('boost_include') or package_include(ctx, 'boost/function.hpp') or '/usr/include')
    execute(ctx, result, unit, 'rlv-ao-write', include=('-Wno-unused-parameter', '-Wno-sign-compare',
                                                   '-I' + str(boost)))
    result.summary = ('actual 15 source bodies: rename drafts, RLV path rollback/deleting callbacks, '
                      'AO root/copies/link gates and attachment prefix; real Boost bind, inert inventory; '
                      'refusal never callbacks; model proof retires accepted links')
