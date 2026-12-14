"""Memory hold-backs: one registry, Settings notes / banner / Performance list, wired owners."""
import os
import subprocess
import tempfile

NAME = 'holdbacks'
STAGE = 'source'
DESCRIPTION = 'Memory hold-back registry (add/remove, minimum display, empty no-op) and its Settings surfaces'
GUARDS = 'Invisible memory hold-backs, flickering notes, empty banners and owners that publish every frame.'

# Owners publish through the registry; each must keep calling it (one line each is enough).
OWNERS = {
    'indra/newview/vkgfx/llcleanrenderervk.cpp': ('publishHoldBacks();', 'holdBack("vram.probes"', 'holdBack("rt.fallback"',
                                                  'LLHoldBacks::clear(held.first)'),
    'indra/newview/vkgfx/llcleangivk.cpp': ('holdBack("gi"',),
    'indra/newview/vkgfx/llcleanvisqueuevk.cpp': ('visQueueHold(r, true)', 'visQueueHold(r, false)'),
    'indra/llcommon/llmemorygovernor.cpp': ('LLHoldBacks::set(e)', 'LLHoldBacks::clear("ram.governor")'),
    'indra/newview/ssnewuiprefs.cpp': ('ssholds::apply(', 'ssholds::banner('),
    'indra/newview/ssnewuisettingspanels.cpp': ('ssholds::perfView(',),
}


def run(ctx, result):
    for path, needles in OWNERS.items():
        source = open(ctx.path(path)).read()
        for needle in needles:
            if needle not in source:
                result.fail(path + ': hold-back wiring missing: ' + needle)
    # The registry is fed on transitions: the renderer's helper must keep its "same state" early return.
    renderer = open(ctx.path('indra/newview/vkgfx/llcleanrenderervk.cpp')).read()
    helper = renderer[renderer.index('void LLCleanRendererVK::holdBack('):renderer.index('void LLCleanRendererVK::publishHoldBacks()')]
    if 'known->second == key) return;' not in helper:
        result.fail('holdBack must not re-publish an unchanged hold-back')
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='holdbacks-', dir=scratch) as directory:
        executable = os.path.join(directory, 'holdbacks')
        build = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0', '-Wall', '-Wextra', '-Werror',
                                '-I' + ctx.path('indra/newview'), '-I' + ctx.path('indra/llcommon'),
                                ctx.path('scripts/check/test_holdbacks.cpp'), '-o', executable],
                               text=True, capture_output=True, env=dict(os.environ, TMPDIR=directory))
        if build.returncode:
            result.fail(build.stdout + build.stderr)
            return
        fixture = subprocess.run(['nice', '-n', '19', executable], text=True, capture_output=True)
        if fixture.returncode:
            result.fail(fixture.stdout + fixture.stderr)
            return
    result.summary = fixture.stdout.strip()
