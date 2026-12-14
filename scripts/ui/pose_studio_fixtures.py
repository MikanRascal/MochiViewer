#!/usr/bin/env python3
"""Inert fixtures of Pose Studio's native windows (#1669: slposestudiodocs.h, slposewindow.h).

Reads the production documents (kStudioRml / kCreatorRml, with kPoseStyle and the frame macro) from
indra/newview/slposestudiodocs.h and writes into them what the controllers write at run time, by the
same rules: the numeric fields' - / field / + (Window::wire), the dials' ring, zero mark, pointer and
caption (Studio::buildDial / showDial), the figure's bones and dots from app_settings/posestudio's
figure file (Studio::refreshFigure), the selects' choices, the list rows, texts and state classes.
Fake-name data only. Output names start with "pose-" (the renderer's inert branch, which places
and clamps the window as the viewer does).

    python3 -I scripts/ui/pose_studio_fixtures.py <out-dir>
"""
import math
import re
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


# ---- the production documents ----

def c_strings(text):
    """The C string literals in text, concatenated (\\" and \\\\ unescaped)."""
    out = []
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', text):
        out.append(m.group(1).replace('\\"', '"').replace('\\\\', '\\'))
    return out


def frame(root, title):
    """The window frame's templates (<whead/>, <wgrip/>), as SSNewUIKit::expandTemplates writes them, with the
    title in and the bound status left out (the frame of ssnativewindows.h)."""
    kit = (root / 'indra/newview/ssnewuikitstyle.cpp').read_text()
    out = {}
    for tag in ('whead', 'wgrip'):
        m = re.search(r'\{ "<%s/>", ((?:\s*"(?:[^"\\]|\\.)*")+) \}' % tag, kit)
        out[tag] = ''.join(c_strings(m.group(1)))
    head = out['whead'].replace('{{title}}', title)
    head = re.sub(r'<span class="wstatus" data-if="wstatus != \'\'">\{\{wstatus\}\}</span>', '', head)
    return head, out['wgrip']


def documents(root):
    src = (root / 'indra/newview/slposestudiodocs.h').read_text()
    style = re.search(r'kPoseStyle = R"rcss\((.*?)\)rcss";', src, re.S).group(1)
    docs = {}
    for name, title in (('kStudioRml', 'Pose Studio'), ('kCreatorRml', 'Pose Creator')):
        out = re.search(name + r' = R"rml\((.*?)\)rml";\n', src, re.S).group(1)
        head, grip = frame(root, title)
        out = out.replace('<whead/>', head).replace('<wgrip/>', grip)
        out = re.sub(r' data-model="\w+"', '', out)
        # (as Window::rml: no whitespace between tags)
        docs[name] = re.sub(r'>\s+<', '><', out.replace('$POSESTYLE', style))
    return docs


def esc(text):
    return (text.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;').replace('"', '&quot;')
            .replace('{', '&#123;').replace('}', '&#125;'))


class Doc:
    def __init__(self, rml):
        self.rml = rml

    def _open(self, ident):
        m = re.search(r'<(\w+)([^<>]*?)\sid="%s"([^<>]*?)(/?)>' % re.escape(ident), self.rml)
        assert m, 'no element #' + ident
        return m

    def inner(self, ident, html):
        m = self._open(ident)
        tag = m.group(1)
        end = self.rml.index('</%s>' % tag, m.end())
        nested = self.rml.find('<%s' % tag, m.end(), end)
        assert nested < 0 or tag != 'div' or ident in ('figure',), 'nested %s in #%s' % (tag, ident)
        self.rml = self.rml[:m.end()] + html + self.rml[end:]

    def attr(self, ident, key, value):
        m = self._open(ident)
        opening = m.group(0)
        if re.search(r'\s%s="[^"]*"' % re.escape(key), opening):
            changed = re.sub(r'(\s%s=")[^"]*(")' % re.escape(key), lambda x: x.group(1) + value + x.group(2), opening)
        else:
            changed = opening[:-1] + ' %s="%s">' % (key, value) if not opening.endswith('/>') else opening[:-2] + ' %s="%s"/>' % (key, value)
        self.rml = self.rml[:m.start()] + changed + self.rml[m.end():]

    def cls(self, ident, name, on=True):
        m = self._open(ident)
        current = re.search(r'\sclass="([^"]*)"', m.group(0))
        classes = current.group(1).split() if current else []
        if on and name not in classes:
            classes.append(name)
        if not on and name in classes:
            classes.remove(name)
        self.attr(ident, 'class', ' '.join(classes))

    def text(self, ident, value):
        self.inner(ident, esc(value))


# ---- what the controllers write (slposestudioview.cpp, slposestudiopanel.cpp, slposecreatorpanel.cpp) ----

