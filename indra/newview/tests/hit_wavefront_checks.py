#!/usr/bin/env python3
"""CPU bounds/overlap oracle for the runtime consumer bin and shared-arena contracts."""
import random
import re
import subprocess
import tempfile
import os
from pathlib import Path
import sys
root=Path(sys.argv[1])
shader=(root/'indra/vkclean/shaders/clean_hit_wave.glsl').read_text()
manifest=(root/'indra/vkclean/regen_world_spv.py').read_text()
assert 'rtSurfaceEval(h,ray)' in shader and shader.count('rtShadeHit(')==1
assert 'g_hit_quality=records.q[base+7u].x' in shader
assert 'g_gi_view=rttRayView(entry)' in shader and '(bin==11u || (bin>=5u && bin<10u))' in shader
# (#1678 rt-plan-4) the front layer and the probe faces key their entries in the record (q6.w), never the ray list,
# and never take the mirror bins' rules
assert 'const uint entry=(hitConsumerFront() || probe) ? records.q[base+6u].w : rtt_words[rb+7u+index];' in shader
assert 'g_rtr_mirror=!hitConsumerFront() && !probe && ' in shader
assert all('kWorld'+name+'Spv' not in manifest for name in ('DeferRtSplitMat','DeferRtSplitLight','DeferGiSplitMiss','DeferGiSplitHitMat','DeferGiSplitHitLight','VisWalk'))
# Execute the production allocation formula against the shader's complete address range.
# This catches a bin-prefix byte/word conversion error that a shader-only model cannot.
host=(root/'indra/newview/vkgfx/llcleanrenderervk.h').read_text()
fn=re.search(r'static VkDeviceSize rtRayBytes\(uint32_t cap\)\s*\{[^}]+\}',host)[0]
# (rtrefl-merge) the records' lists: the 12 shading bins + list 12 (the front layer's reflection rays) -- the host's
# kRtRecLists and the shader's RTR_REC_LISTS agree
lists=int(re.search(r'static constexpr uint32_t kRtRecLists = (\d+)u;',host)[1])
dl=(root/'indra/vkclean/shaders/clean_deferred_light.comp').read_text()
assert lists==13 and '#define RTR_REC_LISTS %du'%lists in dl
assert 'uint hitRecordStart() { return RTR_REC_LISTS+RTR_REC_LISTS*hitWords(); }' in shader
gi_src=re.search(r'static VkDeviceSize\s+giLayerSrcBase\(uint32_t w, uint32_t h, uint32_t cap\)\s*\{[^}]+\}',host)[0]
gi_keep=re.search(r'static VkDeviceSize\s+giHitKeepBytes\(uint32_t w, uint32_t h, uint32_t cap\)\s*\{[^}]+\}',host)[0]
gi_bytes=re.search(r'static VkDeviceSize\s+giHitBytes\(uint32_t w, uint32_t h, uint32_t cap\)\s*\{[^}]+\}',host)[0]
cpp="""#include <cstdint>
#include <cassert>
using VkDeviceSize=uint64_t;
constexpr uint32_t kRtRecLists="""+str(lists)+"""u;
"""+gi_src+'\n'+gi_keep+'\n'+gi_bytes+'\n'+fn+"""
int main(){
 for(uint32_t cap:{1u,3u,4u,63u,64u,65u,65536u,10022400u,20044800u}){
  const uint64_t words=(uint64_t(cap)+3u)/4u;
  const uint64_t end=(kRtRecLists+kRtRecLists*words+8u*cap)*16u;
  assert(rtRayBytes(cap)==end);
 }
 assert(rtRayBytes(0)==0);
 // Private loss evidence's technical dimensions/byte counts, without private log content.
 // (#1713 A7: + the layer source's header; no layer receivers)
 assert(giHitKeepBytes(1280u,696u,0u)==24944784u);
 assert(giHitBytes(1280u,696u,0u)==110469264u);
 const uint64_t rayOff=(giHitKeepBytes(1280u,696u,0u)+255u)&~uint64_t(255u);
 assert(rayOff+rtRayBytes(222720u)==65034704u);   // (rtrefl-merge: + list 12)
 // (#1713 A7) the same GI extent with the fixed layer-receiver capacity (kGiLayerCap 4096): the kept prefix holds the
 // lists for every entry + the source (32 B / receiver), the records 96 B per entry
 assert(giHitKeepBytes(1280u,696u,4096u)==25190544u);
 assert(giHitBytes(1280u,696u,4096u)==111108240u);
 const uint64_t rayOffL=(giHitKeepBytes(1280u,696u,4096u)+255u)&~uint64_t(255u);
 assert(rayOffL+rtRayBytes(222720u)==65280464u);
}
"""
cpp='#include <initializer_list>\n'+cpp
with tempfile.TemporaryDirectory() as tmp:
 source=Path(tmp)/'arena.cpp';source.write_text(cpp);exe=Path(tmp)/'arena'
 subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-O2','-Wall','-Werror',str(source),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
rng=random.Random(1128)
checks=0
for n in [1,3,4,63,64,65,65535,65536,222720,890880,8017920,16035840]:
    w=(n+3)//4
    gi_keep=8+7*w
    rt_start=lists+lists*w
    for consumer,bins,start in [('gi',5,3+2*w+5),('rt',lists,lists)]:
        counts=[0]*bins
        # Includes a completely full bin and uneven, shuffled material/view distribution.
        for i in range(min(n,65537)):
            b=0 if i<min(n,100) else rng.randrange(bins)
            lane=counts[b];counts[b]+=1
            at=start+b*w+lane//4
            assert at<(gi_keep if consumer=='gi' else rt_start)
            assert lane<n
            # Indirect command rows cover every lane, including the row-width boundary.
            groups=(counts[b]+63)//64
            x=min(groups,65535);y=(groups+65534)//65535
            assert x*y*64>=counts[b]
            checks+=1
    # Transient range begins beyond every GI kept word; its size is max, never sum.
    off=(gi_keep*16+255)&~255
    rt_bytes=rt_start*16+n*128
    gi_bytes=gi_keep*16+n*96
    total=max(gi_bytes,off+rt_bytes)
    assert off>=gi_keep*16 and total>=gi_bytes and total>=off+rt_bytes
    for view in range(4):
        x,y=32767,32767
        packed=x|(y<<15)|(view<<30)
        assert (packed>>30)==view and (packed&32767)==x and ((packed>>15)&32767)==y
print(f'PASS {checks} binned entries, indirect coverage, kept-prefix isolation and four-view packing')
