"""Audit classic Preferences XUI. Design inputs only; no viewer state is read."""
import csv,json,re,xml.etree.ElementTree as ET
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
XUI=ROOT/'indra/newview/skins/default/xui/en'
OUT=Path(__file__).resolve().parent
WIDGETS={'button','check_box','slider','slider_bar','spinner','combo_box','radio_group','line_editor','text_editor','search_editor','filter_editor','color_swatch','scroll_list','name_list','list','key_bind','keybind'}
SECTIONS={'panel','layout_panel','accordion_tab','tab_container','floater'}
def clean(s):return re.sub(r'\s+',' ',s or '').strip()
def settings(name):
 t=ET.parse(ROOT/'indra/newview/app_settings'/name).getroot().find('map');cs=list(t);return {cs[i].text for i in range(0,len(cs)-1,2)}
def build(write=True):
 account=settings('settings_per_account.xml');global_keys=settings('settings.xml');sections=[];controls=[];visited=set()
 def walk_file(file,path,stack=()):
  if file in stack:raise ValueError('recursive XUI include '+file)
  visited.add(file);root=ET.parse(XUI/file).getroot()
  def walk(node,trail,preceding=""):
   name=node.get('name','');label=clean(node.get('label') or node.get('title'))
   if node.tag in SECTIONS or (node.tag=='text' and clean(node.text) and ('bold' in (node.get('font','')+' '+node.get('font.style','')).lower() or re.search(r'header|heading|title',name,re.I))):
    title=label or (clean(node.text) if node.tag=='text' else '') or name or node.tag
    newtrail=trail if node is root and trail else trail+[title]
    sid=file+'#'+name+'@'+'/'.join(newtrail)
    sections.append(dict(id=sid,file=file,name=name,kind=node.tag,label=title,path=' / '.join(newtrail),top=(newtrail[0] if newtrail else title)))
    trail=newtrail
   if node.tag in WIDGETS or node.get('control_name'):
    binding=node.get('control_name','');text=label or clean(node.text) or preceding or name
    controls.append(dict(file=file,name=name,kind=node.tag,label=text,label_source='label' if label else 'text' if clean(node.text) else 'preceding text (association candidate)' if preceding else 'internal name',path=' / '.join(trail),binding=binding,scope='account' if binding in account else 'global' if binding in global_keys else 'code-bound / action' if not binding else 'other settings group',restart_hint=('restart' in (text+' '+node.get('tool_tip','')).lower()),options=[clean(c.get('label') or c.text) for c in node if c.tag in ('combo_box.item','radio_item')]))
   ref=node.get('filename')
   if ref and (XUI/ref).exists():walk_file(ref,trail,stack+(file,))
   previous=""
   for child in node:
    walk(child,trail,previous)
    previous=clean(child.text) if child.tag=='text' else ""
  walk(root,path)
 # main tabs are independent audit paths, not floater chrome mixed with their contents
 main=ET.parse(XUI/'floater_preferences.xml').getroot()
 core=main.find(".//tab_container[@name='pref core']")
 for panel in core:walk_file(panel.get('filename'),[panel.get('label')])
 for file,title in [('floater_preferences_graphics_advanced.xml','Advanced Graphics'),('floater_preferences_view_advanced.xml','Advanced camera'),('floater_preferences_proxy.xml','Proxy')]:walk_file(file,[title])
 # Keep any unreferenced preference panel explicitly in the ledger, never silently omit it.
 for p in sorted(XUI.glob('panel_preferences_*.xml')):
  if p.name not in visited:walk_file(p.name,['Additional preferences / '+p.stem.removeprefix('panel_preferences_')])
 # Main floater's OK/Cancel/search are controls too, audited separately from the panel contents.
 for n in main.iter():
  if n.tag in WIDGETS and n.get('name'):
   controls.append(dict(file='floater_preferences.xml',name=n.get('name'),kind=n.tag,label=clean(n.get('label') or n.text or n.get('name')),label_source='label' if n.get('label') else 'internal name',path='Preferences window',binding=n.get('control_name',''),scope='code-bound / action',restart_hint=False,options=[]))
 result=dict(files=sorted(visited|{'floater_preferences.xml'}),tabs=[dict(label=p.get('label'),file=p.get('filename')) for p in core],sections=sections,controls=controls)
 if not write:return result
 (OUT/'inventory.json').write_text(json.dumps(result,indent=2,ensure_ascii=False)+'\n')
 for name,rows in [('sections',sections),('controls',controls)]:
  with (OUT/(name+'.csv')).open('w') as f:
   keys=list(rows[0]);w=csv.DictWriter(f,fieldnames=keys,lineterminator="\n");w.writeheader();w.writerows(rows)
 return result
if __name__=='__main__':
 d=build();print(f"{len(d['tabs'])} main tabs; {len(d['files'])} XUI files; {len(d['sections'])} section/container placements; {len(d['controls'])} widgets; {sum(bool(c['binding']) for c in d['controls'])} bound widgets; {len({c['binding'] for c in d['controls'] if c['binding']})} distinct bound keys")
