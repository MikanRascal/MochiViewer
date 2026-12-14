"""Source inventory for the small meta windows absorbed by Settings."""
import csv
import json
import xml.etree.ElementTree as ET

ROOTS = [
 ('performance', 'floater_performance.xml', 'Performance + Statistics', 'Overview'),
 ('stats', 'floater_stats.xml', 'Performance + Statistics', 'Statistics'),
 ('scene_load_stats', 'floater_scene_load_stats.xml', 'Performance + Statistics', 'Streaming / scene load'),
 ('lagmeter', 'floater_lagmeter.xml', 'Performance + Statistics', 'Lag diagnostics'),
 ('about', 'floater_about.xml', 'About', 'Version and system'),
 ('settings_debug', 'floater_settings_debug.xml', 'Advanced / Debug', 'Internal settings'),
 ('report_bug', 'floater_report_bug.xml', 'Logs & Reports', 'Report a problem'),
 ('sl_telemetry', 'floater_sl_telemetry.xml', 'Logs & Reports', 'Usage statistics'),
]
GROUPS = {'preferences': 'Graphics quick settings', 'settings': 'Graphics quick settings', 'autoadjustments': 'Auto tuning',
          'nearby': 'Nearby avatars', 'complexity': 'Avatar complexity', 'huds': 'HUDs', 'timings': 'Capture'}
KINDS = {'button', 'check_box', 'slider', 'slider_bar', 'spinner', 'combo_box', 'radio_group',
         'line_editor', 'text_editor', 'search_editor', 'filter_editor', 'color_swatch', 'scroll_list', 'name_list', 'stat_bar', 'stat_view'}
CONTAINERS = {'panel', 'floater', 'tab_container', 'layout_panel', 'layout_stack', 'scroll_container', 'stat_view', 'accordion', 'accordion_tab', 'view_border'}

def inventory(root, xui):
    rows=[]
    def visit(owner, filename, area, group, parents, override=None):
        xml=ET.parse(xui/filename).getroot()
        def walk(node, trail, first=False):
            name=override if first and override else node.get('name','')
            current=trail+([name] if name else [])
            children=current if node.tag in CONTAINERS else trail
            row_group=group
            if owner=='about':
                if any('credits' in p for p in current): row_group='Credits'
                if any('license' in p for p in current): row_group='Licences'
            if owner=='report_bug':
                if 'followup_panel' in current: row_group='My reports and follow-up'
                if 'payload_panel' in current: row_group='Payload preview'
            if owner=='stats' and node.tag=='stat_bar':
                row_group='Statistics / '+ ' / '.join(trail[1:])
            # Text is retained as read-only original output (statuses, definitions, consent).
            special_text = node.tag=='text' and name and node.get('visible','true')!='false'
            if node.tag in KINDS or node.get('control_name') or special_text or (owner=='about' and name=='discord_icon'):
                binding=node.get('control_name','')
                label=node.get('label') or name.replace('_',' ').strip().capitalize() or node.tag
                if node.tag == 'text': label=' '.join((node.text or '').split()) or label
                labels={'target_fps':'Target frame rate','TuningFPSStrategy':'Tuning strategy','draw_distance':'Draw distance','render_volume_lod':'Object detail','graphics_quality':'Graphics quality','ShadowDetail':'Shadows','TransparentWater':'Transparent water','RenderAvatarMaxART':'Avatar render budget','vsync':'Vertical sync','support_editor':'Version and system information','tpv_names':'Other viewers','licenses_editor':'Open-source licences','discord_icon':'Community server','summary':'Summary','boolean_combo':'Boolean value','val_text':'Text value','comment_text':'Setting description','val_spinner_1':'Component 1','val_spinner_2':'Component 2','val_spinner_3':'Component 3','val_spinner_4':'Component 4'}
                label=labels.get(name,label)
                rows.append(dict(file=filename,name=node.get('name',''),kind=node.tag,label=label,binding=binding,
                    scope='global' if binding else 'action',area=area,group=row_group,owner=owner,
                    ancestors=trail[1:],instance_name=name,occurrence=0,tooltip=node.get('tool_tip',''),restart='',
                    minimum=node.get('min_val',''),maximum=node.get('max_val',''),increment=node.get('increment',''),password=False,
                    choices=[dict(label=n.get('label') or (n.text or '').strip() or n.get('name') or str(i),value=n.get('value',str(i)),enabled=n.get('enabled','true')!='false') for i,n in enumerate(node) if n.tag in ('combo_box.item','radio_item','item')],
                    stat=node.get('stat',''),unit=node.get('unit_label',''),
                    trace_mode='median' if node.get('show_median')=='true' else 'mean' if node.get('name')=='frame_mean' else 'current',
                    trace_periods=int(node.get('num_frames','200') if node.get('show_history')=='true' else node.get('num_frames_short','20')),label_source='meta source',path=' / '.join(trail)))
            ref=node.get('filename')
            if ref and (xui/ref).exists():
                suffix=ref.removeprefix('panel_performance_').removesuffix('.xml')
                visit(owner,ref,area,GROUPS.get(suffix,group),trail,name)
                return
            for child in node: walk(child,children)
        walk(xml,parents,True)
    for owner,file,area,group in ROOTS: visit(owner,file,area,group,[])
    seen={}
    for r in rows:
        key=(r['owner'],r['file'],r['name'],tuple(r['ancestors']),r['instance_name'])
        r['occurrence']=seen.get(key,0);seen[key]=r['occurrence']+1
    # Frozen performance study coverage: every placement, including the unchanged status
    # bar entry points, has an explicit native destination. Current additions are above.
    design=json.loads((root/'design/perfstats-options/inventory.json').read_text())
    coverage=[]
    for window in design['windows']:
        for c in window['rows']:
            matches=[r for r in rows if r['file']==window['file'] and r['name']==(c['id'] or '') and r['kind']==c['kind']]
            if window['file']=='panel_status_bar.xml':
                destination='Status bar retained; FPS/lag opens Performance + Statistics'
            elif matches: destination=matches[0]['area']+' / '+matches[0]['group']
            else: raise ValueError('Unmapped perfstats control '+str((window['file'],c['id'],c['kind'])))
            coverage.append(dict(file=window['file'],name=c['id'],kind=c['kind'],destination=destination))
    return rows,coverage

def metrics_header(root, rows):
    q=lambda x:json.dumps(str(x),ensure_ascii=True)
    out=['// Generated source registry. Taxonomy is not runtime nesting or additive work.','#pragma once','namespace ssmetrics {',
         'struct GpuDefinition { const char *id, *group, *name, *definition, *role; };','inline const GpuDefinition kGpuDefinitions[] = {']
    for row in csv.DictReader((root/'design/perfstats-options/gpu-scopes.csv').open()):
        out.append(' {'+', '.join(q(row[k]) for k in ('raw_id','group','name','description','kind'))+'},')
    out += ['};','struct TraceDefinition { const char *owner, *name, *label, *stat, *unit, *group, *mode; int periods; };','inline const TraceDefinition kTraceDefinitions[] = {']
    for r in rows:
        if r['kind']=='stat_bar':out.append(' {'+', '.join(q(r[k]) for k in ('owner','name','label','stat','unit','group','trace_mode'))+', '+str(r['trace_periods'])+'},')
    out+=['};','} // namespace ssmetrics','']
    return '\n'.join(out)
