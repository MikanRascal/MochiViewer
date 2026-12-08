#!/usr/bin/env python3
"""Execute the production prep push expression against the denoiser's next-parity contract."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

p = argparse.ArgumentParser()
p.add_argument('root', type=Path)
p.add_argument('--ref')
a = p.parse_args()
def read(path):
    return (subprocess.check_output(['git', '-C', str(a.root), 'show', f'{a.ref}:{path}'], text=True)
            if a.ref else (a.root / path).read_text())
prep = read('indra/newview/vkgfx/llcleanprojstochvk.cpp')
expr = re.search(r'tp\.rtr2\[3\] = ([^;]+);', prep)[1]
dn = read('indra/newview/vkgfx/llcleandenoisevk.h')
next_fn = re.search(r'uint32_t nextParity\(uint32_t surfLayer\) const \{[^}]+\}', dn)[0]
cpp = r'''
#include <cstdint>
#include <cassert>
struct Dn {
 uint32_t mParity;bool comb;
 bool combined()const{return comb;}
 uint32_t parity()const{return mParity;}
'''+next_fn+r'''
};
struct Surf{uint32_t value;uint32_t layer()const{return value;}};
int main(){
 for(uint32_t prior=0;prior<2;++prior) for(int combined=0;combined<2;++combined){
  Dn dn{prior,bool(combined)};auto* mGiDn=&dn;
  Surf surf{prior^1u};auto* mDnSurf=&surf;
  const float prep='''+expr+r''';
  const uint32_t trace=dn.nextParity(surf.layer()); // recordGI beginFrame's published contract
  assert(uint32_t(prep)==trace && "CHGTAG and TRACE disagree about this frame's reservoir parity");
  assert((uint32_t(prep)^1u)==prior && "CHGTAG reads the wrong previous-reservoir layer");
  assert(dn.mParity==prior); // planning cannot advance a held recording's parity
 }
}
'''
with tempfile.TemporaryDirectory(prefix='gi-prep-parity-') as td:
    source=Path(td)/'parity.cpp';source.write_text(cpp)
    exe=Path(td)/'parity'
    subprocess.run(['g++','-std=c++17','-O1','-fsanitize=undefined,address',str(source),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
print('PASS production CHGTAG push and denoiser nextParity: legacy/combined, both layers, no parity mutation')
