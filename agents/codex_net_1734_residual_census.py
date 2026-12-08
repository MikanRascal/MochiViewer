"""Read-only lexical LLAdmission candidate census; not a C++/AST/type checker."""
from pathlib import Path
import re
import subprocess
import sys
import os
import argparse
os.setpriority(os.PRIO_PROCESS, 0, 19)
root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--revision", default="HEAD", help="Committed source revision to inspect (default HEAD)")
args = parser.parse_args()
pinned = args.revision
def git(*args):
    return subprocess.run(["git", *args], cwd=root, capture_output=True, text=True, check=True, timeout=5).stdout.strip()
pinned = git("rev-parse", "--verify", pinned + "^{commit}")
comment_string = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
def mask(text):
    return comment_string.sub(lambda m: ''.join('\n' if c == '\n' else ' ' for c in m[0]), text)
# Read immutable Git objects, never working-tree edits.
paths = [Path(name) for name in git("ls-tree", "-r", "--name-only", pinned, "indra").splitlines()
         if Path(name).suffix in {".h", ".cpp"}]
objects = ''.join(pinned + ":" + str(path) + "\n" for path in paths).encode()
blobs = subprocess.run(["git", "cat-file", "--batch"], cwd=root, input=objects,
                       capture_output=True, check=True, timeout=30).stdout
sources = {}
cursor = 0
for path in paths:
    end = blobs.index(b"\n", cursor)
    oid, kind, size = blobs[cursor:end].split()
    if kind != b"blob": raise RuntimeError("Unexpected non-blob source")
    cursor = end + 1
    length = int(size)
    sources[root / path] = mask(blobs[cursor:cursor + length].decode(errors="replace"))
    cursor += length + 1
returns = re.compile(r'\bLLAdmission\s+([A-Za-z_][\w:]*)\s*\(')
names = {m[1].split('::')[-1] for text in sources.values() for m in returns.finditer(text)} - {"admitted", "refused"}
call = re.compile(r'\b(' + '|'.join(sorted(map(re.escape, names), key=len, reverse=True)) + r')\s*\(')
rows = []
counts = {"declaration_or_definition": 0, "used_expression": 0, "generic_get_other_receiver": 0, "candidate": 0}
for path, text in sources.items():
    for match in call.finditer(text):
        start = match.start()
        boundary = max(text.rfind(c, 0, start) for c in ';{}') + 1
        prefix = text[boundary:start]
        if match[1] == 'get' and not re.search(r'LLExperienceCache\s*::\s*(?:instance|getInstance)\s*\(\s*\)\s*(?:\.|->)\s*$', prefix):
            counts['generic_get_other_receiver'] += 1
            continue
        opening = text.index('(', match.start())
        level = 1
        end = opening + 1
        while end < len(text) and level:
            level += (text[end] == '(') - (text[end] == ')')
            end += 1
        tail = text[end:].lstrip()
        # Declarations/definitions are separately counted; this intentionally
        # recognizes only the repository's ordinary trailing qualifiers.
        after_qualifiers = re.sub(r'^(?:(?:const|noexcept|override|final)\s*)*', '', tail)
        definition = after_qualifiers.startswith('{')
        declaration = bool(re.search(r'\b(?:LLAdmission|void|bool|const\s+LLSD\s*&|LLUUID)\s+(?:\w+::)*$', prefix))
        if definition or declaration:
            counts['declaration_or_definition'] += 1
            continue
        # A returned, assigned, or enclosing-call argument is consumed lexically.
        # This says nothing about the caller's later semantic handling.
        nesting = prefix.count('(') - prefix.count(')')
        if nesting > 0 or re.search(r'\b(?:return|co_return)\b|(?<![=!<>])=(?!=)', prefix):
            counts['used_expression'] += 1
            continue
        counts['candidate'] += 1
        line = text.count('\n', 0, start) + 1
        context = ' '.join((prefix + text[match.start():min(end, match.start()+200)]).split())
        rows.append((str(path.relative_to(root)), str(line), match[1], context[:220]))
print('SOURCE\t' + pinned)
print('METHOD\tlexical masking/name inventory/parenthesis context; no AST or overload proof')
print('COUNTS\t' + repr(dict(counts, derived_LLAdmission_names=len(names))))
print('FILE\tLINE\tNAME\tMASKED_STATEMENT')
for row in rows:
    print('\t'.join(row))
