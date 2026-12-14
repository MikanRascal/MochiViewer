"""Production pool setup/constructor: true policy IDs reach every HTTP adapter."""
import os
import re
import subprocess
import tempfile

from checks.http_policy_core import body

NAME = 'http-pool-policy'
STAGE = 'source'
DESCRIPTION = 'AIS and ExpCache pool policy propagates to real adapter construction; other pool API defaults preserved'
GUARDS = 'A pool policy label that leaves requests in the default class, or a changed policy for unrelated pools.'


def run(ctx, result):
    def read(path):
        with open(ctx.path(path), encoding='utf-8') as file:
            return file.read()
    cpp = read('indra/llmessage/llcoproceduremanager.cpp')
    header = re.sub(r'^#include[^\n]*', '', read('indra/llmessage/llcoproceduremanager.h'), flags=re.M)
    admission = re.sub(r'^#include[^\n]*', '', read('indra/llcommon/lladmission.h'), flags=re.M)
    defaults = cpp[cpp.index('static const std::map<std::string, U32> DefaultPoolSizes'):cpp.index('//=========================================================================\nclass LLCoprocedurePool')]
    methods = '\n'.join(body(cpp, marker) for marker in (
        'LLCoprocedureManager::LLCoprocedureManager(', 'LLCoprocedureManager::~LLCoprocedureManager(',
        'LLCoprocedureManager::PoolDescriptor* LLCoprocedureManager::findPoolDescriptor(',
        'LLAdmission::Code LLCoprocedureManager::startPool(',
        'void LLCoprocedureManager::initializePool(', 'void LLCoprocedureManager::setPropertyMethods(',
        'LLCoprocedurePool::LLCoprocedurePool(', 'LLCoprocedurePool::~LLCoprocedurePool(',
        'void LLCoprocedurePool::close(', 'void LLCoprocedureManager::close()',
        'void LLCoprocedurePool::coprocedureInvokerCoro('))
    experience = read('indra/llmessage/llexperiencecache.cpp')
    expstart = experience.index('LLCoprocedureManager::instance().initializePool("ExpCache"')
    expexpr = experience[expstart:experience.index(';', expstart) + 1]
    source = read('scripts/check/http_pool_policy_fixture.cpp.in')
    source = source.replace('@ADMISSION@', admission).replace('@HEADER@', header.replace('private:', 'public:')).replace('@POOLCLASS@', body(cpp, 'class LLCoprocedurePool:').replace('private:', 'public:') + ';')
    source = source.replace('@DEFAULTS@', defaults).replace('@METHODS@', methods).replace('@EXPCACHE@', expexpr)
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='net-1728-pool-', dir=scratch) as tmp:
        path = os.path.join(tmp, 'pool.cpp')
        with open(path, 'w', encoding='utf-8') as file:
            file.write(source)
        exe = os.path.join(tmp, 'pool')
        try:
            built = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0',
                                    '-Wall', '-Wextra', '-Werror', path, '-o', exe],
                                   capture_output=True, text=True, timeout=60, env=dict(os.environ, TMPDIR=tmp))
            if built.returncode:
                result.fail(built.stdout + built.stderr)
                return
            tested = subprocess.run(['nice', '-n', '19', exe], capture_output=True, text=True, timeout=30)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + 'exit=' + str(tested.returncode))
                return
        except subprocess.TimeoutExpired:
            result.fail('bounded pool fixture timed out')
            return
    result.summary = 'actual policy/startup/worker bodies: AIS20/ExpCache5, 100 allocation positions, partial/map rollback, post-owner worker lifetime, 64-worker cap and three paced retries'