def build_nums(doc, values, disabled=()):
    for m in list(re.finditer(r'<div id="([\w]+)" class="num"([^<>]*)>', doc.rml)):
        ident = m.group(1)
        label = re.search(r'label="([^"]*)"', m.group(2))
        inner = ''
        if label:
            inner += '<span class="nl">%s</span>' % label.group(1)
        value = values.get(ident, '0')
        inner += ('<div class="psst" act="step" step="-1">-</div><div class="nf field"><input class="bare" type="text" num="%s" value="%s"/>'
                  '</div><div class="psst" act="step" step="1">+</div>' % (ident, esc(value)))
        doc.inner(ident, inner)
        if ident in disabled:
            doc.cls(ident, 'off')


def select(doc, ident, choices, value):
    opts = ''.join('<option value="%s"%s>%s</option>' % (esc(v), ' selected=""' if v == value else '', esc(l)) for v, l in choices)
    doc.inner(ident, opts)


def rows(doc, ident, items, selected=()):
    out = ''
    for i, html in enumerate(items):
        out += '<div class="prw%s" act="row" list="%s" idx="%d">%s</div>' % (' sel' if i in selected else '', ident, i, html)
    doc.inner(ident, out)


# The dial (slpose::Dial; Studio::buildDial / showDial)
DIAL_W, DIAL_H, LABEL_SPACE, RING, SEGMENTS = 94.0, 70.0, 16.0, 7.0, 36


def dial(doc, ident, lo, hi, value, label, enabled=True, dragging=False):
    cx, cy = DIAL_W * 0.5, LABEL_SPACE + 2.0
    radius = max(4.0, min(DIAL_W * 0.5 - 3.0, DIAL_H - cy - 3.0))
    top, r = DIAL_H - cy, radius - RING * 0.5

    def angle(v):
        return math.pi * (1.0 - (v - lo) / (hi - lo))
    zero = angle(min(max(0.0, lo), hi))
    val = angle(min(max(value, lo), hi))
    a0, a1 = min(zero, val) - 0.001, max(zero, val) + 0.001
    inner = ''
    for k in range(SEGMENTS + 1):
        a = math.pi * k / SEGMENTS
        on = a0 <= a <= a1 and a1 - a0 > 0.01
        inner += '<div id="%s-s%d" class="sg%s" style="left: %.2fdp; top: %.2fdp;"></div>' % (
            ident, k, ' on' if on else '', cx + math.cos(a) * r, top - math.sin(a) * r)
    inner += ('<div id="%s-z" class="sg z" style="left: %.2fdp; top: %.2fdp; transform: rotate(%.2fdeg);"></div>'
              '<div id="%s-p" class="pt" style="left: %.2fdp; top: %.2fdp; width: %.2fdp; transform: rotate(%.2fdeg);"></div>'
              '<div id="%s-k" class="kn" style="left: %.2fdp; top: %.2fdp;"></div><div class="hub"></div><div id="%s-c" class="cap">%s</div>') % (
        ident, cx + math.cos(zero) * r, top - math.sin(zero) * r, 90.0 - math.degrees(zero),
        ident, cx, top, r, -math.degrees(val),
        ident, cx + math.cos(val) * r, top - math.sin(val) * r, ident, esc('%s  %.1f' % (label, value)))
    doc.inner(ident, inner)
    if not enabled:
        doc.cls(ident, 'off')
    if dragging:
        doc.cls(ident, 'drag')


# The figure (Studio::refreshFigure, from the LLSD figure file)
FIG_W, FIG_H, FIG_MARGIN = 300.0, 330.0, 6.0


def llsd(node):
    tag = node.tag
    if tag == 'map':
        out, key = {}, None
        for child in node:
            if child.tag == 'key':
                key = child.text or ''
            else:
                out[key] = llsd(child)
        return out
    if tag == 'array':
        return [llsd(c) for c in node]
    if tag == 'real':
        return float(node.text or 0)
    if tag == 'integer':
        return int(node.text or 0)
    return node.text or ''


def load_figure(root, file_name):
    tree = ET.parse(root / 'indra/newview/app_settings/posestudio' / file_name)
    data = llsd(tree.getroot()[0])
    views = []
    for v in data['views']:
        bones = [b for b in v.get('bones', []) if b.get('joint')]
        if bones:
            views.append(dict(id=v.get('id', ''), label=v.get('label', ''), aspect=min(max(float(v.get('aspect', 1.0)), 0.2), 5.0),
                              bones=bones))
    return data.get('name', file_name), views


