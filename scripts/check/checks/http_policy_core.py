"""Execute production policy bodies/request setup against inert transport, not a viewer."""
import os
import subprocess
import tempfile

NAME = 'http-policy-core'
STAGE = 'source'
DESCRIPTION = 'HTTP policy: request priority, no-send rejection, class isolation, retry/ready fairness, guarded class allocation'
GUARDS = 'A rejected write becoming sendable, class misrouting, normal starvation through retries, lost allocation ownership.'


def body(source, marker):
    start = source.index(marker)
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


def run(ctx, result):
    def read(path):
        with open(ctx.path(path), encoding='utf-8') as file:
            return file.read()
    policy = read('indra/llcorehttp/_httppolicy.cpp')
    methods = '\n'.join(body(policy, marker) for marker in (
        'HttpPolicy::HttpPolicy(', 'HttpPolicy::~HttpPolicy(',
        'HttpRequest::policy_t HttpPolicy::createPolicyClass(', 'void HttpPolicy::shutdown(',
        'void HttpPolicy::addOp(', 'HttpService::ELoopSpeed HttpPolicy::processReadyQueue(',
        'bool HttpPolicy::cancel('))
    source = read('scripts/check/http_policy_core_fixture.cpp.in')
    source = source.replace('@ERRORS@', body(read('indra/llcorehttp/httpcommon.h'), 'enum HttpError') + ';')
    source = source.replace('@CLASS@', body(policy, 'struct HttpPolicy::ClassState') + ';')
    source = source.replace('@METHODS@', methods)
    source = source.replace('@SETUP@', body(read('indra/llcorehttp/_httpoprequest.cpp'), 'void HttpOpRequest::setupCommon('))
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='net-1728-core-', dir=scratch) as tmp:
        path = os.path.join(tmp, 'core.cpp')
        with open(path, 'w', encoding='utf-8') as file:
            file.write(source)
        with open(os.path.join(tmp, 'lldefs.h'), 'w', encoding='utf-8') as file:
            file.write('// No platform definitions used by HttpOptions.cpp.\n')
        exe = os.path.join(tmp, 'core')
        try:
            compiled = subprocess.run(
                ['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0',
                 '-Wall', '-Wextra', '-Werror', '-Wno-reorder', '-Wno-sign-compare', '-I' + tmp,
                 '-I' + ctx.path('indra/llcorehttp'), '-I' + ctx.path('indra/llcommon'),
                 path, '-o', exe], capture_output=True, text=True, timeout=60,
                env=dict(os.environ, TMPDIR=tmp))
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            tested = subprocess.run(['nice', '-n', '19', exe], capture_output=True, text=True, timeout=30)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + 'exit=' + str(tested.returncode))
                return
        except subprocess.TimeoutExpired:
            result.fail('bounded CPU fixture timed out')
            return
    result.summary = 'production bodies pass; terminal service fault behavior is a qualified #1737 contract stub'
