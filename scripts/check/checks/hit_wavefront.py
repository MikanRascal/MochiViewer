"""Shared hit program and bounded material bins, without a Vulkan device."""
import subprocess
import sys
NAME='hit-wavefront'
STAGE='source'
DESCRIPTION='one runtime GI/reflection hit wavefront: bin bounds, indirect coverage and kept-prefix isolation'
GUARDS='duplicated hit pipelines, bin/list overrun, shared-arena overwrite, lost stereo views'
def run(ctx,result):
    summaries=[]
    for fixture,args in [('hit_wavefront_checks.py',[]),('hit_wave_sync_checks.py',[]),
                         ('hit_wave_frame_checks.py',['--case','poison']),
                         ('hit_wave_frame_checks.py',['--case','large']),
                         ('gi_prep_parity_checks.py',[]),
                         ('hit_bin_append_checks.py',[])]:
        r=subprocess.run([sys.executable,ctx.path('indra/newview/tests/'+fixture),ctx.path('.'),*args],capture_output=True,text=True)
        if r.returncode: result.fail(r.stdout+r.stderr)
        else: summaries.append(r.stdout.strip())
    result.summary='; '.join(summaries)
