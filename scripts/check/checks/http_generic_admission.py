"""Compile the exact three generic entries, retained source context and region facades."""
from pathlib import Path
from checks._admission_fixture import body, execute, header

NAME = 'http-generic-admission'
STAGE = 'source'
DESCRIPTION = 'generic HTTP: nonfatal source admission, declared capture bytes, owned outcomes and honest region bools'
GUARDS = 'Fatal coroutine launch; unbounded generic closures; post-send source loss/replay and false facade admission.'


def run(ctx, result):
    root = Path(ctx.root)
    source = (root / 'indra/llmessage/llcorehttputil.cpp').read_text()
    public = (root / 'indra/llmessage/llcorehttputil.h').read_text()
    region = (root / 'indra/newview/llviewerregion.cpp').read_text()
    region_header = (root / 'indra/newview/llviewerregion.h').read_text()
    start = source.index('// BEGIN GENERIC HTTP SOURCE')
    end = source.index('// END GENERIC HTTP SOURCE', start)
    generic = source[start:end]
    if 'LLCoros::instance().launch(' in generic or 'trivialGetCoro' in source:
        result.fail('generic source must replace the old fatal launch/trivial path')
        return
    common = (root / 'indra/llcorehttp/httpcommon.h').read_text()
    api_start = public.index('    static constexpr size_t GENERIC_CALLBACK_BYTES')
    api_end = public.index('\nprivate:', api_start)
    private_start = public.index('    struct GenericCallback;', api_end)
    private_end = public.index('\n', public.index('static void genericCallbackCoro(', private_start))
    region_start = region_header.index('    bool requestPostCapability(')
    region_end = region_header.index('\n\n', region_start)
    snippets = {
        'ADMISSION': header(root / 'indra/llcommon/lladmission.h'),
        'ERRORS': body(common, 'enum HttpError') + ';',
        'STATUS': body(common, 'struct HttpStatus') + ';',
        'LANE': source[source.index('class HttpCompletionLane;'):source.index('// END HTTP COMPLETION LANE')],
        'API': public[api_start:api_end],
        'GENERIC_PRIVATE': public[private_start:private_end],
        'GENERIC_SOURCE': generic,
        'REGION_API': region_header[region_start:region_end],
        'REGION_METHODS': '\n'.join(body(region, 'bool LLViewerRegion::request' + method + 'Capability(')
                                     for method in ('Post', 'Get', 'Del')),
    }
    unit = (root / 'scripts/check/http_generic_admission_fixture.cpp.in').read_text()
    for marker, snippet in snippets.items():
        token = '@' + marker + '@'
        if unit.count(token) != 1:
            result.fail('missing production marker ' + marker)
            return
        unit = unit.replace(token, snippet)
    execute(ctx, result, unit, 'generic-http', include=('-pthread',))
    if result.passed:
        result.summary = 'actual generic/facade bodies PASS: prefix OOM, count/retained graph caps, native drain, one-shot callback, policy identity and shutdown; structured launch/native/LLSD doubles explicit'
