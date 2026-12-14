#!/usr/bin/env python3
"""Inert fixtures of the outfit windows (#703, decision 22; ssnewuioutfits.cpp, models "outfits" and "outfitedit").

Reads the production documents (kOutfitsRml, kOutfitEditorRml in indra/newview/ssnewuiwindowdocs.h) and the kit's
window frame templates, and evaluates their data bindings for fixed scenes with newui_modal_fixtures.expand (the bound
styles too), so the renderer draws exactly the markup and styles the viewer loads, with made-up names and no live
model. The rows are laid out as the controller lays them (22 dp rows, 28 dp group lines, 14 dp a tree level).
Scenes: the chooser on Outfits and on Wearing, floating and docked at the right edge, an outfit changed since it was
put on, no saved outfit worn; Edit outfit with its three sections. Output names start with "outfits-" (the
renderer's inert branch places the window as the framework does).
"""
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from types import SimpleNamespace as NS

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from newui_modal_fixtures import expand  # noqa: E402
from weather_fixtures import frame  # noqa: E402

ICONS = ["NewUI_Search_Icon", "NewUI_Close_Icon", "NewUI_More_Icon", "Inv_FolderOpen", "Inv_FolderClosed", "Inv_LookFolderClosed",
         "Inv_BodyShape", "Inv_Skin", "Inv_Hair", "Inv_Eye", "Inv_Shirt", "Inv_Pants", "Inv_Shoe", "Inv_Jacket", "Inv_Object",
         "Inv_Alpha", "Inv_Tattoo", "Inv_Socks", "Inv_Gloves"]


class N(float):
    """A bound number: joined to a string as RmlUi joins it ('14' + 'dp')."""

    def _s(self):
        return str(int(self)) if float(self).is_integer() else '%g' % float(self)

    def __add__(self, o):
        return self._s() + o if isinstance(o, str) else N(float(self) + o)

    def __radd__(self, o):
        return o + self._s() if isinstance(o, str) else N(o + float(self))

    def __str__(self):
        return self._s()


def document(root, name):
    source = (root / 'indra/newview/ssnewuiwindowdocs.h').read_text()
    return re.search(name + r' = R"rml\((.*?)\)rml";', source, re.S).group(1)


def row(label='', word='', meta='', act1='', act2='', deco='none', twist='', indent=0, header=False, tree=False, selected=False, tip=''):
    return dict(label=label, word=word, meta=meta, act1=act1, act2=act2, deco=deco, twist=twist, indent=N(indent), header=header,
                tree=tree, selected=selected, tip=tip, id=label, used=True)


def placed(rows):
    """Tops as ListView::fill lays them: 28 dp a group's line, 22 a row."""
    top, out = 0.0, []
    for r in rows:
        r = dict(r)
        r['top'] = N(top)
        top += 28.0 if r['header'] else 22.0
        out.append(NS(**r))
    return out


def tree(base='Weekend wardrobe', changed=False, selected=''):
    def outfit(name, depth):
        word = ('worn, changed' if changed else 'worn') if name == base else ''
        return row(name, word=word, deco='llimage(Inv_LookFolderClosed)', indent=depth * 14, tree=True, selected=name == selected,
                   tip='Click to wear %s in place of what you wear' % name)

    def folder(name, depth, open_=True):
        return row(name, deco='llimage(Inv_FolderOpen)' if open_ else 'llimage(Inv_FolderClosed)', twist='open' if open_ else 'closed',
                   indent=depth * 14, tree=True, selected=name == selected)
    return [folder('Casual', 0), folder('Summer', 1), outfit('Linen set', 2), outfit('Seaside evening', 2), outfit('Beach day', 1),
            outfit('Weekend wardrobe', 1), folder('Events', 0), outfit('Ballroom gown', 1), outfit('Gala night, the long version with the cape', 1),
            folder('Work', 0, False), outfit('Mira Vale - Indigo jacket', 0), outfit('Rainy day', 0), outfit('Zebra party', 0)]


