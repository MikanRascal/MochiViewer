"""Execute actual HTTP/transport pacing and all six callers with fake time/wake.

Production branch bodies are inserted verbatim; clocks, wake and viewer APIs
are deterministic boundaries. No viewer, real network or wall-clock wait runs.
"""
import importlib.util
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('completion_block', root / 'scripts/check/checks/http_completion_lane.py')
helper = importlib.util.module_from_spec(spec)
spec.loader.exec_module(helper)
source = (root / 'indra/newview/llappviewer.cpp').read_text()
http_only = helper.block(source, 'bool serviceHttpUntilRenderDeadline(')
scheduler = helper.block(source, 'bool serviceTransportUntilRenderDeadline(')
frame = helper.block(source, '            {\n                LL_PROFILE_ZONE_NAMED_CATEGORY_APP("df mainloop");')
yield_block = helper.block(source, '            {\n                LL_PROFILE_ZONE_NAMED_CATEGORY_APP("df suspend");')
assert source.count('LLCoreHttpUtil::HttpCoroutineAdapter::serviceMainThread(1000);') == 3
assert 'return serviceHttpUntilRenderDeadline(renderDeadline);' in scheduler
for forbidden in ('LockMessageChecker', 'checkMessages(', 'pumpTransportCompletions(',
                  'LLEventPoll::', 'LLViewerRegion::', 'pumpTransportPeerContinuations(', 'mainloop.post(',
                  'processAcks(', 'gFrameCount'):
    assert forbidden not in http_only, 'HTTP-only pacing must not run UDP/frame work: ' + forbidden

callers = []
for match in re.finditer(r'if \(!serviceTransportUntilRenderDeadline\(', source):
    opening = source.index('(', match.start())
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == '(') - (source[end] == ')')
        end += 1
    finish = source.index(';', end) + 1
    fragment = source[match.start():finish]
    declarations = []
    if 'yield_time' in fragment:
        declarations.append('const int yield_time = 1000;')
    if 's_pause_next' in fragment:
        declarations.append('const auto s_pause_next = FakeClock::now() + ::std::chrono::milliseconds(100);')
    if 's_deadline' in fragment:
        declarations.append('const auto s_deadline = FakeClock::now() + ::std::chrono::milliseconds(1000);')
    if 'slack' in fragment:
        declarations.append('const auto slack = ::std::chrono::microseconds(500);')
    if 'non_interactive_ms_sleep_time' in fragment:
        declarations.append('const int non_interactive_ms_sleep_time = 100;')
    if 'milliseconds_to_sleep' in fragment:
        declarations.append('const int milliseconds_to_sleep = 1000;')
    callers.append('void caller' + str(len(callers)) + '() {\n' + '\n'.join(declarations) + '\n' + fragment + '\n}\n')
assert len(callers) == 6, 'review all actual pacing call sites when their count changes'
unit = (root / 'scripts/check/test_http_pacing.cpp.in').read_text()
unit = unit.replace('// INSERT_SCHEDULER', http_only + '\n' + scheduler)
unit = unit.replace('// INSERT_CALLERS', '\n'.join(callers))
unit = unit.replace('// INSERT_FRAME', frame + '\n' + yield_block)
with tempfile.TemporaryDirectory(prefix='net-1727-scheduler-') as tmp:
    path = Path(tmp, 'scheduler.cpp')
    path.write_text(unit)
    binary = str(Path(tmp, 'scheduler'))
    for command in ([os.environ.get('CXX', 'c++'), '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror', '-pthread', str(path), '-o', binary], [binary]):
        subprocess.run(['nice', '-n', '19'] + command, timeout=90, check=True)
