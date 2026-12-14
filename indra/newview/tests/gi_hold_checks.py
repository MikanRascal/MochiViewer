#!/usr/bin/env python3
"""Exercise the production GI hold flags and recording gates without Vulkan."""
import argparse
from pathlib import Path
import re
import subprocess
from rt_beacon_mode_checks import function

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('source_root', type=Path)
p.add_argument('output_dir', type=Path)
a = p.parse_args()
s = (a.source_root / 'indra/newview/vkgfx/llcleangivk.cpp').read_text()
record = function(s, 'void LLCleanRendererVK::recordGI(')
assert record.index('!mLightPrep.headersDone') < record.index('mGiDn->beginFrame(')
assert record.index('giHoldHistory(cmd)') < record.index('mGiDn->beginFrame(')
assert 'mGiTracePipe' not in s
assert function(s, 'void LLCleanRendererVK::recordGITail(').split('{', 1)[1].lstrip().startswith('if (!mGiTraceBegun) return;')
assert 'mGiResPrevOk = false;' in function(s, 'void LLCleanRendererVK::giHoldHistory(')
flags = re.search(r'constexpr uint32_t GI_F_ON.*?;', s, re.S)[0]
body = function(s, 'uint32_t LLCleanRendererVK::giHeldFlags(')
cpp = '''#include <cassert>
#include <cstdint>
''' + flags + '''
struct Dn { bool shared = false; bool combined() const { return shared; } };
struct LLCleanRendererVK {
 struct Last { bool have=false,finalIn=false; uint32_t par=0; } mGiLagLast;
 Dn* mGiDn=nullptr;
 uint32_t giHeldFlags(uint32_t flags) const;
};
''' + body + '''
int main() {
 LLCleanRendererVK r; Dn dn; r.mGiDn=&dn;
 const uint32_t fresh=GI_F_ON|GI_F_FINAL_IN|GI_F_LAG|GI_F_LAG_STALE|GI_F_TEMPORAL|GI_F_SPATIAL|GI_F_RES_PREV|GI_F_CACHE_FILL|GI_F_UPS_NORMAL|GI_F_CACHE;
 assert((r.giHeldFlags(fresh)&GI_F_ON)==0);
 for(bool finalIn:{false,true}) for(bool shared:{false,true}) {
  r.mGiLagLast.have=true; r.mGiLagLast.finalIn=finalIn; dn.shared=shared;
  const auto held=r.giHeldFlags(fresh);
  assert((held&GI_F_ON)!=0 && (held&GI_F_CACHE)!=0);
  assert(bool(held&GI_F_FINAL_IN)==finalIn);
  assert(bool(held&GI_F_UPS_NORMAL)==!shared);
  assert(!(held&(GI_F_LAG|GI_F_LAG_STALE|GI_F_TEMPORAL|GI_F_SPATIAL|GI_F_RES_PREV|GI_F_CACHE_FILL)));
  assert(r.giHeldFlags(held)==held);
 }
}
'''
a.output_dir.mkdir(parents=True, exist_ok=True)
path=a.output_dir / 'gi_hold.cpp'
path.write_text('#include <initializer_list>\n'+cpp)
exe=path.with_suffix('')
subprocess.run(['c++','-std=c++20','-Wall','-Wextra','-Werror',str(path),'-o',str(exe)],check=True)
subprocess.run([str(exe.resolve())],check=True)
print('PASS production hold flags: missing history, IN/OUT, legacy/combined, repeated holds; record/tail gates')
