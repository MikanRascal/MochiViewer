"""Run the canonical actual-source fixture, including all nine admission paths.

The former proposed-source rewrite is retired: no production code is modified or
rewritten for this test. The source check extracts the applied implementation.
"""
import os
from pathlib import Path

root = Path(__file__).resolve().parents[1]
os.execvp('python3', ['python3', '-I', '-u', '-X', 'cpu_count=1',
                     str(root / 'scripts/check/run.py'), '--root', str(root),
                     '--only', 'http-completion-lane'])
