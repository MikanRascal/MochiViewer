"""Actual category-wear producer commits loading phases only after admission."""
from pathlib import Path
from checks._admission_fixture import body,header,execute
NAME='appearance-wear-admission'
STAGE='source'
DESCRIPTION='actual wear source retains one original category/callback on Busy without pre-admission phases'
GUARDS='False loading/completion phases, dropped library copy or rerequest after acceptance/uncertain response.'
def run(ctx,result):
    # The typed category source supersedes the former one-slot void adapter.
    # Compile actual source/API/phase/receipt bodies with the canonical fixture.
    from checks.appearance_mutation_source import fixture
    execute(ctx,result,fixture(ctx.root),'appearance-wear')
    result.summary='actual typed category source: callback borrowed on refusal, read-failure hold, original UUID/graph through phase adoption and Busy, terminal COF receipt only, no destructor continuation'
