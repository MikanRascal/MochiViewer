"""Production prepareRequest/options/cache with fake curl setopt; never opens a socket."""
import os
import subprocess
import tempfile
from checks._packages import include_flags, package_include

NAME = 'http-connect-timeout'
STAGE = 'source'
DESCRIPTION = 'Separate HTTP connect/total deadlines and checked keepalive options on every prepared easy handle'
GUARDS = 'Transfer budgets overriding connect deadline, silent option failure, pooled handle losing keepalive, false no-send evidence.'


def _body(source, marker):
    start = source.index(marker)
    opening = source.index('{', start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


def run(ctx, result):
    def read(path):
        with open(ctx.path(path), encoding='utf-8') as file:
            return file.read()
    baseline = ctx.options.get('http_connect_baseline') == '1'
    op = read('indra/llcorehttp/_httpoprequest.cpp')
    transport = read('indra/llcorehttp/_httplibcurl.cpp')
    source = '#define CONNECT_BASELINE ' + str(int(baseline)) + '\n' + read('scripts/check/http_connect_fixture.cpp.in')
    helper = _body(op, 'template <typename ARG>\nvoid check_curl_easy_setopt')
    source = source.replace('@SETOPT_HELPER@', helper)
    source = source.replace('@ERRORS@', _body(read('indra/llcorehttp/httpcommon.h'), 'enum HttpError') + ';')
    cap = 'constexpr size_t HTTP_REPLY_BODY_MAX_BYTES = size_t(256) * 1024 * 1024;\n'
    cap += _body(op, 'size_t reply_body_cap(')
    source = source.replace('@CAP@', cap)
    cache = '\n'.join(_body(transport, marker) for marker in (
        'HttpLibcurl::HandleCache::HandleCache()', 'HttpLibcurl::HandleCache::~HandleCache()',
        'CURL * HttpLibcurl::HandleCache::getHandle()', 'void HttpLibcurl::HandleCache::freeHandle('))
    pre_request = ''
    if 'void HttpOpRequest::configurePreRequest(' in op:
        pre_request = _body(op, 'void HttpOpRequest::configurePreRequest(')
        pre_request += '\n' + _body(op, 'int HttpOpRequest::preRequestCallback(')
    source = source.replace('@PRE_REQUEST@', pre_request)
    source = source.replace('@CACHE@', cache).replace('@PREPARE@', _body(op, 'HttpStatus HttpOpRequest::prepareRequest('))
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='net-1730-connect-', dir=scratch) as tmp:
        path = os.path.join(tmp, 'connect.cpp')
        with open(path, 'w', encoding='utf-8') as file:
            file.write(source)
        with open(os.path.join(tmp, 'lldefs.h'), 'w', encoding='utf-8') as file:
            file.write('// Platform declarations unused by options implementation.\n')
        exe = os.path.join(tmp, 'connect')
        try:
            env = dict(os.environ, TMPDIR=tmp)
            built = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0',
                                    '-Wall', '-Wextra', '-Werror', '-Wno-reorder', '-I' + tmp,
                                    '-I' + ctx.path('indra/llcorehttp'), *include_flags(ctx, 'curl/curl.h'), path, '-o', exe],
                                   capture_output=True, text=True, timeout=60, env=env)
            if built.returncode:
                result.fail(built.stdout + built.stderr)
                return
            tested = subprocess.run(['nice', '-n', '19', exe], capture_output=True, text=True, timeout=30, env=env)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + 'exit=' + str(tested.returncode))
                return
        except subprocess.TimeoutExpired:
            result.fail('bounded prepareRequest CPU fixture timed out')
            return
    result.summary = ('BASELINE characterization only: coupled deadlines/no TCP keepalive/ignored setopt errors reproduced'
                      if baseline else 'actual prepare/options/cache: methods, long totals, reuse/reset, strict setopt errors and sticky uncertainty PASS; service delivery separately owed')
