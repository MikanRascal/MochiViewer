#!/usr/bin/env python3
"""Link the native retained-capacity fixture to a REAL configured llcommon.
Run serial/nice19 with --build-dir pointing at a completed llcommon library build.
This does not configure/build/run a viewer or use a reduced LLSD ABI substitute.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build-dir', type=Path, required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parents[2]
build = args.build_dir.resolve()
scratch = os.environ.get('TMPDIR', os.path.expanduser('~/.cache/slipstream-build-tmp/net-1734-checks'))
os.makedirs(scratch, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='llsd-real-', dir=scratch) as tmp:
    binary = Path(tmp) / 'fixture'
    command = [os.environ.get('CXX', 'c++'), '-std=c++20', '-O0', '-Wall', '-Wextra', '-Werror',
               '-DLL_LINUX=1', '-DLL_RELEASE=1', '-DLL_RELEASE_FOR_DOWNLOAD=1',
               '-I'+str(root/'indra/llcommon'), '-I'+str(root/'indra/llmessage'),
               '-I'+str(build/'packages/include'), '-I'+str(build/'packages/include/apr-1'),
               str(root/'scripts/check/llsd_retained_fixture.cpp'),
               str(build/'llcommon/libllcommon.a'), '-L'+str(build/'packages/lib/release'),
               '-lboost_fiber', '-lboost_context', '-lboost_filesystem', '-lboost_thread',
               '-lboost_chrono', '-lapr-1', '-laprutil-1', '-lexpat', '-lz', '-lxxhash', '-ldl',
               '-pthread', '-o', str(binary)]
    subprocess.run(command, check=True, timeout=60)
    env = dict(os.environ)
    env['LD_LIBRARY_PATH'] = str(build/'packages/lib/release')+os.pathsep+env.get('LD_LIBRARY_PATH', '')
    subprocess.run([str(binary)], check=True, timeout=30, env=env)
