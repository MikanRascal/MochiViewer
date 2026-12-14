#!/usr/bin/env python3
"""Link real configured Boost fiber primitive; serial CPU fixture, no viewer."""
import argparse,os,subprocess,tempfile
from pathlib import Path
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build-dir',type=Path,required=True)
args=parser.parse_args();build=args.build_dir.resolve();root=Path(__file__).resolve().parents[2]
cache={}
for line in (build/'CMakeCache.txt').read_text().splitlines():
    if '=' in line and not line.startswith(('#','//')):
        key,value=line.split('=',1);cache[key.split(':',1)[0]]=value
scratch=os.environ.get('TMPDIR',os.path.expanduser('~/.cache/slipstream-build-tmp/net-1734-checks'))
os.makedirs(scratch,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='copro-wait-real-',dir=scratch) as directory:
    binary=Path(directory)/'fixture'
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-O0','-Wall','-Wextra','-Werror',
      '-I'+str(build/'packages/include'),str(root/'scripts/check/copro_wait_fixture.cpp'),
      cache['BOOST_FIBER_LIBRARY'],cache['BOOST_CONTEXT_LIBRARY'],'-pthread','-o',str(binary)],check=True,timeout=60)
    subprocess.run([str(binary)],check=True,timeout=15)
