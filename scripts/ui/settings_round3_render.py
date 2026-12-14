#!/usr/bin/env python3
"""Run owned standalone RmlUi fixtures on forced llvmpipe, with bounded owned outputs."""
import argparse,json,os,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
def main():
    p=argparse.ArgumentParser();p.add_argument('--width',type=int,default=1920);p.add_argument('--height',type=int,default=1080);p.add_argument('--out',type=Path,required=True);p.add_argument('--case',default='');p.add_argument('--scratch',type=Path,default=Path('/home/bryan/.cache/slipstream-build-tmp/settings-round3/software'));a=p.parse_args()
    assert (a.width,a.height) in ((1920,1080),(3840,2160));a.out=a.out.resolve();assert '/.claude/' not in str(a.out) and 'gpu-timer-scopes' not in str(a.out);a.out.mkdir(parents=True,exist_ok=True)
    scratch=a.scratch.resolve()
    env=dict(os.environ,LIBGL_ALWAYS_SOFTWARE='1',GALLIUM_DRIVER='llvmpipe',MESA_LOADER_DRIVER_OVERRIDE='llvmpipe',__EGL_VENDOR_LIBRARY_FILENAMES='/usr/share/glvnd/egl_vendor.d/50_mesa.json',EGL_PLATFORM='surfaceless',LP_NUM_THREADS='2',DISPLAY='',WAYLAND_DISPLAY='',TMPDIR=str(scratch),XDG_CACHE_HOME=str(a.out/'cache'))
    if a.case:env['SL_SETTINGS_CASE']=a.case
    else:env.pop('SL_SETTINGS_CASE',None)
    args=['nice','-n','19',str(scratch/'settings-round3-render'),str(ROOT),str(a.out),str(a.width),str(a.height)]
    suffix='-'+a.case.replace('/','_') if a.case else ''
    (a.out/('command'+suffix+'.json')).write_text(json.dumps(args,indent=2)+'\n')
    with (a.out/('render'+suffix+'.log')).open('w') as log:r=subprocess.run(args,env=env,stdout=log,stderr=subprocess.STDOUT)
    print('Software fixture',r.returncode,';',len(list(a.out.glob('*.png'))),'PNGs')
    if r.returncode:print((a.out/('render'+suffix+'.log')).read_text()[-8000:])
    raise SystemExit(r.returncode)
if __name__=='__main__':main()
