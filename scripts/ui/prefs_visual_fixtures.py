#!/usr/bin/env python3
"""Render inert samples of the production Preferences document and row renderer.

Values come from shipped defaults and explicit examples, never a person's settings.
The resulting documents have no data model, data bindings or event handlers.
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import xml.etree.ElementTree as ET
from prefs_catalog import ROOT, CATALOG


def defaults(filename):
    nodes = list(ET.parse(ROOT / 'indra/newview/app_settings' / filename).getroot().find('map'))
    result = {}
    for i in range(0, len(nodes), 2):
        fields = list(nodes[i + 1]); fields = {fields[j].text: fields[j + 1] for j in range(0, len(fields), 2)}
        value = fields.get('Value')
        if value is not None:
            result[nodes[i].text] = value.text or ''
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    data = json.loads(CATALOG.read_text())
    global_values = defaults('settings.xml'); account_values = defaults('settings_per_account.xml')
    quote = lambda value: json.dumps(str(value), ensure_ascii=True)
    state_lines = []
    for i, row in enumerate(data['controls']):
        values = account_values if row['scope'] == 'account' else global_values
        value = values.get(row['binding'], '0' if row['kind'] in ('slider', 'spinner', 'slider_bar') else '')
        if row['kind'] in ('slider', 'spinner', 'slider_bar'):
            value = str(max(float(row['minimum'] or 0), min(float(row['maximum'] or 1), float(value or 0))))
        state_lines += ['s[%d].available = s[%d].enabled = true;' % (i, i), 's[%d].value = %s;' % (i, quote(value)),
                        's[%d].label = %s;' % (i, quote(row['label'])), 's[%d].resettable = %s;' % (i, 'true' if row['binding'] and row['kind'] != 'panel' else 'false'),
                        's[%d].checked = %s;' % (i, 'true' if value.lower() in ('true', '1') else 'false')]
        for field in ('minimum', 'maximum', 'increment'):
            if row[field]: state_lines += ['s[%d].%s = %sf;' % (i, field, str(float(row[field])))]
        for choice in row['choices']:
            selected = choice['value'].lower() == value.lower()
            state_lines += ['s[%d].choices.push_back({%s, %s, %s});' % (i, quote(choice['label']), str(choice['enabled']).lower(), str(selected).lower())]
        # An illustrative changed account row, to exercise scope/reset treatment.
        if row['binding'] == 'DoNotDisturbModeResponse':
            state_lines += ['s[%d].modified = true; s[%d].value = "I am away. I will reply when I return.";' % (i, i)]
        if row['binding'] == 'RenderVKRayTracing':
            state_lines += ['s[%d].modified = s[%d].pendingRestart = true;' % (i, i)]
    include = args.out / 'visual-states.inc'; include.write_text('\n'.join(state_lines))
    source = args.out / 'visual.cpp'
    source.write_text(r'''
#include "ssnewuiprefslayout.h"
#include "ssnewuiprefsview.h"
#include "ssnewuiwindowdocs.h"
#include <fstream>
#include <regex>
#include <filesystem>
using namespace ssprefs;
void replace(std::string& text,const std::string& from,const std::string& to) {
 size_t at=0; while((at=text.find(from,at))!=std::string::npos){text.replace(at,from.size(),to);at+=to.size();}
}
int main(int argc,char** argv) {
 if(argc!=2)return 2;
 std::vector<State> s(std::size(kPlacements));
#include "visual-states.inc"
 std::filesystem::path output=argv[1];
 for (size_t scene=0;scene<std::size(kAreas)+3;++scene) {
  Filter f; f.area=kAreas[scene<std::size(kAreas)?scene:0];
  std::string name="area-"+std::to_string(scene);
  if(scene==std::size(kAreas)){f.query="shadow";name="search-shadow";}
  if(scene==std::size(kAreas)+1){f.changedOnly=true;name="changed";}
  if(scene==std::size(kAreas)+2){f.scope=Scope::Account;f.query="response";name="account-search";}
  std::string doc=SSNewUIWindowDocs::kPrefsRml;
  std::string sidebar;for(size_t i=0;i<std::size(kAreas);++i)sidebar+=button(kAreas[i],"",true,f.area==kAreas[i]?"on":"");
  replace(doc,"<div id=\"prefsSidebar\"></div>","<div id=\"prefsSidebar\">"+sidebar+"</div>");
  replace(doc,"<div id=\"prefsRows\" role=\"tabpanel\" aria-label=\"Selected settings collection\"></div>","<div id=\"prefsRows\">"+body(kPlacements,s,f,0,64)+"</div>");
  std::string groups;std::string previous;
  for(auto index:select(kPlacements,s,f)){const auto& p=kPlacements[index];const std::string key=std::string(p.area)+"/"+p.group;if(key!=previous&&!isChrome(p)){groups+=button(p.group,"");previous=key;}}
  replace(doc,"<div id=\"prefsGroups\" role=\"tablist\" aria-label=\"Settings collections\"></div>","<div id=\"prefsGroups\">"+groups+"</div>");
  replace(doc,"{{heading}}",f.query.empty()?(f.changedOnly?"Changed from default":escape(f.area)):"Search all settings");
  replace(doc,"{{summary}}",std::to_string(select(kPlacements,s,f).size())+" controls · shipped defaults and illustrative changes");
  replace(doc,"{{status}}","Inert fixture · production layout and rows · no viewer settings read or written");
  replace(doc,"{{preset}}","Modified");replace(doc,"<whead/>","<div class=\"whead\"><span class=\"title\">Settings</span></div>");replace(doc,"<whead>","<div class=\"whead\"><span class=\"title\">Settings</span>");replace(doc,"</whead>","</div>");replace(doc,"<wgrip/>","");
  replace(doc,"data-model=\"prefs\"","id=\"mock\"");
  replace(doc,"<body class=\"window\">","<body class=\"window\" style=\"left: 120dp; top: 54dp; width: 1360dp; height: 960dp;\">");
  if(f.area!=kAreas[0]||!f.query.empty()||f.changedOnly)doc=std::regex_replace(doc,std::regex("<div id=\"prefsPresets\"[\\s\\S]*?</div>"),"");
  if(f.scope==Scope::Account)replace(doc,"<option value=\"account\">","<option value=\"account\" selected=\"selected\">");
  if(f.changedOnly)replace(doc,"<button class=\"btn\" data-class-on=\"changedOnly\"","<button class=\"btn on\" data-class-on=\"changedOnly\"");
  replace(doc,"id=\"prefsSearch\"","id=\"prefsSearch\" value=\""+escape(f.query)+"\"");
  doc=std::regex_replace(doc,std::regex(" data-(?:event-[a-z]+|class-[a-z]+|value|if)=\"[^\"]*\""),"");
  std::ofstream(output/(name+".rml"))<<doc;
 }
}
''')
    executable = args.out / 'visual-generator'
    subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0', '-I' + str(ROOT / 'indra/newview'),
                    str(source), '-o', str(executable)], check=True)
    documents = args.out / 'rml'; documents.mkdir(exist_ok=True)
    subprocess.run(['nice', '-n', '19', str(executable), str(documents)], check=True)
    for path in documents.glob('*.rml'):
        text = path.read_text()
        assert 'data-model=' not in text and 'data-event-' not in text and '{{' not in text
        ET.fromstring(text)
    print('Production Preferences inert samples:', len(list(documents.glob('*.rml'))), 'in', documents)


if __name__ == '__main__':
    main()