def figure(doc, view, selected, changed=(), missing=()):
    avail_w, avail_h = FIG_W - 2 * FIG_MARGIN, FIG_H - 2 * FIG_MARGIN
    w = avail_w
    h = float(round(w / view['aspect']))
    if h > avail_h:
        h = avail_h
        w = float(round(h * view['aspect']))
    left, bottom = float(int((FIG_W - w) / 2)), float(int((FIG_H - h) / 2))
    at = {}
    for b in view['bones']:
        x = left + min(max(float(b.get('x', .5)), 0.0), 1.0) * w
        y = bottom + min(max(float(b.get('y', .5)), 0.0), 1.0) * h
        at[b['joint']] = (x, FIG_H - y)
    inner = ''
    for b in view['bones']:
        parent = b.get('parent', '')
        if not parent or parent not in at:
            continue
        ax, ay = at[b['joint']]
        bx, by = at[parent]
        length = math.hypot(bx - ax, by - ay)
        if length < 0.5:
            continue
        inner += '<div class="ln" style="left: %.1fdp; top: %.1fdp; width: %.1fdp; transform: rotate(%.2fdeg);"></div>' % (
            ax, ay - 0.75, length, math.degrees(math.atan2(by - ay, bx - ax)))
    for i, b in enumerate(view['bones']):
        x, y = at[b['joint']]
        sel = b['joint'] == selected
        cls = 'psdot'
        if b['joint'] in missing:
            cls += ' miss'
        elif sel:
            cls += ' sel'
        elif b['joint'] in changed:
            cls += ' ch'
        inner += '<div id="bone-%d" class="%s" title="%s" style="left: %.1fdp; top: %.1fdp;"></div>' % (i, cls, esc(b.get('label', b['joint'])), x, y)
    doc.inner('figure', inner)


def toggles(doc, on):
    for ident, value in on.items():
        doc.cls(ident, 'on', value)


def place(doc, x, y, w, h, minw, minh, scroll=''):
    m = re.search(r'<body class="window"', doc.rml)
    extra = ' pose-x="%g" pose-y="%g" pose-w="%g" pose-h="%g" pose-minw="%g" pose-minh="%g"' % (x, y, w, h, minw, minh)
    if scroll:
        extra += ' pose-scroll="%s"' % scroll
    doc.rml = doc.rml[:m.end()] + extra + doc.rml[m.end():]


# ---- scenes ----

POSES = ['Arms crossed', 'Lean on rail', 'Mira Vale - seated, hands on knees', 'Portrait 3/4 left', 'Portrait 3/4 right',
         'Running start', 'Sitting cross-legged', 'Wave hello', 'Weekend catalogue 04']
SEQUENCE = [('Wave hello', 3.0, -1.0), ('Portrait 3/4 left', 2.5, 0.5), ('Lean on rail', 4.0, -1.0), ('Arms crossed', 3.0, 1.2)]


