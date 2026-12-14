"""Actual container source controller: admission is not a take/delete receipt."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
from checks.experience_cache_admission import boost_include
NAME = "container-source-admission"
STAGE = "source"
DESCRIPTION = "container inventory holds bounded source/cursor and confirmed category; admission never deletes source"
GUARDS = "Refused container take loses payload, recreates accepted folder/item, fabricates completion, or deletes original object."


def fixture(root):
    root = Path(root)
    source = (root / 'indra/newview/llviewermessage.cpp').read_text()
    start = source.index('constexpr size_t MAX_CONTAINER_ROWS =')
    end = source.index('// method to format the time.', start)
    # Extract methods individually, preserving real try/catch bodies and branch order.
    markers = ('struct ContainerInventoryRow', 'struct ContainerInventorySource',
               'void containerCategoryCreated(', 'bool containerInventoryPrompt(',
               'void showContainerInventoryPrompt() try',
               'void continueContainerInventory(const LLUUID& generation) try',
               'void container_inventory_arrived(')
    methods = [body(source, markers[0]) + ';', body(source, markers[1]) + ';',
               'std::shared_ptr<ContainerInventorySource> containerInventorySource;',
               'void continueContainerInventory(const LLUUID&); void showContainerInventoryPrompt();']
    methods += [body(source, marker) for marker in markers[2:]]
    block = source[start:end]
    assert 'gMessageSystem' not in block and 'sendReliable(' not in block
    assert 'setSelection(' not in block and 'row.admitted = true;' in block
    constants = source[start:source.index('struct ContainerInventoryRow', start)]
    # Common inert UUID/LLSD/notification boundary, not the other fixture's tests.
    prefix = (root / 'scripts/check/experience_consumers_admission_fixture.cpp.in').read_text().split('@READ_HELPER@')[0]
    prefix = prefix.replace('void setNull(){value=0;}', 'void setNull(){value=0;} void generate(){static unsigned n=1000;value=++n;}')
    template = (root / 'scripts/check/container_source_admission_fixture.cpp.in').read_text()
    unit = prefix + template.replace('@CONSTANTS@', constants).replace('@METHODS@', '\n\n'.join(methods))
    unit = unit.replace('@ADMISSION@', header(root / 'indra/llcommon/lladmission.h'))
    unit = unit.replace('@PAYLOAD@', header(root / 'indra/llmessage/lladmissionutil.h'))
    return unit.replace('@NOTICE@', body(source, 'void experienceConsumerNotice('))


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), 'container-source', boost_include(ctx))
    result.summary = 'actual arrival/controller: bounded snapshot/16-row turn, all refusals, confirmed folder, stable item IDs, model OOM, cancel/late callback; no delete receipt inferred'
