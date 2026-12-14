"""Compile actual HTTP options and bounded ready queue with inert request payloads."""
import os
import subprocess
import tempfile

NAME = 'http-policy-queue'
STAGE = 'source'
DESCRIPTION = 'HTTP ready queue: exact priority, FIFO, bounded fairness/capacity, cancellation, allocation-free admission'
GUARDS = 'Caps held behind inventory; numeric priority reinterpretation; ready starvation, silent overflow, cancellation reordering.'


def run(ctx, result):
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='net-1728-queue-', dir=scratch) as tmp:
        # lldefs is unused by HttpOptions.cpp; avoid pulling viewer platform headers.
        with open(os.path.join(tmp, 'lldefs.h'), 'w', encoding='utf-8') as stub:
            stub.write('// Inert fixture platform dependency.\n')
        exe = os.path.join(tmp, 'queue')
        try:
            compiled = subprocess.run(
                ['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0',
                 '-Wall', '-Wextra', '-Werror', '-Wno-reorder', '-I' + tmp,
                 '-I' + ctx.path('indra/llcorehttp'), ctx.path('scripts/check/test_http_policy_queue.cpp'),
                 '-o', exe], capture_output=True, text=True, timeout=60,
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
    result.summary = 'production options/queue pass: 10k sustained fairness, shared 4096 cap, exact opt-in, wrap/cancel, allocator denial'