def studio(root, raw, posing=True, view_id='body', selected='mHead', scroll='', theme='dark'):
    doc = Doc(raw)
    fig_name, views = load_figure(root, 'figure_human.xml')
    view = next(v for v in views if v['id'] == view_id)
    select(doc, 'target_combo', [('self', 'Myself *' if posing else 'Myself'), ('animesh', 'Juniper Studio lantern'),
                                 ('other', 'Mira Vale')], 'self')
    doc.text('pose_btn', 'Stop posing' if posing else 'Pose')
    doc.cls('pose_btn', 'on', posing)
    select(doc, 'figure_combo', [('figure_human.xml', fig_name), ('figure_pony.xml', 'Pony / quadruped')], 'figure_human.xml')
    select(doc, 'view_combo', [(v['id'], v['label']) for v in views], view_id)
    figure(doc, view, selected, changed=('mNeck', 'mShoulderLeft', 'mElbowLeft', 'mWristLeft', 'mHipRight'),
           missing=('mFaceEar2Left', 'mFaceEar2Right'))
    label = next((b.get('label', b['joint']) for b in view['bones'] if b['joint'] == selected), selected)
    doc.text('bone_name', label)
    vals = (12.5, -31.0, 74.2) if posing else (0.0, 0.0, 0.0)
    for ident, axis, (lo, hi), v in zip(('dial_x', 'dial_y', 'dial_z'), 'XYZ', ((-60, 60), (-50, 40), (-80, 80)), vals):
        dial(doc, ident, lo, hi, v, axis, enabled=posing, dragging=posing and ident == 'dial_z')
    nums = {'spin_x': '%.1f' % vals[0], 'spin_y': '%.1f' % vals[1], 'spin_z': '%.1f' % vals[2],
            'pos_x': '0.000', 'pos_y': '0.000', 'pos_z': '0.012' if posing else '0.000',
            'scale_x': '0.000', 'scale_y': '0.000', 'scale_z': '0.000', 'edit_ease_spin': '0.30',
            'save_ease_spin': '0.50', 'hold_spin': '3.0', 'seq_ease_spin': '-1.0',
            'lookat_strength_spin': '1.00', 'lookat_limit_spin': '1.00', 'lookat_ease_spin': '1.00', 'lookat_eye_range_spin': '18'}
    off = () if posing else ('spin_x', 'spin_y', 'spin_z', 'pos_x', 'pos_y', 'pos_z', 'scale_x', 'scale_y', 'scale_z', 'save_ease_spin')
    build_nums(doc, nums, off)
    if not posing:
        for ident in ('reset_bone_btn', 'reset_all_btn', 'undo_btn', 'redo_btn', 'save_btn'):
            doc.cls(ident, 'off')
    toggles(doc, {'mirror_check': False, 'freeze_check': True, 'ik_check': True, 'share_check': posing, 'show_others_check': True,
                  'fk_bones_check': posing, 'fk_all_bento_check': False, 'ik_bento_check': False, 'bone_alone_check': False,
                  'loop_check': True, 'lookat_send_check': False, 'lookat_show_check': True, 'lookat_self_check': True,
                  'lookat_move_eyes_check': True, 'ik_follow_check': True})
    select(doc, 'synced_combo', [('a', 'Mira Vale (mira.vale)'), ('b', 'Juniper Hart (ignored)')], 'a')
    doc.text('status_text', ('Posing. Pick a bone, then turn the dials. Helper ready.' if posing else 'Not posing. Press Pose to start.'))
    rows(doc, 'pose_list', ['<span class="c grow">%s</span>' % esc(p) for p in POSES], selected=(2,))
    doc.attr('pose_name', 'value', esc(POSES[2]))
    seq = []
    for i, (pose, hold, ease) in enumerate(SEQUENCE):
        seq.append('<span class="c" style="width: 14dp;">%s</span><span class="c grow">%s</span><span class="c" style="width: 50dp;">%.1f s</span>'
                   '<span class="c" style="width: 40dp;">%s</span>' % ('&gt;' if i == 1 else '', esc(pose), hold, 'file' if ease < 0 else '%.1f' % ease))
    rows(doc, 'sequence_list', seq, selected=(1, 2))
    doc.cls('play_btn', 'off')
    select(doc, 'lookat_map_combo', [('auto', 'Auto (Human)'), ('human', 'Human'), ('bento_neck', 'Bento neck'), ('pony', 'Pony')], 'auto')
    select(doc, 'lookat_people_combo', [('', '(nobody sends look-at)')], '')
    doc.cls('lookat_mute_btn', 'off')
    doc.cls('lookat_send_check', 'off')
    doc.cls('lookat_privacy_note', 'hid', False)
    doc.text('lookat_status_text', '')
    place(doc, 40, 40, 760, 800, 740, 300, scroll)
    return doc.rml


def creator(root, raw):
    doc = Doc(raw)
    keys = [(0.0, 12), (1.0, 14), (2.5, 9)]
    rows(doc, 'key_list', ['<span class="c" style="width: 30dp;">%d</span><span class="c grow">%.2f</span><span class="c" style="width: 50dp;">%d</span>'
                           % (i + 1, t, b) for i, (t, b) in enumerate(keys)], selected=(1,))
    build_nums(doc, {'key_time': '1.00', 'duration_spin': '0.00', 'priority_spin': '4', 'ease_in_spin': '0.50', 'ease_out_spin': '0.50'})
    doc.text('status_text', 'Keyframe 2 updated from the current pose.')
    place(doc, 820, 40, 460, 620, 440, 240)
    return doc.rml


def generate(root, out):
    root, out = Path(root), Path(out)
    out.mkdir(parents=True, exist_ok=True)
    docs = documents(root)
    scenes = {
        'pose-studio-dark': studio(root, docs['kStudioRml']),
        'pose-studio-bottom-dark': studio(root, docs['kStudioRml'], view_id='hands', selected='mHandIndex1Left', scroll='bottom'),
        'pose-studio-idle-light': studio(root, docs['kStudioRml'], posing=False),
        'pose-creator-dark': creator(root, docs['kCreatorRml']),
        'pose-creator-light': creator(root, docs['kCreatorRml']),
    }
    written = []
    for name, rml in scenes.items():
        assert '$POSESTYLE' not in rml and 'data-' not in rml and '{{' not in rml, name
        path = out / (name + '.rml')
        path.write_text(rml)
        written.append(path)
    return written


if __name__ == '__main__':
    import sys
    for p in generate(ROOT, Path(sys.argv[1])):
        print(p)
