#!/usr/bin/env python3
"""Execute the shipped SELECT append/dispatch transaction; attempted != admitted."""
from pathlib import Path
import sys,subprocess,tempfile
root=Path(sys.argv[1]);s=(root/'indra/vkclean/shaders/clean_deferred_light.comp').read_text()
a=s.index('        uint base = 0u, acc = 0u;',s.index('    const uint n = rtrSelectTile('));b=s.index('\n    barrier();',a)
body=s[a:b].rsplit('\n    }',1)[0].replace('uint ','uint32_t ')
cpp=r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
using std::min;constexpr uint32_t RTT_ROW=65535;
uint32_t rtt_words[256]={},rtt_cast=0,rtt_ovf=0,s_rtl_base=0,s_rtl_acc=0;
struct{struct{uint32_t x=0,y=2;}rtr3;}g_draw_push;
uint32_t atomicAdd(uint32_t& v,uint32_t n){auto old=v;v+=n;return old;}
void atomicMax(uint32_t& v,uint32_t n){v=std::max(v,n);}
void append(uint32_t n){const uint32_t rb=0;
'''+body+r'''
}
int main(){
 for(unsigned cap:{0u,100u,40000u}){
  std::fill(rtt_words,rtt_words+256,0u);rtt_words[3]=1;rtt_words[4]=1781760;g_draw_push.rtr3.x=cap;
  for(unsigned i=0;i<615;++i)append(64);append(24);
  assert(rtt_words[0]==39384);
  const auto accepted=min(39384u,cap);
  assert(uint64_t(rtt_words[1])*rtt_words[2]*64>=accepted);
  if(cap==0)assert(rtt_words[1]==0 && rtt_words[2]==0 && s_rtl_acc==0);
 }
 std::puts("PASS production SELECT: 39384 attempted candidates with CPU cap0 legitimately produce 0x0x1 dispatch; admitted caps100/40000 bounded");
}
'''
with tempfile.TemporaryDirectory() as td:
 src=Path(td)/'select.cpp';exe=Path(td)/'select';src.write_text(cpp)
 subprocess.run(['g++','-std=c++17','-O1','-fsanitize=undefined,address',str(src),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