def wearing(selected='', edit=False):
    def thing(name, where, icon, act, sel=False):
        return row(name, meta=where, act1=act, act2='Edit' if edit else '', deco='llimage(%s)' % icon, selected=sel or name == selected,
                   tip=('Worn on ' if act == 'Detach' else 'Worn as ') + where)
    out = [row('Body parts', word=N(4), header=True),
           thing('Juniper Studio - Shape 3', 'Shape', 'Inv_BodyShape', ''), thing('Juniper Studio - Skin tone 2', 'Skin', 'Inv_Skin', ''),
           thing('Mira Vale - Hair base', 'Hair', 'Inv_Hair', ''), thing('Mira Vale - Eyes, grey', 'Eyes', 'Inv_Eye', ''),
           row('Clothing', word=N(4), header=True),
           thing('Mira Vale - Linen shirt', 'Shirt', 'Inv_Shirt', 'Take off'), thing('Mira Vale - Indigo jacket', 'Jacket', 'Inv_Jacket', 'Take off'),
           thing('Mira Vale - Walking trousers', 'Pants', 'Inv_Pants', 'Take off'), thing('Mira Vale - Walking boots', 'Shoes', 'Inv_Shoe', 'Take off'),
           row('Attachments', word=N(5), header=True),
           thing('Juniper Studio - Mesh body', 'Avatar Center', 'Inv_Object', 'Detach'), thing('Mira Vale - Silver necklace', 'Chest', 'Inv_Object', 'Detach'),
           thing('Juniper Studio - Mesh head', 'Head', 'Inv_Object', 'Detach'), thing('Garden lantern', 'Left Hand', 'Inv_Object', 'Detach'),
           thing('AO controller HUD', 'Top Right', 'Inv_Object', 'Detach')]
    if edit:
        out += [row('Temporary attachments', word=N(1), header=True), thing('Right Hand', 'Right Hand', 'Inv_Object', 'Detach')]
    return out


def addable(selected=''):
    def item(name, where, icon, add=True):
        return row(name, meta=where, act1='Wear', act2='Add' if add else '', deco='llimage(%s)' % icon, selected=name == selected,
                   tip='Wear it, or add it to what you wear' if add else 'Wear it in place of your ' + where)
    return [item('Juniper Studio - Cardigan, oat', 'Jacket', 'Inv_Jacket'), item('Juniper Studio - Rain jacket', 'Jacket', 'Inv_Jacket'),
            item('Mira Vale - Gloves, leather', 'Gloves', 'Inv_Gloves'), item('Mira Vale - Pleated skirt', 'Skirt', 'Inv_Pants'),
            item('Mira Vale - Socks, wool', 'Socks', 'Inv_Socks'), item('Mira Vale - Summer dress', 'Shirt', 'Inv_Shirt'),
            item('Mira Vale - T-shirt, white', 'Shirt', 'Inv_Shirt'), item('Mira Vale - Tank top', 'Undershirt', 'Inv_Shirt'),
            item('Mira Vale - Trainers', 'Shoes', 'Inv_Shoe'), item('Mira Vale - Wellingtons', 'Shoes', 'Inv_Shoe'),
            item('Studio alpha, feet', 'Alpha', 'Inv_Alpha'), item('Studio tattoo, freckles', 'Tattoo', 'Inv_Tattoo')]


def save(base, changed):
    if not base:
        return dict(saveOn=False, saveTip='You are not wearing a saved outfit: save it as a new one', asNewOn=True,
                    asNewTip='Save what you are wearing as a new outfit')
    return dict(saveOn=changed, saveTip=('Save what you are wearing into ' if changed else 'Nothing changed since you put on ') + base,
                asNewOn=True, asNewTip='Save what you are wearing as a new outfit')


def chooser(view, base='Weekend wardrobe', changed=False, selected='', filt=''):
    rows = tree(base, changed, selected) if view == 0 else wearing(selected)
    s = dict(views=['Outfits', 'Wearing'], view=view, filter=filt, filterHint=['Search outfits', 'Search what you wear'][view],
             rows=placed(rows), count=len(rows), emptyText='', thumbTop=N(0), thumbH=N(78 if view == 1 else 0),
             title='Appearance', active=True)
    s.update(save(base, changed))
    return s


