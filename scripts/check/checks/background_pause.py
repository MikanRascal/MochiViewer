"""Background pause ("Pause rendering while not focused", BackgroundPauseRendering; #1516 workaround).

Compiles and runs scripts/check/test_background_pause.cpp (slbackgroundpause.h + llcleanassetlife.h):
the decision and its exceptions, the frame phases (the last frame renders, then none; the resume work
once), the housekeeping cadence, the pause-excluded clock under the asset release grace and the
texture age clock, and the paused retire drain (polled, once per pause, never the current slot).
The paused VRAM ladder (step-down only) is fixture 7 of the vram-ladder check.

Source guards: the wiring that makes those models the viewer's behaviour.
"""
import os
import subprocess
import tempfile

NAME = 'background-pause'
STAGE = 'source'
DESCRIPTION = 'Pause rendering while not focused: decision, phases, liveness-clock freeze, paused retire drain, wiring'
GUARDS = ('A paused viewer that still renders or spins a core; a pause that evicts the scene it froze (the asset '
          'grace or texture ages counting paused time) and reloads it on resume; freed memory that never goes '
          'back to the driver while no frame retires it; a ladder that restores, exhausts or hard-steps while '
          'paused; a limiter that stays live beside the pause.')

WIRING = {
    'indra/newview/llappviewer.cpp': (
        'void slBackgroundPauseUpdate()',
        'SLBackgroundPause::wanted(in)',
        'in.media = LLViewerMedia::instanceExists() && LLViewerMedia::getInstance()->isAnyTimeMediaPlaying()',
        'in.snapshot = LLSnapshotLivePreview::anyActive()',
        'in.popouts = LLFloaterPopout::hasWork()',
        'backgroundPausedFrame();',
        'display_update_teleport();',
        'LLVulkanContext::instance().backgroundPauseTick()',
        'SLBackgroundPause::state().takeResume()',
        'world.temporal_reset = true;',
        'LLVulkanContext::instance().backgroundPauseResume()',
        'SLBackgroundPause::kPausedLoopSecs',
        'in_background && bg_fps_limit <= 0 && !bg_paused',
    ),
    'indra/newview/llviewerdisplay.cpp': ('slBackgroundPauseUpdate();\n    ssRmlUiTick();',),
    'indra/newview/llcleanassetlife.h': ('return SLBackgroundPause::liveSeconds();',),
    'indra/newview/llviewertexture.cpp': ('sCurrentTime = gFrameTimeSeconds - (F32)SLBackgroundPause::pausedSeconds();',),
    'indra/newview/vkgfx/llvulkancontext.cpp': ('mImpl->mSwapchain.slotDone(dev, s)', 'mWorld->backgroundPauseTick(frames_done)'),
    'indra/newview/vkgfx/llcleanrenderervk.cpp': (
        'in.paused = mBudgetPaused;',
        'mPauseDrain.due(frames_done, frames_done && timelinesReached())',
        'SLBackgroundPause::RetireDrain::drains(i, cur)',
        'mPauseDrain.rearm();',
        'mBudget.fastRecover(now);',
    ),
    'indra/newview/vkgfx/llvrambudgetvk.cpp': ('if (mPaused) return false;', 'if (in.paused || mRung == 0'),
    'indra/newview/ssnewuisettingspanels.cpp': ('display("pauseAlert", bgPaused, "block");',),
    'indra/newview/skins/default/xui/en/floater_preferences_graphics_advanced.xml': (
        'control_name="BackgroundPauseRendering"', 'disabled_control="BackgroundPauseRendering"'),
    'scripts/ui/settings_layout.py': ("'BackgroundFPSLimit':('BackgroundPauseRendering',",),
}


def run(ctx, result):
    for path, needles in WIRING.items():
        source = open(ctx.path(path), encoding='utf-8').read()
        for needle in needles:
            if needle not in source:
                result.fail(path + ': background pause wiring missing: ' + needle)
    # The paused frame returns before the minimised path: its early return would skip the housekeeping.
    app = open(ctx.path('indra/newview/llappviewer.cpp'), encoding='utf-8').read()
    body = app[app.index('void displayVulkanUI()'):]
    if body.index('backgroundPausedFrame();') > body.index('gViewerWindow->getWindow()->getMinimized()'):
        result.fail('displayVulkanUI: the paused frame must come before the minimised early return')
    # The setting: persisted, off by default.
    settings = open(ctx.path('indra/newview/app_settings/settings.xml'), encoding='utf-8').read()
    at = settings.find('<key>BackgroundPauseRendering</key>')
    entry = settings[at:settings.find('</map>', at)] if at >= 0 else ''
    if '<key>Persist</key>\n      <integer>1</integer>' not in entry or '<key>Value</key>\n      <integer>0</integer>' not in entry:
        result.fail('settings.xml: BackgroundPauseRendering must be persisted and default off')
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='bgpause-', dir=scratch) as directory:
        executable = os.path.join(directory, 'bgpause')
        build = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0', '-Wall', '-Wextra', '-Werror',
                                '-I' + ctx.path('indra/newview'), '-I' + ctx.path('indra/llcommon'),
                                ctx.path('scripts/check/test_background_pause.cpp'), '-o', executable],
                               text=True, capture_output=True, env=dict(os.environ, TMPDIR=directory))
        if build.returncode:
            result.fail(build.stdout + build.stderr)
            return
        fixture = subprocess.run(['nice', '-n', '19', executable], text=True, capture_output=True)
        if fixture.returncode:
            result.fail(fixture.stdout + fixture.stderr)
            return
    result.summary = 'decision, phases, cadence, liveness-clock freeze and paused retire drain PASS; wiring in place'
