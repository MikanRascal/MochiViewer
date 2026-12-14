"""Actual AIS local admission wait: retain one current command, never replay a server result."""
from pathlib import Path
import re
from checks._admission_fixture import body, execute
from checks.http_status_projection import block

NAME = "ais-local-admission"
STAGE = "source"
DESCRIPTION = "actual AIS local Busy wait requires positive unsent proof and preserves command across bounded-frame yields"
GUARDS = "Local queue pressure loses a mutation, or an absent uncertainty bit/server 503 reissues an already accepted write."


def fixture(root):
    root = Path(root)
    core = (root / 'indra/llcorehttp/httpcommon.h').read_text()
    utility = (root / 'indra/llmessage/llcorehttputil.cpp').read_text()
    constants = list(re.finditer(r'const std::string HttpCoroutineAdapter::(HTTP_RESULTS(?:_[A-Z_]+)?)\("[^"]*"\);', utility))
    declarations = '\n'.join('static const std::string ' + item.group(1) + ';' for item in constants)
    definitions = '\n'.join(item.group() for item in constants)
    methods = '\n'.join(block(utility, marker) for marker in (
        'void HttpCoroHandler::writeStatusCodes(', 'void HttpCoroHandler::buildStatusEntry(LLCore::HttpStatus status,',
        'LLCore::HttpStatus HttpCoroutineAdapter::getStatusFromLLSD('))
    host = (root / 'scripts/check/test_http_status_projection.cpp').read_text()
    host = host[:host.index('int main()')]
    host = host.replace('struct HttpCoroutineAdapter\n{', 'struct HttpCoroutineAdapter\n{\nusing ptr_t = std::shared_ptr<HttpCoroutineAdapter>;')
    host = host.replace('// INSERT_HTTP_STATUS', block(core, 'enum HttpError\n{') + '\n' + block(core, 'struct HttpStatus\n{'))
    host = host.replace('// INSERT_CONSTANT_DECLARATIONS', declarations).replace('// INSERT_PROJECTION', definitions + '\n' + methods)
    source = (root / 'indra/newview/llaisapi.cpp').read_text()
    fixture = (root / 'scripts/check/ais_local_admission_fixture.cpp.in').read_text()
    return host + fixture.replace('@METHOD@', body(source, 'LLSD AISAPI::invokeWithAdmissionWait('))


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), 'ais-local', ['-I' + ctx.path('indra/llcommon')])
    result.summary = 'actual local wait + status projection: same transaction/body/owners, pressure recovery, no server/uncertain/missing-proof replay, disconnect/exit before next admission'
