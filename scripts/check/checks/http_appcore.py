"""Actual app HTTP startup bodies and viewer gate, with injected inert service failures."""
import os
import subprocess
import tempfile

from checks.http_policy_core import body
from checks._packages import include_flags, package_include

NAME = 'http-appcore'
STAGE = 'source'
DESCRIPTION = 'HTTP required-class/startup failure returns before thread/consumers, partial cleanup safe, class limits 4/6'
GUARDS = 'Wrong-policy fallbacks, unchecked startup failure, a worker on failed initialization, partial-start cleanup crashes.'


def run(ctx, result):
    def read(path):
        with open(ctx.path(path), encoding='utf-8') as file:
            return file.read()
    cpp = read('indra/newview/llappcorehttp.cpp')
    header = read('indra/newview/llappcorehttp.h')
    table_start = cpp.index('static const struct')
    table_end = cpp.index('\n};', table_start) + 3
    init_start = cpp.index('LLCore::HttpStatus LLAppCoreHttp::init()')
    init_end = cpp.index('\n\n\nvoid setting_changed()', init_start)
    viewer = read('indra/newview/llappviewer.cpp')
    gate = body(viewer, 'if (!mAppCoreHttp.init())')
    source = read('scripts/check/http_appcore_fixture.cpp.in')
    source = source.replace('@ERRORS@', body(read('indra/llcorehttp/httpcommon.h'), 'enum HttpError') + ';')
    source = source.replace('@POLICIES@', body(header, 'enum EAppPolicy') + ';')
    source = source.replace('@TABLE@', cpp[table_start:table_end]).replace('@INIT@', cpp[init_start:init_end])
    source = source.replace('@STOP@', body(cpp, 'void LLAppCoreHttp::requestStop()'))
    source = source.replace('@CLEANUP@', body(cpp, 'void LLAppCoreHttp::cleanup()')).replace('@VIEWERGATE@', gate)
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='net-1728-startup-', dir=scratch) as tmp:
        path = os.path.join(tmp, 'startup.cpp')
        with open(path, 'w', encoding='utf-8') as file:
            file.write(source)
        exe = os.path.join(tmp, 'startup')
        try:
            built = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0',
                                    '-Wall', '-Wextra', '-Werror', '-Wno-sign-compare', '-I' + ctx.path('indra/llcorehttp'), *include_flags(ctx, 'curl/curl.h'), path, '-o', exe],
                                   capture_output=True, text=True, timeout=60, env=dict(os.environ, TMPDIR=tmp))
            if built.returncode:
                result.fail(built.stdout + built.stderr)
                return
            tested = subprocess.run(['nice', '-n', '19', exe], capture_output=True, text=True, timeout=30)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + 'exit=' + str(tested.returncode))
                return
        except subprocess.TimeoutExpired:
            result.fail('bounded startup fixture timed out')
            return
    result.summary = 'production startup passes: class/service failure gate, reserve/connect rollback and retry, heap/log denial; service internals await #1737'
