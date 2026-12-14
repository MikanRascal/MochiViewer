"""Beacon diagnostics must instrument the first admitted GI frame."""
import subprocess,sys
NAME='rt-beacon-admission'
STAGE='source'
DESCRIPTION='current-recording beacon admission and attempted/admitted reflection counters'
GUARDS='first GI or split RT executes a normal kernel before diagnostic twins/address are ready'
def run(ctx,result):
 summaries=[]
 for fixture in ['rt_beacon_gate_checks.py','rt_select_count_checks.py']:
  r=subprocess.run([sys.executable,ctx.path('indra/newview/tests/'+fixture),ctx.path('.')],capture_output=True,text=True)
  if r.returncode:result.fail(r.stdout+r.stderr)
  else:summaries.append(r.stdout.strip())
 result.summary='; '.join(summaries)
