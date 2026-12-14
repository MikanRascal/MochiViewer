#!/usr/bin/env python3
"""Execute only the authorised existing standalone renderer, with owned outputs/cache."""
import argparse,json,os,shutil,subprocess
from pathlib import Path

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rml-dir',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--width',type=int,default=1920);p.add_argument('--height',type=int,default=1080);a=p.parse_args()
    a.out=a.out.resolve();a.rml_dir=a.rml_dir.resolve()
    assert '/.claude/' not in str(a.out) and '/worktrees/gpu-timer-scopes/' not in str(a.out)
    assert (a.width,a.height) in ((1920,1080),(3840,2160))
    files=sorted(a.rml_dir.glob('*.rml'));assert 0<len(files)<=128 and sum(f.stat().st_size for f in files)<16*1024*1024
    a.out.mkdir(parents=True,exist_ok=True);staging=a.out/'rml-input';staging.mkdir(exist_ok=True)
    for old in staging.glob('*.rml'):old.unlink()
    index={}
    for i,f in enumerate(files):
        name=f'prefs-mock-{i:03d}';shutil.copyfile(f,staging/(name+'.rml'));index[name]=f.stem
    reference=Path('/home/bryan/Documents/git/slipstream/agents/worktrees/gpu-timer-scopes')
    env=dict(os.environ,SL_PREFS_MOCKUPS=str(staging),LIBGL_ALWAYS_SOFTWARE='1',GALLIUM_DRIVER='llvmpipe',MESA_LOADER_DRIVER_OVERRIDE='llvmpipe',__EGL_VENDOR_LIBRARY_FILENAMES='/usr/share/glvnd/egl_vendor.d/50_mesa.json',EGL_PLATFORM='surfaceless',LP_NUM_THREADS='2',DISPLAY='',WAYLAND_DISPLAY='',XDG_CACHE_HOME=str(a.out/'cache'),TMPDIR='/home/bryan/.cache/slipstream-build-tmp')
    env.pop('SL_CAMERA_FIXTURES',None)
    args=['nice','-n','19',str(reference/'build-linux-x86_64/newview/newui_software_render'),str(reference),'/home/bryan/.cache/slipstream-build-tmp/newui-round3-icons',str(a.out),str(a.width),str(a.height)]
    with (a.out/'render.log').open('w') as log:subprocess.run(args,env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
    for key,name in index.items():
        source=a.out/f'{key}_{a.width}x{a.height}_1.png';assert source.exists();source.replace(a.out/(name+'.png'))
    (a.out/'render-command.json').write_text(json.dumps(dict(argv=args,inputs=index,mode='existing executable read-only; pre-themed inert documents; llvmpipe'),indent=2)+'\n')
    print('Read-only software render PASS:',len(files),a.width,a.height,a.out)
if __name__=='__main__':main()
