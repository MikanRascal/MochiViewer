#!/usr/bin/env python3
"""Inert fixtures of the Weather window (#783, native only: #1669; slweatherview.cpp, model "weather").

Reads the production document (kWeatherRml in indra/newview/slweatherdoc.h) and the kit's window frame
templates (<whead/>, <wgrip/> in indra/newview/ssnewuikitstyle.cpp), and evaluates the data bindings for
fixed scenes with newui_modal_fixtures.expand, so the renderer draws exactly the markup and styles the
viewer loads, with made-up values and no live model. Scenes: the default (rain), snow with the shared
depth, the master switch off, and a parcel the agent may not edit. Output names start with "weather-"
(the renderer's inert branch places the window as the viewer does by default).
"""
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from newui_modal_fixtures import expand  # noqa: E402

SLIDERS = ["intensity", "fallVar", "windDir", "windSpeed", "windVar", "windDirVar", "windGust", "transition", "storm",
           "snowMax", "audioVol", "waterVol"]
TOGGLES = ["tg_master", "tg_local", "tg_wet", "tg_runoff", "tg_snowCoat", "tg_shelter", "tg_audio", "tg_allowRegion",
           "tg_fromEnv", "tg_snowShare", "tg_rateFromFall"]
NO_RIGHTS = ("Only the parcel's owner (or a group member with the right to change the parcel's description) can do this. "
             "You are not allowed to edit this parcel's description.")


def document(root):
    source = (root / 'indra/newview/slweatherdoc.h').read_text()
    return re.search(r'kWeatherRml = R"rml\((.*?)\)rml";', source, re.S).group(1)


def frame(root, title):
    """The window frame's templates, as SSNewUIKit::expandTemplates writes them, with the title in."""
    kit = (root / 'indra/newview/ssnewuikitstyle.cpp').read_text()
    out = {}
    for tag in ('whead', 'wgrip'):
        m = re.search(r'\{ "<%s/>", ((?:\s*"(?:[^"\\]|\\.)*")+) \}' % tag, kit)
        parts = re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1))
        out[tag] = ''.join(parts).replace('\\"', '"')
    head = out['whead'].replace('{{title}}', title)
    head = re.sub(r'<span class="wstatus" data-if="wstatus != \'\'">\{\{wstatus\}\}</span>', '', head)
    return head, out['wgrip']


def base(**over):
    values = dict(intensity=0.5, fallVar=0.35, windDir=225, windSpeed=3.0, windVar=0.3, windDirVar=0, windGust=0.5,
                  transition=20, storm=0.0, snowMax=0.35, audioVol=0.5, waterVol=0.5)
    digits = dict(intensity=2, fallVar=2, windDir=0, windSpeed=1, windVar=2, windDirVar=0, windGust=2, transition=0, storm=2,
                  snowMax=2, audioVol=2, waterVol=2)
    s = {}
    for k in SLIDERS:
        v = over.pop(k, values[k])
        s['sl_' + k] = v
        s['tx_' + k] = '%.*f' % (digits[k], v)
    on = over.pop('on', {'tg_master', 'tg_local', 'tg_wet', 'tg_runoff', 'tg_snowCoat', 'tg_shelter', 'tg_audio', 'tg_rateFromFall'})
    for t in TOGGLES:
        s[t] = t in on
    s.update(master=True, masterNote='', snow=False, fallUnit='mm/h', presets=['Drizzle', 'Rain', 'Heavy rain', 'Downpour'],
             preset=1, waterFx=True, shareOn=False, rateOn=False, exportOn=True, clearOn=True,
             exportTip="Write your current weather settings into this parcel's description as an [slwx ...] tag, so everyone on "
                       "the parcel who uses shared weather sees it. You are asked first.",
             clearTip="Remove the [slwx ...] weather tag from this parcel's description. You are asked first.",
             region='This parcel publishes no weather', since='Depth applies: when the tag is written',
             status='Rain 5.0 mm/h (Rain) \u00b7 Wind 3.0 m/s (now 3.4) \u00b7 Wet 62% \u00b7 Snow cover 0% \u00b7 Depth 0.0 cm',
             fields={'fallField': '5.0', 'depthField': '0.20', 'rateField': '0.000'})
    s.update(over)
    return s


