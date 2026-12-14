"""Exercise actual mesh fetch admission/queues with inert model and clock boundaries."""
import os
import re
import subprocess
import tempfile

from checks.http_policy_core import body

NAME = 'mesh-fetch-admission'
STAGE = 'source'
DESCRIPTION = 'Bounded mesh GET descriptors, priority eviction, header fan-out and model recovery'
GUARDS = 'Unbounded worker/delayed storage, stranded loading flags, allocation-driven lost reads or write-queue changes.'


def function(source, marker):
    value = body(source, marker)
    # Preserve function-try-block handlers, not just the success body.
    end = source.index(value, source.index(marker)) + len(value)
    tail = source[end:]
    match = re.match(r'\s*catch\s*\(const std::bad_alloc&\)', tail)
    if match:
        caught = body(tail, match.group().strip())
        value += '\n' + caught
    return value


def run(ctx, result):
    def read(path):
        with open(ctx.path(path), encoding='utf-8') as file:
            return file.read()
    header = read('indra/newview/llmeshrepository.h')
    production = read('indra/newview/llmeshrepository.cpp')
    source = read('scripts/check/mesh_fetch_admission_fixture.cpp.in')
    queue = body(header, 'template<class T>\nclass LLMeshFetchQueue') + ';'
    requests = '\n'.join(body(header, '    class ' + name + ' : public RequestStats') + ';'
                         for name in ('HeaderRequest', 'LODRequest', 'UUIDBasedRequest'))
    source = source.replace('@QUEUE@', queue).replace('@REQUESTS@', requests)
    source = source.replace('@LOADDATA@', body(header, 'class MeshLoadData\n{') + ';')
    start = header.index('    struct FetchRetry\n')
    end = header.index('    // Delayed GETs', start)
    source = source.replace('@RECOVERYMEMBERS@', header[start:end])
    members = []
    for cls, methods in (
        ('LLMeshRepoThread', ('deferFetch', 'promoteDueDelayedRequests', 'recountDelayed', 'requestSkinWithHeader', 'parkSkinOnPendingHeader')),
        ('LLMeshRepository', ('pendingFetchLimit', 'fetchModelBytes', 'admitPendingFetch', 'dropPendingFetch', 'deferLoad',
                              'deferModelFetch', 'serviceFetchRetries', 'serviceFetchModelSweep', 'serviceDeferredLoads',
                              'indexVolumeLoad', 'unindexVolumeLoads', 'addFetchVolume'))):
        for method in methods:
            match = re.search(r'^.*\b' + cls + r'::' + method + r'\(', production, re.MULTILINE)
            if not match:
                result.fail('missing production method ' + method)
                return
            members.append(function(production, match.group()))
    members.append(function(production, 'void LLMeshRepoThread::loadMeshLOD(const LLUUID&'))
    source = source.replace('@METHODS@', '\n\n'.join(members))
    source = source.replace('@ERRORS@', body(read('indra/llcorehttp/httpcommon.h'), 'enum HttpError') + ';')
    source = source.replace('@GETCALLBACK@', function(production, 'void LLMeshHandlerBase::onCompleted('))
    source = source.replace('@PRESSURECLASSIFY@', function(production, 'static bool meshFetchLocalPressure('))
    for kind in ('Header', 'LOD', 'SkinInfo', 'Decomposition', 'PhysicsShape'):
        failure = function(production, 'void LLMesh' + kind + 'Handler::processFailure(')
        source = source.replace('@' + kind.upper() + 'PRESSURE@', body(failure, 'if (meshFetchLocalPressure(status))'))
    header_result = function(production, 'void LLMeshHeaderHandler::processData(')
    start = header_result.index('res = gMeshRepo.mThread->headerReceived(')
    end = header_result.index('success = (res == MESH_OK);', start) + len('success = (res == MESH_OK);')
    source = source.replace('@HEADEROOM@', header_result[start:end])
    for kind, method, field in (('PHYSICS', 'fetchPhysicsShape', 'mLoadingPhysicsShapes'),
                                ('DECOMP', 'getDecomposition', 'mLoadingDecompositions')):
        entry = function(production, ('void' if kind == 'PHYSICS' else 'LLModel::Decomposition*') + ' LLMeshRepository::' + method + '(')
        source = source.replace('@' + kind + 'INGRESS@', body(entry, 'if (iter == ' + field + '.end())'))


    # Exact native header LOD/skin fan-out admission blocks, not a second enqueue implementation.
    received = function(production, 'EMeshProcessingResult LLMeshRepoThread::headerReceived(')
    lod_start = received.index('LLMutexLock lock(mMutex);', received.index('if (request_lod)'))
    lod_end = received.index('\n                    }', lod_start)
    skin_start = received.index('LLMutexLock lock(mMutex);', received.index('if (request_skin)'))
    skin_end = received.index('\n            }', skin_start)
    source = source.replace('@LODFANOUT@', received[lod_start:lod_end])
    source = source.replace('@SKINFANOUT@', received[skin_start:skin_end])
    # Every worker admission must use the checked helper. The only raw ready.push
    # is the no-loss promotion transaction, covered dynamically below.
    if re.search(r'\bm(?:LODReqQ|HeaderReqQ|SkinRequests|DecompositionRequests|PhysicsShapeRequests|Delayed\w+Reqs)\.(?:push|push_back|insert)\(', production):
        result.fail('unchecked worker fetch insertion')
        return
    # Owned scope does not include these mutation/job queues.
    for field in ('mInventoryQ', 'mUploadErrorQ', 'mRequestQ', 'mCompletedQ'):
        if 'LLMeshFetchQueue<' in re.search(r'.*\b' + field + r';', header).group():
            result.fail('write/job queue changed to fetch admission: ' + field)
            return
    scratch = os.environ.get('TMPDIR', os.path.expanduser('~/.cache/slipstream-build-tmp/net-1734-mesh-checks'))
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='mesh-admission-', dir=scratch) as tmp:
        path = os.path.join(tmp, 'fixture.cpp')
        with open(path, 'w', encoding='utf-8') as file:
            file.write(source)
        exe = os.path.join(tmp, 'fixture')
        try:
            built = subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-O0', '-Wall', '-Wextra', '-Werror',
                                    '-Wno-misleading-indentation', '-Wno-unused-parameter', path, '-o', exe], capture_output=True,
                                   text=True, timeout=90, env=dict(os.environ, TMPDIR=tmp))
            if built.returncode:
                result.fail(built.stdout + built.stderr)
                return
            tested = subprocess.run([exe], capture_output=True, text=True, timeout=60)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + 'exit=' + str(tested.returncode))
                return
        except subprocess.TimeoutExpired:
            result.fail('bounded standalone mesh fetch fixture timed out')
            return
    result.summary = tested.stdout.strip() + '; actual queue/admission/recovery methods; inert IDs/model/scoring/clock, no viewer or HTTP'
