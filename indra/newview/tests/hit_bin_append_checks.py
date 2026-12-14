#!/usr/bin/env python3
"""Execute the production material-bin appends (occ-wave B6: giBinAppend, rtrRecBin) as standalone CPU code.

Both now take ONE atomic per subgroup and distinct bin. Run here on a one-lane subgroup (every subgroup op over one
active lane), many appends in sequence: every entry lands in its bin's list in order, nothing is written past the
capacity, the loop ends, and the bin's indirect dispatch (y = min(groups, ROW), z = rows) is exactly what the per-lane
form left: groups = ceil(min(count, capacity) / 64) -- also when the count runs past the capacity.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

p = argparse.ArgumentParser()
p.add_argument('root', type=Path)
a = p.parse_args()
s = (a.root / 'indra/vkclean/shaders/clean_deferred_light.comp').read_text()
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
struct Rec { std::map<uint,uvec4> q; };
using RtrRecords=Rec&;
uint g_cap=0;
#define RTR_REC_CAP g_cap
constexpr uint GI_REC_LIST=3u,GI_ROW=65535u,RTT_ROW=65535u;
uint atomicAdd(uint& v,uint n){uint old=v;v+=n;return old;}
void atomicMax(uint& v,uint n){v=std::max(v,n);}
// one active lane
uint subgroupMin(uint v){return v;}
uvec4 subgroupBallot(bool b){uvec4 r;r.x=b?1u:0u;return r;}
uint subgroupBallotBitCount(uvec4 b){return b.x&1u;}
uint subgroupBallotExclusiveBitCount(uvec4){return 0u;}
bool subgroupElect(){return true;}
uint subgroupBroadcastFirst(uint v){return v;}
'''
cpp += function('giBinAppend').replace('void giBinAppend(', 'void giBinAppend(') + '\n'
import re
lists = re.search(r'#define RTR_REC_LISTS (\d+)u', s).group(1)   # (rtrefl-merge: 12 bins + list 12)
cpp += '#define RTR_REC_LISTS ' + lists + 'u\n'
cpp += function('rtrRecBin').replace('RtrRecords rec', 'Rec& rec') + '\n'
cpp += r'''
static uint want_groups(uint count,uint cap){return (std::min(count,cap)+63u)/64u;}
int main(){
 // GI: n entries, 5 bins, the lists after the headers (words = ceil(n / 4))
 const uint n=1000u, words=(n+3u)/4u;
 uint count[5]={};
 for (uint k=0;k<1300u;++k)   // past the capacity on purpose
 {
  const uint bin=(k*7u+k/3u)%5u;
  giBinAppend(true,k,n,bin);
  giBinAppend(false,99999u,n,bin);   // a lane that does not append: nothing happens
  const uint at=count[bin]++;
  if (at<n) assert(gi_hit[GI_REC_LIST+2u*words+5u+bin*words+at/4u][at&3u]==k && "GI entry in its bin, in order");
 }
 for (uint b=0;b<5u;++b)
 {
  const uvec4 h=gi_hit[GI_REC_LIST+2u*words+b];
  assert(h.x==count[b] && "GI bin count");
  assert(h.y==std::min(want_groups(count[b],n),GI_ROW) && h.z==(want_groups(count[b],n)+GI_ROW-1u)/GI_ROW && "GI bin dispatch");
 }
 for (auto& kv:gi_hit) assert(kv.first<GI_REC_LIST+2u*words+5u+5u*words && "GI write past the bin lists");
 // RT: 12 bins, capacity g_cap
 Rec rec; g_cap=777u;
 const uint rw=(g_cap+3u)/4u; uint rc[12]={};
 for (uint k=0;k<2000u;++k)
 {
  const uint bin=(k*5u+1u)%12u;
  rtrRecBin(rec,k,bin);
  const uint at=rc[bin]++;
  if (at<g_cap) assert(rec.q[RTR_REC_LISTS+bin*rw+at/4u][at&3u]==k && "RT entry in its bin, in order");
 }
 for (uint b=0;b<12u;++b)
 {
  const uvec4 h=rec.q[b];
  assert(h.x==rc[b] && "RT bin count");
  assert(h.y==std::min(want_groups(rc[b],g_cap),RTT_ROW) && h.z==(want_groups(rc[b],g_cap)+RTT_ROW-1u)/RTT_ROW && "RT bin dispatch");
 }
 for (auto& kv:rec.q) assert(kv.first<RTR_REC_LISTS+12u*rw && "RT write past the bin lists");
}
'''
with tempfile.TemporaryDirectory(prefix='hit-bin-') as td:
    source = Path(td) / 'bin.cpp'
    exe = Path(td) / 'bin'
    source.write_text(cpp)
    subprocess.run(['g++', '-std=c++17', '-O1', '-fsanitize=undefined,address', '-fno-omit-frame-pointer',
                    str(source), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('PASS extracted production bin appends (GI giBinAppend, RT rtrRecBin): order, capacity, dispatch maxima')
