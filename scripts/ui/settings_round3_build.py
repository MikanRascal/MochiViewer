#!/usr/bin/env python3
"""Owned standalone software fixture only; read cached SDK/libs, never configure/build a viewer."""
import argparse,hashlib,json,os,re,shlex,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
SCRATCH=Path('/home/bryan/.cache/slipstream-build-tmp/settings-round3/software')
REFERENCE=Path('/home/bryan/Documents/git/slipstream/agents/worktrees/gpu-timer-scopes')
BUILD=REFERENCE/'build-linux-x86_64'
def main():
    p=argparse.ArgumentParser();p.add_argument('--scratch',type=Path,default=SCRATCH,help='owned output directory (keep other rounds\' evidence)');global OUT;OUT=p.parse_args().scratch.resolve()
    OUT.mkdir(parents=True,exist_ok=True);os.setpriority(os.PRIO_PROCESS,0,19)
    ninja=(BUILD/'build.ninja').read_text()
    def rule(target):
        match=re.search(r'^build '+re.escape(target)+r':[^\n]*\n((?:  [^\n]*\n)+)',ninja,re.M);assert match,target
        return dict(re.findall(r'^  (\w+) = (.*)$',match[1],re.M))
    compile=rule('newview/CMakeFiles/newui_software_render.dir/__/rmluilab/rmluilab_software.cpp.o');link=rule('newview/newui_software_render')
    includes=shlex.split(compile['INCLUDES']);includes=[x.replace(str(REFERENCE/'indra'),str(ROOT/'indra')) for x in includes]
    defines=[x for x in shlex.split(compile['DEFINES']) if not x.startswith('-D_FORTIFY_SOURCE')]+['-DLL_LINUX=1','-DLL_RELEASE=1']
    units=[ROOT/'scripts/check/settings_round3_render.cpp',ROOT/'indra/newview/ssnewuikitstyle.cpp',BUILD/'_deps/rmlui-src/Backends/RmlUi_Renderer_GL3.cpp']
    commands=[];objects=[];env=dict(os.environ,TMPDIR=str(OUT))
    with (OUT/'build.log').open('w') as log:
        for i,source in enumerate(units):
            obj=OUT/f'fixture-{i}.o';objects.append(str(obj));command=['c++','-std=c++20','-O2','-g0','-fPIC','-pthread',*defines,*includes,'-I'+str(OUT/'states'),'-c',str(source),'-o',str(obj)]
            assert '/.claude/' not in ' '.join(command);commands.append(command)
            dependencies=[source]
            if i==0:dependencies+=list((ROOT/'indra/newview').glob('ssnewuisettings*.h'))+[ROOT/'indra/newview/ssnewuidropdown.h',ROOT/'indra/newview/ssnewuiwindowdocs.h',ROOT/'indra/newview/ssnewuiprefslayout.h',ROOT/'indra/newview/ssnewuiprefsview.h',ROOT/'indra/newview/ssnewuimetricsmodel.h',ROOT/'scripts/check/perf_page_passes.inc',ROOT/'indra/newview/ssnewuiprefscatalog.h',ROOT/'indra/newview/ssnewuiprefslayoutdata.h',ROOT/'indra/newview/ssnewuiprefsfeatures.h',ROOT/'indra/newview/ssnewuiprefsmodel.h',ROOT/'indra/newview/ssnewuiholds.h',ROOT/'indra/llcommon/llholdbackmodel.h']+[p for p in [OUT/'states/compact-states.inc'] if p.exists()]
            stamp=hashlib.sha256(json.dumps(command).encode()+b''.join(p.read_bytes() for p in dependencies)).hexdigest();record=obj.with_suffix('.sha256')
            if not obj.exists() or not record.exists() or record.read_text()!=stamp:
                subprocess.run(command,cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT,check=True);record.write_text(stamp)
        libraries=[str(BUILD/x) if not x.startswith(('/','-')) else x for x in shlex.split(link['LINK_LIBRARIES'])]
        command=['c++',*objects,*libraries,'-o',str(OUT/'settings-round3-render')];commands.append(command);subprocess.run(command,cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
    (OUT/'build-commands.json').write_text(json.dumps(commands,indent=2)+'\n')
    print('Standalone CPU fixture built:',OUT/'settings-round3-render')
if __name__=='__main__':main()
