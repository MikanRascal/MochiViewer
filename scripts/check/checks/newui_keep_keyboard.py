"""Settings' search field keeps the keyboard while its results come in (new interface, native Settings window).

The native Settings window drives hidden classic Preferences floaters (ssnewuiprefsadapter.cpp). Their onOpen is
written for a floater the user just opened and focuses one of its lines (LLFloaterReportBug::onOpen: its summary;
LLFloaterPreference::onOpen: its filter). The first results page of a search constructs the meta floaters whose
rows it lists (Report a problem among them), so the hidden summary line took the keyboard from the input view; the
input view's onFocusLost blurred the search field, and every letter after the first went nowhere until the field
was clicked again. Classic work done out of sight now runs inside SSNewUIKeepKeyboard (ssnewui.h): the field stays
focused (caret, selection, IME state) and the keyboard comes back to the input view when the work ends.

Source rules:
  FENCE    ssnewui.h declares SSNewUIKeepKeyboard; the input view's onFocusLost asks SSNewUIKeepKeyboard::deferBlur()
           before it lets the field go; the destructor gives the keyboard back to the input view.
  SYNC     the Settings window's sync() holds one before syncPage (every results page, refresh and list preparation).
  OPENS    every SSNewUIPrefsSession function of the adapter that calls a hidden floater's onOpen (directly or through
           beginProxy) holds one before the first call: they also run from event callbacks, outside sync.
  FIELD    the search input is not inside an element the Settings controller or the window framework rebuilds
           (SetInnerRML), nor under a data-for (which re-creates its elements): a live search never replaces the
           element being typed in.
"""
import re

from checks import _newui

NAME = 'newui-keep-keyboard'
STAGE = 'source'
DESCRIPTION = "Settings' search keeps its focus: hidden classic floaters never take the keyboard; the field is never rebuilt"
GUARDS = ('Settings search losing focus after the first letter (2026-12: the first results page constructed the hidden '
          'Report a problem floater, whose onOpen focused its summary line and blurred the native field).')

HEADER = 'indra/newview/ssnewui.h'
INPUT = 'indra/newview/ssnewui.cpp'
PREFS = 'indra/newview/ssnewuiprefs.cpp'
ADAPTER = 'indra/newview/ssnewuiprefsadapter.cpp'
PANELS = 'indra/newview/ssnewuisettingspanels.cpp'
FRAMEWORK = 'indra/newview/ssnewuiwindow.cpp'
FIELD_ID = 'prefsSearch'
VOID_TAGS = {'input', 'br', 'img', 'hr', 'meta', 'link'}


def ancestors(doc, field_id):
    """The open elements (tag, attributes) around the element with id `field_id`, outermost first; None if absent."""
    stack = []
    for m in re.finditer(r'<(/?)([A-Za-z][\w-]*)((?:[^>"\']|"[^"]*"|\'[^\']*\')*?)(/?)>', doc):
        closing, tag, attrs, self_closing = m.group(1), m.group(2).lower(), m.group(3), m.group(4)
        if closing:
            while stack and stack[-1][0] != tag:
                stack.pop()
            if stack:
                stack.pop()
            continue
        if re.search(r'\bid="%s"' % re.escape(field_id), attrs):
            return list(stack)
        if not self_closing and tag not in VOID_TAGS:
            stack.append((tag, attrs))
    return None


