"""Actual compile-queue admission and preprocessor handoff; inert uploader/UI."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from checks.http_allocation import fragment, header as production_header
NAME = 'compile-upload-admission'
STAGE = 'source'
DESCRIPTION = 'compile upload: same prepared owner across local refusal, weak item identity, no orphan pump or accepted replay'
GUARDS = 'Ephemeral preprocessed output, waiting for a refused write, late result entering another item, unbounded new upload coroutines.'


def run(ctx, result):
    root = Path(ctx.root); cpp = root/'indra/newview/llcompilequeue.cpp'; header = root/'indra/newview/llcompilequeue.h'
    source = (root/'scripts/check/compile_upload_admission_fixture.cpp.in').read_text()
    parts = {
        'ADMISSION': production_header(root/'indra/llcommon/lladmission.h'),
        'DATA': fragment(header,'struct LLScriptQueueData')+';',
        'STATE': fragment(cpp,'struct LLCompileQueueResult')+';',
        'USERDATA': fragment(cpp,'    class HandleScriptUserData')+';\n'+fragment(cpp,'    class CompileFetchSlots')+';\nCompileFetchSlots sCompileFetchSlots;',
        'FETCH': fragment(cpp,'void LLFloaterCompileQueue::handleScriptRetrieval('),
        'PROCESS': fragment(cpp,'bool LLFloaterCompileQueue::processScript('),
        'ADMIT': fragment(cpp,'    LLAdmission admitCompileUpload('),
        'PREPARED': fragment(cpp,'void LLFloaterCompileQueue::scriptPreprocComplete('),
        'POST': fragment(cpp,'void LLFloaterCompileQueue::handleHTTPResponse('),
    }
    for name, body in parts.items():
        source = source.replace('@'+name+'@',body)
    compiler = os.environ.get('CXX') or shutil.which('c++')
    if not compiler:
        result.fail('C++ compiler required'); return
    with tempfile.TemporaryDirectory(prefix='compile-upload-') as temporary:
        temp = Path(temporary); executable = temp/'fixture'
        (temp/'fixture.cpp').write_text(source)
        (temp/'lluuid.h').write_text('''#pragma once
#include <string>
struct LLUUID { unsigned value=0; LLUUID()=default; explicit LLUUID(unsigned v):value(v) {}
static LLUUID generateNewID() { static unsigned next=0; return LLUUID(++next); }
std::string asString() const { return std::to_string(value); }
bool operator!=(const LLUUID& rhs) const { return value!=rhs.value; }
bool operator==(const LLUUID& rhs) const { return value==rhs.value; }
static const LLUUID null; }; inline const LLUUID LLUUID::null{};
''')
        try:
            built = subprocess.run([compiler,'-std=c++17','-O0','-Wall','-Wextra','-Werror','-Wno-unused-parameter',
                '-I'+str(temp),'-I'+str(root/'indra/llcommon'),str(temp/'fixture.cpp'),'-o',str(executable)],
                capture_output=True,text=True,timeout=60)
            if built.returncode:
                result.fail(built.stdout+built.stderr); return
            ran = subprocess.run([str(executable)],capture_output=True,text=True,timeout=20)
            if ran.returncode:
                result.fail(ran.stdout+ran.stderr); return
        except subprocess.TimeoutExpired:
            result.fail('bounded compile upload fixture timeout'); return
    result.summary = 'actual processScript/retrieval/prepared/admission: retained owner, fixed C callback slots, weak generations, no refused completion wait, synchronous/late/error/OOM cases'
