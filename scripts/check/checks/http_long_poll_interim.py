"""Actual typed-role idle classifier, recovery guards and interruptible wait."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from checks.network_metrics import extract

NAME = 'http-long-poll-interim'
STAGE = 'source'
DESCRIPTION = 'typed policy role/classifier and legacy interruptible queue wait; full loop checked by http-event-loop'
GUARDS = 'Typed role metadata must not depend on guessed class IDs; legacy queue wait must remain interruptible.'


def run(ctx, result):
    root = Path(ctx.root)
    policy = (root / 'indra/llcorehttp/_httppolicy.cpp').read_text()
    queue = (root / 'indra/llcorehttp/_httprequestqueue.cpp').read_text()
    common = (root / 'indra/llcorehttp/httpcommon.h').read_text()
    source = (root / 'scripts/check/http_long_poll_interim.cpp.in').read_text()
    parts = {'ERRORS': extract(common,'enum HttpError')+';',
             'CLASS': extract(policy,'struct HttpPolicy::ClassState')+';',
             'SET_ROLE': extract(policy,'bool HttpPolicy::setClassRole('),
             'CLASSIFIER': extract(policy,'bool HttpPolicy::onlyLongPollActive() const'),
             'WAIT': extract(queue,'void HttpRequestQueue::waitForWork('),
             'SELECTION': 'mRequestQueue->waitForWork(20);'}
    for name, body in parts.items():
        source = source.replace('// ACTUAL_'+name+'\n',body+'\n')
    compiler = os.environ.get('CXX') or shutil.which('c++')
    if not compiler:
        result.fail('C++ compiler required'); return
    with tempfile.TemporaryDirectory(prefix='net1732-interim-') as temporary:
        cpp = Path(temporary) / 'interim.cpp'; cpp.write_text(source)
        binary = Path(temporary) / 'interim'
        try:
            built = subprocess.run([compiler,'-std=c++17','-O1','-Wall','-Wextra','-Werror','-pthread',
                                    '-I'+str(root/'indra/llcorehttp'),str(cpp),'-o',str(binary)],
                                   capture_output=True,text=True,timeout=60)
            if built.returncode:
                result.fail(built.stdout+built.stderr); return
            ran = subprocess.run([str(binary)],capture_output=True,text=True,timeout=15)
            if ran.returncode:
                result.fail(ran.stdout+ran.stderr); return
        except subprocess.TimeoutExpired:
            result.fail('bounded interim fixture timeout'); return
    result.summary = 'actual role/classifier/legacy wait pass; production event loop covered separately'
