"""Prevent selected-source tests from proving a declaration's unrelated neighbour."""
from checks._admission_fixture import body

NAME = "admission-extraction"
STAGE = "source"
DESCRIPTION = "selected-source extraction skips forward declarations, comments and quoted braces"
GUARDS = "A fixture runs a different function after matching a forward declaration."


def run(ctx, result):
    del ctx
    marker = "void selected("
    source = '''// void selected() { fake(); }
void selected(int value);
void unrelated() { wrong(); }
void selected(int value) { char opening = '{'; char closing = '}'; right(value); }
'''
    selected = body(source, marker)
    assert "right(value)" in selected and "wrong()" not in selected and "fake()" not in selected
    try:
        body("void absent();\nvoid unrelated() { wrong(); }", "void absent(")
    except ValueError:
        pass
    else:
        result.fail("a declaration without a definition selected another function")
    complete = body('void guarded() try { go(); } catch (...) { fail(); }\nvoid later() {}', "void guarded(")
    assert "fail()" in complete and "later()" not in complete
    assert body("class Owner { int value; void member(); };", "class Owner").endswith("}")
    result.summary = "forward declaration, absent definition, commented signature, character braces, try/catch and class boundary"

    assert body(" noexcept { active(); }", "").endswith("{ active(); }")
