"""Parcel music across region and parcel crossings (#1761 / #1655).

Adjacent regions (Bodega Bay) share one music stream. Crossing used to fade it out and back in, ask
again in ask mode, or stop it outright in "do not autoplay" mode (the default) when the stream was
started from the status bar's media button, which does not set the nearby-media panel's
"auto start": optionallyStartMusic stopped whenever the parcel switched, same URL or not.

Compiles and runs scripts/check/test_parcel_music.cpp (slparcelmusic.h): the keep rule (the parcel's
trimmed music URL is the live stream's target; a stopped or fading-out stream is never kept), the
handoff grace for a stop just after a region change, and the deferred stop that fires only if
nothing decided since.

Source guards: the keep runs first in optionallyStartMusic (before every autoplay mode branch) and
cancels a pending stop; the stops in processParcelProperties go through the grace; any start or stop
in LLViewerAudio cancels a deferred stop; the "kept" log line carries no URL.
"""
import os
import re
import subprocess
import tempfile

NAME = 'parcel-music'
STAGE = 'source'
DESCRIPTION = 'parcel music: same-URL crossings keep the stream, handoff stops wait a grace, deferred stops cancel'
GUARDS = ('Parcel music that fades out and back in, asks again, or stops when crossing into a region or parcel '
          'with the same stream; a stream that stops for good during a region handoff.')

PARCELMGR = 'indra/newview/llviewerparcelmgr.cpp'
AUDIO = 'indra/newview/llvieweraudio.cpp'


def _read(ctx, rel):
    with open(ctx.path(rel), encoding='utf-8', errors='replace') as f:
        return f.read()


def _code(text):
    # comments out, so a mention in a comment never satisfies or breaks a rule
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


def _function_body(code, signature):
    at = code.find(signature)
    if at < 0:
        return None
    open_at = code.find('{', at)
    depth = 0
    for i in range(open_at, len(code)):
        if code[i] == '{':
            depth += 1
        elif code[i] == '}':
            depth -= 1
            if depth == 0:
                return code[open_at:i + 1]
    return None


def _wiring(ctx, result):
    mgr = _code(_read(ctx, PARCELMGR))
    start = _function_body(mgr, 'void LLViewerParcelMgr::optionallyStartMusic(')
    if start is None:
        result.fail(PARCELMGR + ': optionallyStartMusic not found')
    else:
        keep = start.find('SLParcelMusic::keepStream(')
        ask = start.find('autoplay_mode == 2')
        if keep < 0 or ask < 0 or keep > ask:
            result.fail(PARCELMGR + ': optionallyStartMusic must check SLParcelMusic::keepStream before the autoplay mode branches')
        for needle in ('viewer_audio->cancelDeferredStop();',
                       'LL_INFOS("ParcelMgr") << "kept parcel music across crossing" << LL_ENDL;'):
            if needle not in start:
                result.fail(PARCELMGR + ': optionallyStartMusic missing: ' + needle)
    props = _function_body(mgr, 'void LLViewerParcelMgr::processParcelProperties(')
    if props is None:
        result.fail(PARCELMGR + ': processParcelProperties not found')
    else:
        for needle in ('stop_parcel_music("invalid audio stream URL", true);',
                       'stop_parcel_music("parcel stream URL is empty", true);',
                       'stop_parcel_music("public land", false);',
                       'const bool switched_parcel = !agent_parcel_update || crossed;'):
            if needle not in props:
                result.fail(PARCELMGR + ': processParcelProperties missing: ' + needle)
        if 'startInternetStreamWithAutoFade' in props or 'stopInternetStreamWithAutoFade' in props:
            result.fail(PARCELMGR + ': processParcelProperties stops the stream directly; go through stop_parcel_music (the handoff grace)')
    helper = _function_body(mgr, 'void stop_parcel_music(')
    if helper is None or 'SLParcelMusic::deferStop(' not in helper or 'stopInternetStreamAfter(' not in helper:
        result.fail(PARCELMGR + ': stop_parcel_music must defer through SLParcelMusic::deferStop / stopInternetStreamAfter')

    audio = _code(_read(ctx, AUDIO))
    fade = _function_body(audio, 'void LLViewerAudio::startInternetStreamWithAutoFade(')
    if fade is None or 'cancelDeferredStop();' not in fade \
            or fade.find('cancelDeferredStop();') > fade.find('if (mNextStreamURI == streamURI)'):
        result.fail(AUDIO + ': startInternetStreamWithAutoFade must cancel a deferred stop before its same-URL return')
    stop = _function_body(audio, 'void LLViewerAudio::stopInternetStreamWithAutoFade(')
    if stop is None or 'cancelDeferredStop();' not in stop:
        result.fail(AUDIO + ': stopInternetStreamWithAutoFade must cancel a deferred stop')
    after = _function_body(audio, 'void LLViewerAudio::stopInternetStreamAfter(')
    if after is None or 'SLParcelMusic::deferredStopFires(' not in after or 'mDeferredStopGeneration' not in after \
            or 'instanceExists()' not in after:
        result.fail(AUDIO + ': stopInternetStreamAfter must check the generation, instanceExists and deferredStopFires')


def run(ctx, result):
    _wiring(ctx, result)
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='parcelmusic-', dir=scratch) as directory:
        executable = os.path.join(directory, 'parcelmusic')
        build = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0', '-Wall', '-Wextra', '-Werror',
                                '-I' + ctx.path('indra/newview'),
                                ctx.path('scripts/check/test_parcel_music.cpp'), '-o', executable],
                               text=True, capture_output=True, env=dict(os.environ, TMPDIR=directory))
        if build.returncode:
            result.fail(build.stdout + build.stderr)
            return
        fixture = subprocess.run(['nice', '-n', '19', executable], text=True, capture_output=True)
        if fixture.returncode:
            result.fail(fixture.stdout + fixture.stderr)
            return
    result.summary = 'keep rule, handoff grace and deferred stop PASS; wiring in place'
