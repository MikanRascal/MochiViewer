"""Actual bounded giver resolution source, no offer/server writes executed."""
from pathlib import Path
from checks._admission_fixture import body, execute, header
NAME = 'accept-destination-admission'
STAGE = 'source'
DESCRIPTION = 'Bounded gift folder create prefixes and exactly-once destination fallback'
GUARDS = 'Accepted unknown creates expire/replay, refusal loses an offer continuation, source cache grows without bounds.'


def fixture(root):
    source = (root / 'indra/newview/slacceptdestination.cpp').read_text()
    begin = source.index('    // How often a pending resolution')
    end = source.index('    // The folder accepted items would go', begin)
    template = (root / 'scripts/check/accept_destination_admission_fixture.cpp.in').read_text()
    return template.replace('@ADMISSION@', header(root / 'indra/llcommon/lladmission.h')).replace('@RESOLVER@', source[begin:end]).replace('@MOVESOURCE@', body(source, '    void moveAcceptedAgentOffer('))


def run(ctx, result):
    root = Path(ctx.root)
    execute(ctx, result, fixture(root), 'accept-destination', ['-Wno-unused-function'])
    result.summary = 'actual resolver/cache: Busy/OOM paced three attempts, other refusal immediate existing-parent fallback once, 64-entry/64KiB charge bounds +64 filing waits/RAII/OOM stop, unknown/null/missing-model prefixes survive timeout without duplicate create, confirmed folder reuse; name/model/category boundary doubles'
