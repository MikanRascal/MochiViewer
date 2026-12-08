"""Actual bounded marketplace producer and nested receipt state machine."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = 'marketplace-source-admission'
STAGE = 'source'
DESCRIPTION = 'marketplace source: whole-selection ownership, nested accepted prefixes, bounded UDP receipt tokens'
GUARDS = 'Lost nested category/copy refusal, accepted-prefix replay, optimistic void move admission and stale callbacks.'


def run(ctx, result):
    root = Path(ctx.root); base = root/'indra/newview'
    source = (root/'scripts/check/marketplace_source_admission_fixture.cpp.in').read_text()
    production = (base/'llinventoryfunctions.cpp').read_text()
    callbacks = (base/'llviewerinventory.h').read_text()
    declarations = (base/'llinventoryfunctions.h').read_text()
    def declaration(marker):
        start = declarations.index(marker)
        return declarations[start:declarations.index(';', start)+1]
    if 'LLAdmission tryValidateMarketplaceListings(' not in declarations:
        result.fail('required functions-owner typed validator header dependency is not imported; root coupling is prepared, not standalone integration-ready')
        return
    parts = {
        'ADMISSION': header(root/'indra/llcommon/lladmission.h'),
        'CALLBACK_BASE': body(callbacks, 'class LLInventoryCallback :')+';',
        'CALLBACK_FUNCTION': body(callbacks, 'class LLBoostFuncInventoryCallback:')+';',
        'VALIDATOR_CONTRACT': declaration('LLAdmission tryValidateMarketplaceListings('),
        'MARKETPLACE_CONTRACT': declaration('LLAdmission try_move_items_to_marketplacelistings('),
        'PRODUCTION': body(production, 'namespace MarketplaceSource'),
        'API': body(production, 'LLAdmission try_move_items_to_marketplacelistings('),
        'WRAPPERS': '\n'.join(body(production, marker) for marker in (
            'bool move_item_to_marketplacelistings(', 'bool move_folder_to_marketplacelistings(')),
    }
    for name, value in parts.items(): source=source.replace('@'+name+'@', value)
    execute(ctx,result,source,'marketplace',('-Wno-unused-parameter',))
    result.summary = 'actual public declarations and marketplace controller: copy/UDP/validator accepted-prefix retention, weak selection/root receipts, no uncertain replay, bounded payload and tokens'
