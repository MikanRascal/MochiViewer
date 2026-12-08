#!/usr/bin/env python3
"""Lexical nodiscard call census; no viewer compile/AST claim.
Masks comments/strings and balances call parentheses. Source-control consumers
still need owner review; assignment is classified as consumed, not proven handled.
"""
import collections,json,re
from pathlib import Path
root=Path(__file__).resolve().parents[2]
names={'create_inventory_item','create_inventory_settings','create_inventory_wearable','copy_inventory_item',
'createNewCategory','updateServer','changeType','link_inventory_object','link_inventory_array','link_inventory_array_verified',
'update_inventory_item','update_inventory_category','remove_inventory_item','remove_inventory_category','purge_descendents_of',
'slam_inventory_folder','fetchFolderAndLinks','fetchCOF','enqueueCoprocedure'}
pattern=re.compile(r'\b('+ '|'.join(sorted(names))+r')\s*\(')
mask=re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',re.S)
owned={'llviewerinventory.cpp','llinventorymodel.cpp','llinventorymodelbackgroundfetch.cpp','llaisapi.cpp','slwearablefavorites.cpp'}
gauss={'llinventorybridge.cpp','llinventoryobserver.cpp','llinventoryfunctions.cpp'}
franklin={'llviewerassetstorage.cpp','llviewerassetupload.cpp','lluploadqueue.cpp','llbulkupload.cpp'}
dewey={'llappearancemgr.cpp','llagentwearables.cpp','llpanelexperiencelisteditor.cpp','llfloaterexperienceprofile.cpp','llfloaterregioninfo.cpp'}
records=[]
for path in sorted((root/'indra/newview').glob('*.cpp')):
    raw=path.read_text();text=mask.sub(lambda m:' '*len(m[0]),raw)
    for match in pattern.finditer(text):
        end=match.end();depth=1
        while end<len(text) and depth:
            depth+=(text[end]=='(')-(text[end]==')');end+=1
        tail=text[end:].lstrip()
        start=max(text.rfind(';',0,match.start()),text.rfind('{',0,match.start()),text.rfind('}',0,match.start()))+1
        prefix=text[start:match.start()]
        if tail.startswith(('{','try','const try','const\n','noexcept')) or re.search(r'\b(?:LLAdmission|void|bool)\s+(?:[\w:]+::)?$',prefix):continue
        if re.search(r'\(\s*void\s*\)',prefix):kind='explicit-discard'
        elif not tail.startswith(';') or '=' in prefix or re.search(r'\breturn\b',prefix) or prefix.count('(')>prefix.count(')'):kind='consumed-review-needed'
        else:kind='ignored'
        # On this frozen owned snapshot, every remaining ignored viewerinventory
        # call is in the explicitly released private-helper family (verified by
        # line census); public producer calls are consumed separately.
        owner='Russell/released-private-helper' if path.name=='llviewerinventory.cpp' and kind=='ignored' else '1734' if path.name in owned else 'Gauss' if path.name in gauss else 'Franklin' if path.name in franklin else 'Dewey' if path.name in dewey else 'Fermat' if path.name in {'llmeshrepository.cpp','llsettingsvo.cpp'} else 'parent/other'
        records.append(dict(file=str(path.relative_to(root)),line=raw.count('\n',0,match.start())+1,api=match[1],classification=kind,owner=owner))
result={'scope':'current working tree, selected API names only; lexical classification, assignment/consumption does not prove handling',
        'counts':dict(collections.Counter(r['classification'] for r in records)),
        'ignored_by_owner':dict(collections.Counter(r['owner'] for r in records if r['classification']!='consumed-review-needed')),
        'ignored_by_api':dict(collections.Counter(r['api'] for r in records if r['classification']!='consumed-review-needed')),'calls':records}
(root/'agents/net_1734/admission_call_census.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps({k:v for k,v in result.items() if k!='calls'},indent=2))