def editor(changed=True, base='Weekend wardrobe'):
    lib = tree(base, changed, 'Weekend wardrobe')
    for r in lib:
        r['tip'] = r['tip']
    worn = wearing('Mira Vale - Indigo jacket', edit=True)
    add = addable('Mira Vale - Gloves, leather')
    s = dict(libRows=placed(lib), libCount=len(lib), libThumbTop=N(0), libThumbH=N(0), libFilter='', libEmpty='',
             wornRows=placed(worn), wornCount=len(worn), wornThumbTop=N(0), wornThumbH=N(0),
             addRows=placed(add), addCount=len(add), addThumbTop=N(0), addThumbH=N(0), addFilter='', addEmpty='',
             addStatus='12 found', curName=base or 'Unsaved outfit', curState='changed' if changed else 'saved',
             undoOn=changed and bool(base), counts='Clothing layers 4 of 60  ·  Attachments 5 of 38', title='Edit outfit', active=True)
    s.update(save(base, changed))
    return s


# name: (document, scope, placement: x, y, w, h, minw, minh, dock)
SCENES = {
    'chooser-outfits': ('kOutfitsRml', chooser(0, selected='Beach day'), (-12, 56, 320, 480, 280, 260, '')),
    'chooser-outfits-docked': ('kOutfitsRml', chooser(0), (0, 40, 320, 480, 280, 260, 'right')),
    'chooser-wearing': ('kOutfitsRml', chooser(1, selected='Mira Vale - Silver necklace'), (-12, 56, 320, 480, 280, 260, '')),
    'chooser-wearing-docked': ('kOutfitsRml', chooser(1, selected='Mira Vale - Indigo jacket'), (0, 40, 320, 480, 280, 260, 'right')),
    'chooser-changed': ('kOutfitsRml', chooser(0, changed=True, selected='Weekend wardrobe'), (-12, 56, 320, 480, 280, 260, '')),
    'chooser-unsaved': ('kOutfitsRml', chooser(0, base='', selected=''), (-12, 56, 320, 480, 280, 260, '')),
    'editor': ('kOutfitEditorRml', editor(), (16, 56, 940, 620, 720, 380, '')),
    'editor-narrow': ('kOutfitEditorRml', editor(changed=False), (16, 56, 720, 420, 720, 380, '')),
}
TITLES = {'kOutfitsRml': 'Appearance', 'kOutfitEditorRml': 'Edit outfit'}


def generate(root, out, themes=('dark', 'light')):
    root = Path(root)
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    written = []
    for name, (doc, scope, place) in SCENES.items():
        raw = document(root, doc)
        head, grip = frame(root, TITLES[doc])
        # bound styles: evaluated as attributes, then joined into the element's style
        raw = re.sub(r'data-style-([\w-]+)=', r'data-attr-dstyle-\1=', raw)
        for theme in themes:
            markup = raw.replace('<whead/>', head).replace('<wgrip/>', grip)
            markup = re.sub(r'<ic ([^<>]*?)/>', r'<ic \1></ic>', markup)
            tree_ = ET.fromstring(markup)
            body = tree_.find('body')
            expand(body, scope)
            for node in body.iter():
                node.attrib.pop('data-model', None)
                styles = [(k[len('dstyle-'):], v) for k, v in list(node.attrib.items()) if k.startswith('dstyle-')]
                for k, _ in styles:
                    node.attrib.pop('dstyle-' + k)
                if styles:
                    node.set('style', (node.get('style', '') + ' ' + ' '.join('%s: %s;' % kv for kv in styles)).strip())
                # Edit outfit's add list on Clothing (the select's options are fixed in the document)
                if node.tag == 'option' and doc == 'kOutfitEditorRml' and node.get('value') == 'clothing':
                    node.set('selected', '')
            x, y, w, h, minw, minh, dock = place
            cls = 'window active' + (' docked edge-r' if dock == 'right' else '')
            body.set('class', cls)
            for k, v in (('x', x), ('y', y), ('w', w), ('h', h), ('minw', minw), ('minh', minh), ('dock', dock)):
                body.set('outfits-' + k, str(v))
            text = ET.tostring(tree_, encoding='unicode')
            text = re.sub(r'<((?!input)\w+)([^<>]*?)\s*/>', r'<\1\2></\1>', text)
            text = re.sub(r'<ic ([^<>]*?)></ic>', r'<ic \1/>', text)
            assert '{{' not in text and 'data-' not in text, (name, re.findall(r'data-[\w-]+="[^"]*"', text)[:3])
            path = out / f'outfits-{name}-{theme}.rml'
            path.write_text(text)
            written.append(path)
    return written


if __name__ == '__main__':
    for p in generate(Path(__file__).resolve().parents[2], Path(sys.argv[1])):
        print(p)