def run(ctx, result):
    header = _newui.code(_newui.read(ctx, HEADER))
    view = _newui.code(_newui.read(ctx, INPUT))
    prefs = _newui.code(_newui.read(ctx, PREFS))
    adapter = _newui.code(_newui.read(ctx, ADAPTER))

    # FENCE
    if not re.search(r'\bclass\s+SSNewUIKeepKeyboard\b', header) or 'static bool deferBlur()' not in header:
        result.fail('ssnewui.h: SSNewUIKeepKeyboard (with deferBlur) is gone')
    lost = _newui.block(view, view.find('void onFocusLost() override')) if 'void onFocusLost() override' in view else ''
    defer, leave = lost.find('SSNewUIKeepKeyboard::deferBlur()'), lost.find('leaveField(')
    if not lost or defer < 0 or (leave >= 0 and leave < defer):
        result.fail("ssnewui.cpp: the input view's onFocusLost must ask SSNewUIKeepKeyboard::deferBlur() before it "
                    'lets the field go (leaveField)')
    dtor = view.find('SSNewUIKeepKeyboard::~SSNewUIKeepKeyboard()')
    if dtor < 0 or 'setKeyboardFocus(s->input)' not in _newui.block(view, dtor):
        result.fail('ssnewui.cpp: ~SSNewUIKeepKeyboard must give the keyboard back to the input view')

    # SYNC
    window = _newui.class_body(prefs, 'PreferencesWindow')
    at = window.find('bool sync(F64 now) override')
    sync = _newui.block(window, at) if at >= 0 else ''
    keep, page = sync.find('SSNewUIKeepKeyboard'), sync.find('syncPage(')
    if keep < 0 or page < 0 or keep > page:
        result.fail('ssnewuiprefs.cpp: PreferencesWindow::sync must hold an SSNewUIKeepKeyboard before syncPage')

    # OPENS
    opens = 0
    covered = []   # [begin, end) of the fenced functions' bodies
    for m in re.finditer(r'\bSSNewUIPrefsSession::(\w+)\s*\([^;{]*\)\s*(?:const\s*)?\{', adapter):
        body = _newui.block(adapter, m.start())
        calls = [i for i in (body.find('onOpen('), body.find('beginProxy(')) if i >= 0]
        if not calls:
            continue
        opens += 1
        brace = adapter.find('{', m.start())
        covered.append((brace, brace + len(body)))
        guard = body.find('SSNewUIKeepKeyboard')
        if guard < 0 or guard > min(calls):
            result.fail('ssnewuiprefsadapter.cpp: SSNewUIPrefsSession::%s opens a hidden floater (onOpen) without an '
                        'SSNewUIKeepKeyboard before it' % m.group(1))
    # every onOpen is inside one of those functions, or the beginProxy helper they call
    for m in re.finditer(r'\bonOpen\(', adapter):
        line = adapter[adapter.rfind('\n', 0, m.start()) + 1:adapter.find('\n', m.start())]
        if 'beginProxy' in line:
            continue
        if not any(begin < m.start() < end for begin, end in covered):
            result.fail('ssnewuiprefsadapter.cpp: an onOpen call outside an SSNewUIPrefsSession function: '
                        + line.strip())
    if opens < 3:
        result.fail('ssnewuiprefsadapter.cpp: expected begin, activate and presetLoader to open hidden floaters '
                    '(found %d); update this check if the adapter changed' % opens)

    # FIELD
    doc = _newui.rml(_newui.read(ctx, _newui.DOCS), 'kPrefsRml')
    around = ancestors(doc, FIELD_ID) if doc else None
    if around is None:
        result.fail('ssnewuiwindowdocs.h: kPrefsRml has no #%s input' % FIELD_ID)
        around = []
    rebuilders = {rel: _newui.code(_newui.read(ctx, rel)) for rel in (PREFS, PANELS, FRAMEWORK)}
    for tag, attrs in around:
        if 'data-for' in attrs:
            result.fail('kPrefsRml: #%s is under a data-for <%s>: a model change re-creates the field' % (FIELD_ID, tag))
        names = [tag] if tag in ('whead',) else []
        m = re.search(r'\bid="([^"]+)"', attrs)
        if m:
            names.append(m.group(1))
        for name in names:
            for rel, text in rebuilders.items():
                for line in text.splitlines():
                    if 'SetInnerRML' in line and '"%s"' % name in line:
                        result.fail('%s rebuilds "%s", which holds the search field: %s' % (rel, name, line.strip()))
                if rel == PREFS and '"%s"' % name in text:
                    result.fail('ssnewuiprefs.cpp touches "%s", which holds the search field: keep the field out of '
                                'anything the controller rewrites' % name)
    result.summary = ('search field kept focused: %d hidden-floater openers fenced, sync fenced, %d ancestors never '
                      'rebuilt' % (opens, len(around)))
