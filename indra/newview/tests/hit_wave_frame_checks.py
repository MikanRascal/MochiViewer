#!/usr/bin/env python3
"""Execute the production GI append/grow functions as standalone CPU code.

The poison case deliberately violates initialization to check containment, not
to claim the owner's GPU had a poisoned counter. The large-extent case is a
legal append that formerly produced an invalid single-row Vulkan dispatch.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

p = argparse.ArgumentParser()
p.add_argument('root', type=Path)
p.add_argument('--ref')
p.add_argument('--case', choices=['poison', 'large'], default='poison')
a = p.parse_args()
def read(path):
    return (subprocess.check_output(['git', '-C', str(a.root), 'show', f'{a.ref}:{path}'], text=True)
            if a.ref else (a.root / path).read_text())
s = read('indra/vkclean/shaders/clean_deferred_light.comp')
if not a.ref:
    host = read('indra/newview/vkgfx/llcleangivk.cpp')
    record = host[host.index('void LLCleanRendererVK::recordGI('):host.index('void LLCleanRendererVK::recordGISplitReuse(')]
    assert record.index('mLightPrep.giBuffer != mGiHit.buffer') < record.index('mGiDn->beginFrame(')
    assert all('mLightPrep.' + field in record for field in ('giWidth', 'giHeight', 'giViews'))
    # (#1713 A7) the capacity is every entry's: the texels of every view + the layer receivers (giEntries)
    assert 'rp.rtr3[0] = giEntries();' in record
    assert 'return (dw && dh) ? dw * dh * mViewCount + mGiHitCap : 0u;' in host
    prep = read('indra/newview/vkgfx/llcleanprojstochvk.cpp')
    assert 'vkCmdUpdateBuffer(cmd, mGiHit.buffer, 0u, sizeof(kHdr), kHdr)' in prep
    assert 'lp.giBuffer = mGiHit.buffer' in prep
    assert 'gi_hit[0] = uvec4' not in s, 'CPU prep owns the reset for every split list'
    # Keep checkpoint attribution through the whole replaced interval, not just REUSE.
    for stage in ('trace', 'miss', 'hitmat', 'hitlight'):
        assert f'"g_gi_{stage}"' in record[record.index('gpuSubMark'):]
def function(name):
    start = s.index('void ' + name + '(')
    opening = s.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (s[end] == '{') - (s[end] == '}')
        end += 1
    return s[start:end]
cpp = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <map>
using uint=uint32_t;
using std::min;
struct uvec4 {uint x=0,y=0,z=0,w=0;uint& operator[](uint i){assert(i<4);return i==0?x:i==1?y:i==2?z:w;}};
std::map<uint,uvec4> gi_hit;
struct {uvec4 rtr3;} g_draw_push;
constexpr uint GI_REC_LIST=3u,GI_ROW=65535u;
uint atomicAdd(uint& v,uint n){uint old=v;v+=n;return old;}
void atomicMax(uint& v,uint n){v=std::max(v,n);}
uvec4 subgroupBallot(bool){return {};}
bool subgroupElect(){return true;}
uint subgroupBallotBitCount(uvec4){return 1u;}
uint subgroupBroadcastFirst(uint n){return n;}
uint subgroupBallotExclusiveBitCount(uvec4){return 0u;}
'''
cpp += function('giShadeListGrow') + '\n' + function('giListAppend')
if a.case == 'poison':
    cpp += r'''
int main(){
 g_draw_push.rtr3.x=64u;
 gi_hit[0]={64u,1u,1u,1u};
 gi_hit[19u]={0xABCDu,0u,0u,0u}; // immediately after the 64-entry list: change tags
 giListAppend(42u);
 assert(gi_hit[19u].x==0xABCDu && "append corrupted the change-tag range");
 assert(gi_hit[0].y<=1u);
}
'''
else:
    cpp += r'''
int main(){
 g_draw_push.rtr3.x=4194304u;
 gi_hit[0]={4194240u,65535u,1u,1u};
 giListAppend(42u);
 assert(gi_hit[0].y==65535u && gi_hit[0].z==2u && "legal re-shade append exceeded Vulkan dispatch X limit");
 assert(uint64_t(gi_hit[0].y)*gi_hit[0].z*64u>=4194241u);
}
'''
with tempfile.TemporaryDirectory(prefix='hit-frame-') as td:
    source = Path(td) / 'frame.cpp'
    exe = Path(td) / 'frame'
    source.write_text(cpp)
    subprocess.run(['g++', '-std=c++17', '-O1', '-fsanitize=undefined,address', '-fno-omit-frame-pointer',
                    str(source), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print(f'PASS extracted production append/grow: {a.case}')
