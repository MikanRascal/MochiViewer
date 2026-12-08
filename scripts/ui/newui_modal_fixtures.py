#!/usr/bin/env python3
"""Inert fixtures of the new interface's modal surface (ssnewuiconfirm.cpp, model "confirm").

Reads the production document (SSNewUIConfirmDocs::kConfirmRml in indra/newview/ssnewuiconfirmdocs.h)
and evaluates its data bindings (data-if, data-for, data-class-*, data-attr-*, data-value, {{...}}) for
fixed scenes, so the renderer draws exactly the markup and styles the viewer loads, with fake-name data
and no live model. Scenes: modal alerts (OK / Cancel with "Don't show again", a text field, a long
message, a link's address), a non-modal alert, and the dialogs' cards (Save outfit, Save camera preset
new / replace, Set key binding). Output names start with "modal-" (the renderer's inert branch).
"""
import copy
import re
import xml.etree.ElementTree as ET
from pathlib import Path
from types import SimpleNamespace as NS


def document(root):
    source = (root / 'indra/newview/ssnewuiconfirmdocs.h').read_text()
    return re.search(r'kConfirmRml = R"rml\((.*?)\)rml";', source, re.S).group(1)


def evaluate(expr, scope):
    py = expr.replace('&&', ' and ').replace('||', ' or ')
    py = re.sub(r'!(?!=)', ' not ', py)
    py = re.sub(r'([A-Za-z_][\w.]*)\.size\b', r'len(\1)', py)
    return eval(py, {'len': len}, dict(scope))  # (fixed scenes written here, never outside input)


def text(value, scope):
    return re.sub(r'\{\{(.*?)\}\}', lambda m: str(evaluate(m.group(1), scope)), value) if value else value


def expand(element, scope):
    """Evaluates the bindings of element's children in place."""
    out = []
    for child in list(element):
        element.remove(child)
        loop = child.attrib.pop('data-for', None)
        items = [scope]
        if loop:
            names, array = loop.split(':')
            names = [n.strip() for n in names.split(',')]
            items = []
            for i, item in enumerate(evaluate(array.strip(), scope)):
                inner = dict(scope)
                inner[names[0]] = item
                inner['it_index'] = i
                if len(names) > 1:
                    inner[names[1]] = i
                items.append(inner)
        for inner in items:
            node = copy.deepcopy(child) if loop else child
            cond = node.attrib.pop('data-if', None)
            if cond is not None and not evaluate(cond, inner):
                if out:
                    out[-1].tail = (out[-1].tail or '') + (node.tail or '')
                continue
            for key in list(node.attrib):
                value = node.attrib[key]
                if key.startswith('data-class-'):
                    del node.attrib[key]
                    if evaluate(value, inner):
                        node.set('class', (node.get('class', '') + ' ' + key[len('data-class-'):]).strip())
                elif key.startswith('data-attr-'):
                    del node.attrib[key]
                    node.set(key[len('data-attr-'):], str(evaluate(value, inner)))
                elif key == 'data-value':
                    del node.attrib[key]
                    node.set('value', str(evaluate(value, inner)))
                elif key.startswith('data-'):
                    del node.attrib[key]
            node.text = text(node.text, inner)
            node.tail = text(node.tail, inner)
            expand(node, inner)
            out.append(node)
    for node in out:
        element.append(node)


def base(**over):
    s = dict(shown=True, blocking=True, title='', message='', web=False, fromWeb=False, host='', url='', copyLabel='Copy',
             segments=[], segment=0, fieldShown=False, password=False, text='', maxChars=254, placeholder='',
             choicesShown=False, choices=[], choice=0, choiceLabel='', toggleShown=False, toggleOn=False, toggleLabel='',
             buttons=[])
    s.update(over)
    s['paras'] = [p for p in s['message'].split('\n\n') if p]  # (as dirtyAll splits it)
    return s


def buttons(*labels, primary_last=True, off=()):
    n = len(labels)
    return [NS(label=label, primary=primary_last and i == n - 1, off=label in off, index=i) for i, label in enumerate(labels)]