SCENES = {
    'rain': base(),
    'snow': base(snow=True, fallUnit='cm/h', presets=['Flurries', 'Snow', 'Heavy snow', 'Blizzard'], preset=3, windSpeed=15.0,
                 on={'tg_master', 'tg_local', 'tg_wet', 'tg_snowCoat', 'tg_shelter', 'tg_audio', 'tg_allowRegion', 'tg_snowShare',
                     'tg_rateFromFall'},
                 shareOn=True, rateOn=False, region='This parcel publishes weather: in use -- your local weather is on and takes priority',
                 since='Depth applies at: 2026-11-28 14:05 UTC (12 min ago)',
                 status='Snow 12.0 cm/h (Blizzard), blowing snow \u00b7 Wind 15.0 m/s (now 18.2) \u00b7 Wet 0% \u00b7 Snow cover 94% \u00b7 Depth 21 cm (the parcel\'s)',
                 fields={'fallField': '12.00', 'depthField': '0.20', 'rateField': '0.084'}),
    'off': base(master=False, on={'tg_local', 'tg_wet', 'tg_runoff', 'tg_snowCoat', 'tg_shelter', 'tg_audio'},
                masterNote='Weather is switched off: no weather from any source. Your settings below are kept.',
                exportOn=False, clearOn=False, exportTip=NO_RIGHTS, clearTip=NO_RIGHTS, region='Region weather: not used',
                status='No weather (surfaces dry)'),
    'norights': base(exportOn=False, clearOn=False, exportTip=NO_RIGHTS, clearTip=NO_RIGHTS, storm=0.4),
}
# The same scenes scrolled to the end (the shared weather rows): the renderer's branch scrolls "-end" scenes.
for _name in ('rain', 'snow', 'off', 'norights'):
    SCENES[_name + '-end'] = SCENES[_name]
# #1013 the "where it lives" menu (decision 3) open in the viewer, and the window out in an OS window of its own
# (body.popped, filling that window: the renderer's branch places "-popped" scenes at 0,0), plain and with its menu.
for _name in ('rain-menu', 'rain-popped', 'rain-popped-menu'):
    SCENES[_name] = SCENES['rain']


def where_menu(popped):
    """The menu ssnativewindows.cpp openMenu() appends to the document: sswhere::rows with Own window offered, placed
    by sswhere::menuAt under the more button (right edges aligned; the window 380 dp wide as the renderer places it)."""
    rows = [('Float', True, not popped), ('Own window', True, popped), ('Back to its first place', False, False)]
    rml = ''
    for i, (label, check, on) in enumerate(rows):
        rml += '<div id="wm-%d" class="opt"><div class="mk">' % i
        if check:
            rml += '<div class="ckb%s"><div class="t"></div></div>' % (' on' if on else '')
        rml += '</div><div class="label">%s</div></div>' % label
    # in the body's padding box (380 dp less its 1 dp borders; popped: none): the more button's right edge is that
    # width - header padding 10 - close 22 - gap 4, its bottom the header's top padding 10 + 22
    inner = 380.0 if popped else 378.0
    right = inner - 10.0 - 22.0 - 4.0
    bottom = 10.0 + 22.0
    left = max(4.0, min(right - 232.0, inner - 232.0 - 4.0))
    return ('<div id="wmenu" class="popover menu" style="left: %.1fdp; top: %.1fdp; box-sizing: border-box; width: 232dp;">%s</div>'
            % (left, bottom + 4.0, rml))


def generate(root, out, light_scenes=('rain', 'snow', 'snow-end', 'rain-menu', 'rain-popped-menu')):
    root = Path(root)
    raw = document(root)
    head, grip = frame(root, 'Weather')
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    written = []
    for name, scope in SCENES.items():
        for theme in ('dark', 'light'):
            if theme == 'light' and name not in light_scenes:
                continue
            # (the frame's templates in, then the bindings; the icons stay templates: the renderer expands them)
            markup = raw.replace('<whead/>', head).replace('<wgrip/>', grip)
            markup = re.sub(r'<ic ([^<>]*?)/>', r'<ic \1></ic>', markup)
            tree = ET.fromstring(markup)
            body = tree.find('body')
            expand(body, scope)
            for node in body.iter():
                node.attrib.pop('data-model', None)
                fid = node.get('id')
                if fid in scope['fields']:
                    node.set('value', scope['fields'][fid])
                # the greyed inputs, as the view sets them (disabled attribute)
                if node.tag == 'input' and node.get('class', '').startswith('range') and not scope['master']:
                    node.set('disabled', '')
                if fid == 'fallField' and not scope['master']:
                    node.set('disabled', '')
                if fid == 'depthField' and not scope['shareOn']:
                    node.set('disabled', '')
                if fid == 'rateField' and not scope['rateOn']:
                    node.set('disabled', '')
            text = ET.tostring(tree, encoding='unicode')
            # empty elements written open and closed (RmlUi keeps <input/> self-closed); icons as templates again
            text = re.sub(r'<((?!input)\w+)([^<>]*?)\s*/>', r'<\1\2></\1>', text)
            text = re.sub(r'<ic ([^<>]*?)></ic>', r'<ic \1/>', text)
            if 'popped' in name:
                text = text.replace('<body class="window"', '<body class="window popped"', 1)
            if name.endswith('-menu'):
                text = text.replace('</body>', where_menu('popped' in name) + '</body>', 1)
            assert '{{' not in text and 'data-' not in text, (name, re.findall(r'data-[\w-]+="[^"]*"', text)[:3])
            path = out / f'weather-{name}-{theme}.rml'
            path.write_text(text)
            written.append(path)
    return written


if __name__ == '__main__':
    import sys
    for p in generate(Path(__file__).resolve().parents[2], Path(sys.argv[1])):
        print(p)
