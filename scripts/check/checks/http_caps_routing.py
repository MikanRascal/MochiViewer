"""Execute production seed/chat adapter construction and request options without transport."""
import os
import subprocess
import tempfile

from checks.http_policy_core import body

NAME = 'http-caps-routing'
STAGE = 'source'
DESCRIPTION = 'Actual seed child/agent/fallback and chat setup options: AP_CAPS, exact priority and zero replay'
GUARDS = 'A class label that is not propagated into the request, missing options on a bounded re-ask, changed seed behavior.'


def run(ctx, result):
    def read(path):
        with open(ctx.path(path), encoding='utf-8') as file:
            return file.read()
    seed = read('indra/newview/llviewerregion.cpp')
    chat = read('indra/newview/llimview.cpp')
    source = read('scripts/check/http_caps_routing_fixture.cpp.in')
    source = source.replace('@POLICIES@', body(read('indra/newview/llappcorehttp.h'), 'enum EAppPolicy') + ';')
    source = source.replace('@CHATHELPER@', body(chat, 'LLSD post_chat_session('))
    function = body(seed, 'void LLViewerRegionImpl::requestBaseCapabilitiesCoro(')
    setup_start = function.index('const auto policy = LLAppViewer::instance()->getAppCoreHttp().getPolicy(')
    setup_end = function.index('region->mImpl->mSeedAdapter = adapter;', setup_start)
    setup = function[setup_start:setup_end]
    post_start = function.index('result = adapter->postAndSuspend(')
    post = function[post_start:function.index(';', post_start) + 1]
    source = source.replace('@SEEDSETUP@', setup).replace('@SEEDPOST@', post)
    for prefix, marker in (('CONFERENCE', 'void startConferenceCoro(std::string url,\n'),
                           ('VOICE', 'void startP2PVoiceCoro(std::string url, LLUUID sessionID,'),
                           ('INVITE', 'void chatterBoxInvitationCoro(std::string url, LLUUID sessionId, LLIMMgr::EInvitationType invitationType, const LLSD& voiceChannelInfo)\n{')):
        function = body(chat, marker)
        setup_start = function.index('{') + 1
        setup_end = function.index('new LLCore::HttpRequest);', setup_start) + len('new LLCore::HttpRequest);')
        source = source.replace('@' + prefix + 'SETUP@', function[setup_start:setup_end])
        # Keep each caller's actual method assignment and helper invocation;
        # a constant invitation payload would mask a replay of a start request.
        method_start = function.index('postData["method"]')
        method = function[method_start:function.index(';', method_start) + 1]
        method = method.replace('postData["method"]', 'postData.method', 1)
        post_start = function.index('LLSD result = post_chat_session(httpAdapter, httpRequest, url, postData);')
        expression = function[post_start:function.index(';', post_start) + 1]
        prelude = 'std::string url = "chat-fixture"; LLSD postData; ' + method + '\n'
        if prefix == 'INVITE':
            prelude += 'LLCoreHttpUtil::HttpCoroutineAdapter::answer404 = true;\n'
        source = source.replace('@CHATPOST@', prelude + expression, 1)
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='net-1728-routing-', dir=scratch) as tmp:
        path = os.path.join(tmp, 'routing.cpp')
        with open(path, 'w', encoding='utf-8') as file:
            file.write(source)
        with open(os.path.join(tmp, 'lldefs.h'), 'w', encoding='utf-8') as file:
            file.write('// Inert unused platform dependency.\n')
        exe = os.path.join(tmp, 'routing')
        try:
            built = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0',
                                    '-Wall', '-Wextra', '-Werror', '-Wno-reorder', '-I' + tmp,
                                    '-I' + ctx.path('indra/llcorehttp'), '-I' + ctx.path('indra/newview'), path, '-o', exe],
                                   capture_output=True, text=True, timeout=60, env=dict(os.environ, TMPDIR=tmp))
            if built.returncode:
                result.fail(built.stdout + built.stderr)
                return
            tested = subprocess.run(['nice', '-n', '19', exe], capture_output=True, text=True, timeout=30)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + 'exit=' + str(tested.returncode))
                return
        except subprocess.TimeoutExpired:
            result.fail('bounded routing fixture timed out')
            return
    result.summary = 'actual seed child Normal/agent Critical/fallback Normal; three actual chat methods, conference 404 no replay, invitation-only re-ask; AP_CAPS/Critical chat/zero retries'
