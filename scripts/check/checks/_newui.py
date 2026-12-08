"""Shared readers for the new interface's checks (#703, window framework).

Checks read a window's document, its view header and its controller through these, not through hand-written
string slicing, so a refactor of how a window is written changes this file, not every check that looks at it.

A window's controller handles its document's one event (design 5.3) in an event table: each handler is
`on("name", ...)` (ssparts::Events). Older windows dispatch in an if-chain, `name == "name"`; both are read.
"""
import re

DOCS = "indra/newview/ssnewuiwindowdocs.h"


def read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def code(text):
    """The text without // and /* */ comments; string, character and raw string literals are kept whole (a "//" in a
    URL is not a comment)."""
    out, i, n = [], 0, len(text)
    while i < n:
        ch = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            i = n if j < 0 else j + 2
        elif ch == "R" and text.startswith('R"', i) and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")):
            k = text.find("(", i + 2)
            end = text.find(")" + text[i + 2:k] + '"', k)
            j = n if k < 0 or end < 0 else end + len(text[i + 2:k]) + 2
            out.append(text[i:j])
            i = j
        elif ch in "\"'":
            j = i + 1
            while j < n and text[j] != ch and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def rml(text, const):
    """The raw-string document `const` (e.g. "kPeopleRml") in a header's text; "" if absent."""
    a = text.find(const + " = R\"rml(")
    b = text.find(")rml\";", a)
    return text[a:b] if a >= 0 and b > a else ""


def sent_events(doc, ev):
    """The names a document sends through its one event `ev`: ev('name', ...)."""
    return set(re.findall(r"\b%s\('(\w+)'" % re.escape(ev), doc))


def block(text, at):
    """The balanced {...} block starting at the first '{' at or after `at` (comments and strings skipped)."""
    i = text.find("{", at)
    if i < 0:
        return ""
    depth, j = 0, i
    while j < len(text):
        ch = text[j]
        if text.startswith("//", j):
            j = text.find("\n", j)
            if j < 0:
                break
            continue
        if ch == "R" and text.startswith('R"', j) and not (text[j - 1].isalnum() or text[j - 1] == "_"):
            k = text.find("(", j + 2)
            end = text.find(")" + text[j + 2:k] + '"', k)
            if k >= 0 and end >= 0:
                j = end + len(text[j + 2:k]) + 2
                continue
        if ch in "\"'":
            q = ch
            j += 1
            while j < len(text) and text[j] != q:
                j += 2 if text[j] == "\\" else 1
        elif ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return text[i:j + 1]
        j += 1
    return text[i:]


def class_body(text, cls):
    """The body of `class cls` in a controller's text."""
    m = re.search(r"\bclass\s+%s\b[^;{]*\{" % re.escape(cls), text)
    return block(text, m.start()) if m else ""


def window(ctx, path, cls):
    """The controller class `cls` in the file `path`, comments stripped (code())."""
    return class_body(code(read(ctx, path)), cls)


def on_event(cls_text):
    """The body of the window's if-chain dispatcher, `void onEvent(...)` ("" for an event table)."""
    m = re.search(r"\bvoid\s+onEvent\s*\(", cls_text)
    return block(cls_text, m.end()) if m else ""


def handled_events(cls_text):
    """The names a window's controller handles: its event table's on("name") / onLeft("name") and its onEvent's name == "name"."""
    return set(re.findall(r'\bon(?:Left)?\(\s*"(\w+)"', cls_text)) | set(re.findall(r'\bname\s*==\s*"(\w+)"', on_event(cls_text)))


def handler(cls_text, name):
    """The code that handles event `name`: the lambda of on("name", ...) or the branch of name == "name"."""
    m = re.search(r'\bon(?:Left)?\(\s*"%s"' % re.escape(name), cls_text)
    if not m:
        chain = on_event(cls_text)
        m = re.search(r'\bname\s*==\s*"%s"\s*\)' % re.escape(name), chain)
        if not m:
            return ""
        cls_text = chain
    brace, semi = cls_text.find("{", m.end()), cls_text.find(";", m.end())
    if brace < 0 or 0 <= semi < brace:  # a one-statement branch without braces: to its semicolon
        return cls_text[m.start():semi + 1]
    return cls_text[m.start():brace] + block(cls_text, brace)