SCENES = {
    # ConfirmQuit (okcancelignore): "Don't Quit", then Quit, the default, last
    'alert-quit': base(message='Are you sure you want to quit?', toggleShown=True, toggleLabel='Always choose this option',
                       buttons=buttons("Don't Quit", 'Quit')),
    # CreateLandmarkFolder: its label as the title, a text field
    'alert-field': base(title='Create folder', message='Enter folder name:', fieldShown=True, text='Weekend places',
                        buttons=buttons('Cancel', 'OK')),
    # a long message (it scrolls inside the card)
    'alert-long': base(title='Region restart', message=('The region you are in now is about to restart.\n\n'
                       'If you stay in this region you will be logged out. Teleport to another region now, or wait '
                       'at a safe place: objects you are sitting on are returned to their owners, and attachments '
                       'that are not saved may be lost.\n\nThe region owner gave this reason: scheduled maintenance '
                       'of the simulator hardware. The region is expected to be back within ten minutes.\n\n'
                       'Juniper Studio - Garden lantern and 14 other objects you rezzed here will be returned to your '
                       'Lost and Found folder.\n\n' * 2).strip(), buttons=buttons('Close')),
    # WebLaunchExternalTarget: the site, the address with Copy, "Don't show again"
    'alert-web': base(web=True, host='wiki.example.org', url='https://wiki.example.org/wiki/Mira_Vale_Weekend_Wardrobe?section=evening',
                      toggleShown=True, toggleLabel='Always choose this option', buttons=buttons('Cancel', 'OK')),
    # a non-modal alert (type alert): no catcher
    'alert-nonmodal': base(blocking=False, message='Do you really want to restart this region in 120 seconds?',
                           buttons=buttons('Cancel', 'OK')),
    # Save outfit as: the field, the folder list, Save off while the name is empty
    'saveoutfit': base(title='Save outfit', message="Save what I'm wearing as a new Outfit:", fieldShown=True,
                       text='Mira Vale - Weekend wardrobe (new)', choicesShown=True, choiceLabel='In folder:',
                       choices=['My Outfits', 'Casual', 'Casual > Summer', 'Evening collection', 'Mira Vale - Weekend wardrobe',
                                'Work', 'Work > Studio'], choice=3, buttons=buttons('Cancel', 'Save')),
    'saveoutfit-empty': base(title='Save outfit', message="Save what I'm wearing as a new Outfit:", fieldShown=True, text='', placeholder='Outfit name',
                             choicesShown=True, choiceLabel='In folder:', choices=['My Outfits', 'Casual', 'Evening collection'],
                             buttons=buttons('Cancel', 'Save', off=('Save',))),
    # Save camera preset: the segmented choice, a name (new) or the list (replace)
    'camerapreset-new': base(title='Save camera preset', segments=['Save as a new preset', 'Replace a preset'], segment=0,
                             fieldShown=True, placeholder='Preset name', text='Over the shoulder',
                             buttons=buttons('Cancel', 'Save')),
    'camerapreset-replace': base(title='Save camera preset', segments=['Save as a new preset', 'Replace a preset'], segment=1,
                                 choicesShown=True, choices=['Front View', 'Group View', 'Over the shoulder', 'Rear View', 'Studio low'],
                                 choice=2, buttons=buttons('Cancel', 'Save')),
    # Set key binding: the description, "Apply to all", Set Empty / Default / Cancel (no default)
    'keybind': base(message='Press a key to set your trigger.\nAllowed input: Mouse Buttons, Keyboard, Game Controller.',
                    toggleShown=True, toggleLabel='Apply to all',
                    buttons=buttons('Set Empty', 'Default', 'Cancel', primary_last=False)),
}


def generate(root, out, themes=('dark',), light_scenes=('alert-quit', 'saveoutfit')):
    raw = document(Path(root))
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    written = []
    for name, scope in SCENES.items():
        for theme in ('dark', 'light'):
            if theme == 'light' and name not in light_scenes:
                continue
            tree = ET.fromstring(raw)
            body = tree.find('body')
            expand(body, scope)
            for model in body.iter():
                model.attrib.pop('data-model', None)
            markup = ET.tostring(tree, encoding='unicode')
            # empty elements written open and closed (RmlUi keeps <input/> self-closed)
            markup = re.sub(r'<((?!input)\w+)([^<>]*?)\s*/>', r'<\1\2></\1>', markup)
            assert '{{' not in markup and 'data-' not in markup, name
            path = out / f'modal-{name}-{theme}.rml'
            path.write_text(markup)
            written.append(path)
    return written


if __name__ == '__main__':
    import sys
    for p in generate(Path(__file__).resolve().parents[2], Path(sys.argv[1])):
        print(p)
