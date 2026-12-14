#!/usr/bin/env python3
"""Inert fixtures of the Settings window's "Report a problem" page (formerly Logs & Reports), and of
every other settings section's tabs (they share the row builder and the document's styles).

The production document (SSNewUIWindowDocs::kPrefsRml + sssettings::document's styles) with #prefsRows
filled as the page fills it (ssnewuiprefs.cpp): the screenshot preview (ssprefs::screenshotPreview)
followed by ssprefs::compactBody over the shipped defaults (settings_compact_fixtures.state_lines),
with realistic, explicitly synthetic report content: system information, a long log tail, the
attach rows, the performance capture row, the crash-report variant and the other tabs. Nothing is
read from a viewer, a log or a setting.

Every scene is written in each column count ("settings-logs-c1-", "-c2-", "-c3-"); the renderer prints
#prefsRows' width in pixels, which is what the viewer's ssprefs::columnsFor reads, and
settings_logs_render.py keeps the variant that gives. The sections' scenes ("sec-<section>-<tab>") use
the shipped defaults, with a few settings marked changed so the changed dot is drawn. The dedicated
pages (Performance, Debug settings, About Slipstream) are not built from these rows.

    python3 -I scripts/ui/settings_logs_fixtures.py --out /path/outside/the/worktree
"""
import argparse
import json
import os
import struct
import subprocess
import sys
import xml.etree.ElementTree as ET
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from prefs_catalog import ROOT  # noqa: E402
from prefs_catalog import CATALOG  # noqa: E402
from prefs_visual_fixtures import defaults  # noqa: E402

# Rows shown as changed from their defaults (the changed dot), as settings_graphics_states.py marks them.
CHANGED = {'RenderAvatarComplexityMode', 'IndirectMaxComplexity', 'IndirectMaxNonImpostors', 'RenderFarClip', 'RenderVKGI',
           'ChatFontSize', 'UIScaleFactor', 'AudioLevelMaster'}


def state_lines():
    """C++ statements filling std::vector<State> s with the shipped defaults (inert fixtures)."""
    data = json.loads(CATALOG.read_text())
    global_values = defaults('settings.xml')
    account_values = defaults('settings_per_account.xml')
    q = lambda value: json.dumps(str(value), ensure_ascii=True)  # noqa: E731
    lines = []
    for i, row in enumerate(data['controls']):
        values = account_values if row['scope'] == 'account' else global_values
        value = row['label'] if row['kind'] == 'text' else values.get(row['binding'], 'false' if row['kind'] in ('check_box', 'button') else '0')
        lines += [f's[{i}].available=s[{i}].enabled=true;', f's[{i}].value={q(value)};',
                  f's[{i}].checked={str(value.lower() in ("true", "1")).lower()};',
                  f's[{i}].resettable={str(bool(row["binding"]) and row["kind"] != "panel").lower()};',
                  f's[{i}].modified={str(row["binding"] in CHANGED).lower()};']
        for field in ('minimum', 'maximum', 'increment'):
            if row[field]:
                lines.append(f's[{i}].{field}={float(row[field])}f;')
        for choice in row['choices']:
            lines.append('s[%d].choices.push_back({%s,%s,%s,-1,%s});' % (i, q(choice['label']), str(choice['enabled']).lower(),
                                                                         str(choice['value'].lower() == value.lower()).lower(), q(choice['value'])))
    return lines

SHOT = 'settings-logs-shot.png'

GENERATOR = r'''
#include "ssnewuiprefslayout.h"
#include "ssnewuiprefsreport.h"
#include <cctype>
#include "ssnewuiwindowdocs.h"
#include "ssnewuisettingsview.h"
#include <filesystem>
#include <fstream>
#include <regex>
using namespace ssprefs;
static void replace(std::string& text,const std::string& from,const std::string& to){size_t at=0;while((at=text.find(from,at))!=std::string::npos){text.replace(at,from.size(),to);at+=to.size();}}
static std::string systemInfo()
{
 return "version: 1.6.0.123456 (Slipstream Test)\nchannel: Slipstream Test\nbuild_id: 123456\ngit_sha: 0123456789abcdef0123456789abcdef01234567\n"
        "os: Linux 6.18.2-arch1-1 x86_64 (glibc 2.42)\ncpu: AMD Ryzen 9 7950X 16-Core Processor (32 threads, 4500 MHz)\nmemory: 64 GB\n"
        "gpu: NVIDIA GeForce RTX 3060/PCIe/SSE2 (driver 580.105.08, Vulkan 1.4.312)\nvram: 12288 MB\ndisplay: 3840x2160 @ 60 Hz, UI scale 1.5\n"
        "renderer: Vulkan, deferred, shadows 2, reflections probes 3, GI on\ngraphics_quality: High (4), draw distance 256 m, max non-impostors 16\n"
        "region_server: Second Life Server 2025-11-20.123456\nvoice: WebRTC\nlocale: en_GB.UTF-8";
}
static std::string slug(const std::string& text){std::string out;for(char c:text){if(std::isalnum((unsigned char)c))out+=char(std::tolower((unsigned char)c));else if(!out.empty()&&out.back()!='-')out+='-';}while(!out.empty()&&out.back()=='-')out.pop_back();return out;}
static std::string logTail(int lines)
{
 std::string out;
 const char* kinds[]={"INFO #Texture# fetched 1024x1024 discard 0 in 0.42 s","WARNING #VKPerf# frame 41.7 ms over budget (gpu 39.2 ms, main 12.1 ms)","INFO #Messaging# circuit 0.0.0.0:0 ping 92 ms","INFO #AppInit# texture cache 2048 MB, 18,432 entries","WARNING #Mesh# LOD 2 of mesh <id> missing, retry 1"};
 for(int i=0;i<lines;++i){char stamp[48];std::snprintf(stamp,sizeof(stamp),"2026-11-28T14:%02d:%02dZ ",(i/60)%60,i%60);out+=std::string(stamp)+kinds[i%5]+"\n";}
 return out;
}
int main(int argc,char** argv){
 if(argc!=3)return 2;const std::filesystem::path out=argv[1];const std::string shot=argv[2];
 std::vector<State> s(std::size(kPlacements));
#include "logs-states.inc"
 const std::string kReport="Report a problem";
 struct Scene{std::string name,area,tab;bool crash;bool shotReady;std::string problem;};
 std::vector<Scene> scenes={{"report",kReport,"Report a problem",false,true,""},{"report-waiting",kReport,"Report a problem",false,false,""},
                       {"report-gaveup",kReport,"Report a problem",false,false,"The preview could not be shown (the picture did not reach the graphics card). The screenshot is still attached."},
                       {"crash",kReport,"Report a problem",true,false,""},
                       {"payload",kReport,"Payload preview",false,true,""},{"followup",kReport,"My reports and follow-up",false,true,""},{"usage",kReport,"Usage statistics",false,true,""}};
 // Every other settings section, each tab (a section of one tab has no strip; its one tab is its page).
 for(const char* area:kAreas){
  const std::string a=area;
  if(a==kReport||a=="Performance"||a=="Debug settings"||a=="About Slipstream")continue;
  for(const auto& tab:tabs(kPlacements,s.size(),a))scenes.push_back({"sec-"+slug(a)+"-"+slug(tab),a,tab,false,true,""});
 }
 for(const auto& scene:scenes)for(int columns:{1,2,3}){
  std::vector<State> st=s;
  for(size_t i=0;i<st.size();++i){
   const auto& p=kPlacements[i];const std::string name=p.name,owner=p.owner;
   if(owner=="report_bug"){
    if(name=="summary")st[i].value=scene.crash?"Crash: ":"Mesh avatars turn into grey blobs after a teleport to a busy region";
    if(name=="description")st[i].value="After teleporting from Bay City to a busy club the avatars around me stayed grey for about two minutes.\nTextures on the floor loaded, but every rigged mesh body and head stayed untextured until I moved the camera away and back.\nI expected them to load within a few seconds like the rest of the scene.";
    if(name=="steps")st[i].value="1. Log in at a quiet region.\n2. Teleport to a region with 30+ avatars.\n3. Wait; watch the rigged mesh bodies.";
    if(name=="avatar")st[i].value="Example Resident";
    if(name=="system_info"){st[i].readOnly=true;st[i].enabled=false;st[i].value=systemInfo();}
    if(name=="payload"){st[i].readOnly=true;st[i].enabled=false;st[i].value="{\n  \"summary\": \"Mesh avatars turn into grey blobs after a teleport to a busy region\",\n  \"system\": {\n"+systemInfo()+"\n  },\n  \"log_excerpt\": \"\n"+logTail(400)+"\"\n}";}
    if(name=="attach_log"){st[i].label="Attach a log excerpt (412 lines from the viewer log, personal information removed)";st[i].checked=true;}
    if(name=="attach_perf"){st[i].checked=!scene.crash;}
    if(name=="perf_note")st[i].value=scene.crash?"For low frame rates or stutter: take a capture where it happens.":"Capture ready: 10 s at 41 fps (main thread 12.1 ms, GPU 23.9 ms), taken 2 min ago. It is attached.";
    if(name=="attach_screenshot")st[i].checked=!scene.crash;
    if(name=="screenshot_ui")st[i].checked=false;
    if(name=="screenshot_note")st[i].value=scene.crash?"No screenshot will be sent.":scene.shotReady?"World view, 1600x870, 212 KB. Taken when this window opened.":"World view, 1600x870, 212 KB. Taken when this window opened.";
    if(name=="status_text")st[i].value=scene.crash?"Previous session crashed after 5123 s. The log excerpt of that session is attached.":"";
    if(name=="tracker_link")st[i].value="Or, with an account: https://git.slipstreamviewer.org/sky_line/Slipstream/issues/new";
    if(name=="my_reports")st[i].choices={{"#1714 Mesh avatars stay grey after teleport · open · 2 replies",true,true,0},{"#1622 Snapshot to disk hangs at 4K · closed",true,false,1},{"#1560 Voice drops after region crossing · open",true,false,2}};
    if(name=="followup_comment")st[i].value="It happened again today at a different club; the log excerpt below is from that session.";
   }
   if(owner=="sl_telemetry"){
    if(name=="next_report"||name=="last_report"){st[i].readOnly=true;st[i].enabled=false;st[i].value="{\n  \"schema\": 3,\n  \"viewer\": \"1.6.0.123456\",\n  \"gpu\": \"NVIDIA GeForce RTX 3060\",\n  \"frames\": {\"p50_ms\": 16.6, \"p95_ms\": 24.1, \"p99_ms\": 41.7},\n  \"settings\": {\"RenderShadowDetail\": 2, \"RenderFarClip\": 256, \"RenderReflectionProbeDetail\": 3}\n}";}
    if(name=="queue_count")st[i].value="Reports waiting to send: 2";
   }
  }
  Filter f;f.area=scene.area;f.tab=scene.tab;
  // As ssnewuiprefs.cpp: the screenshot preview first, then the page's cards.
  ReportShot preview;preview.attach=!scene.crash;preview.source=scene.shotReady?shot:"";preview.problem=scene.problem;
  preview.waiting=!scene.crash&&!scene.shotReady&&preview.problem.empty();
  std::string body=screenshotPreview(f,preview)+compactBody(kPlacements,st,f,0,64,{},columns,-1);
  std::string doc=sssettings::document(SSNewUIWindowDocs::kPrefsRml);
  replace(doc,"<div id=\"prefsRows\" role=\"tabpanel\" aria-label=\"Selected settings collection\"></div>","<div id=\"prefsRows\" role=\"tabpanel\" aria-label=\"Selected settings collection\">"+body+"</div>");
  // As ssnewuiprefs.cpp's full pass: the side list, the tab strip (none for a section of one tab).
  replace(doc,"<div id=\"prefsSidebar\" role=\"navigation\" aria-label=\"Sections\"></div>","<div id=\"prefsSidebar\" role=\"navigation\" aria-label=\"Sections\">"+sidebar(f.area)+"</div>");
  const auto tabNames=tabs(kPlacements,st.size(),f.area);
  replace(doc,"<div id=\"prefsGroups\" role=\"tablist\" aria-label=\"Tabs\"></div>",tabNames.size()>1?"<div id=\"prefsGroups\" role=\"tablist\" aria-label=\"Tabs\">"+tabStrip(tabNames,f.tab)+"</div>":"<div id=\"prefsGroups\" class=\"none\" role=\"tablist\" aria-label=\"Tabs\"></div>");
  replace(doc,"<div id=\"prefsPresets\" data-if=\"graphics\"></div>","<div id=\"prefsPresets\" style=\"display: none;\"></div>");
  replace(doc,"<button id=\"prefsPrevious\"","<button style=\"display: none;\" id=\"prefsPrevious\"");
  replace(doc,"<button id=\"prefsNext\"","<button style=\"display: none;\" id=\"prefsNext\"");
  replace(doc,"{{heading}}",escape(f.area));
  replace(doc,"{{summary}}","");
  replace(doc,"{{changedCount}}","5");
  replace(doc,"{{footer}}","");
  replace(doc,"<whead/>","<div class=\"whead\"><span class=\"title\">Settings</span></div>");replace(doc,"<whead>","<div class=\"whead\"><span class=\"title\">Settings</span>");replace(doc,"</whead>","</div>");replace(doc,"<wgrip/>","");
  replace(doc,"data-model=\"prefs\"","id=\"mock\"");
  replace(doc,"<body class=\"window\">","<body class=\"window\" style=\"left: 60dp; top: 56dp; width: 1280dp; height: 860dp;\">");
  doc=std::regex_replace(doc,std::regex(" data-(?:event-[a-z]+|class-[a-z]+|attrif-[a-z]+|value|if)=\"[^\"]*\""),"");
  // The page scrolled by k viewports (the lab's settings-page attribute), so a long page is seen whole.
  const int pages=scene.tab=="Report a problem"?5:3;
  for(int page=0;page<pages;++page){
   std::string paged=doc;replace(paged,"<body class=\"window\" style=","<body class=\"window\" settings-page=\""+std::to_string(page)+"\" style=");
   for(const char* theme:{"dark","light"})
    std::ofstream(out/("settings-logs-c"+std::to_string(columns)+"-"+scene.name+"-"+theme+"-p"+std::to_string(page)+".rml"))<<paged;
  }
 }
}
'''


def png(path, width=320, height=174):
    """An explicitly synthetic picture standing in for the captured scene (sky, ground, a box)."""
    rows = []
    for y in range(height):
        row = bytearray([0])
        for x in range(width):
            if y < height * 0.55:
                r, g, b = 90 + y // 3, 140 + y // 4, 210
            else:
                r, g, b = 70 + x // 8, 110, 60
            if 120 <= x < 190 and 70 <= y < 130:
                r, g, b = 180, 120, 80
            row += bytes((r, g, b, 255))
        rows.append(bytes(row))
    raw = zlib.compress(b''.join(rows), 9)

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0))
                     + chunk(b'IDAT', raw) + chunk(b'IEND', b''))


def generate(root, out, icons):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    Path(icons).mkdir(parents=True, exist_ok=True)
    png(Path(icons) / SHOT)
    work = out / 'gen'
    work.mkdir(exist_ok=True)
    (work / 'logs-states.inc').write_text('\n'.join(state_lines()))
    source = work / 'logs-fixtures.cpp'
    source.write_text(GENERATOR)
    exe = work / 'logs-fixtures'
    env = dict(os.environ, TMPDIR=str(work))
    subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O1', '-I' + str(Path(root) / 'indra/newview'),
                    '-I' + str(Path(root) / 'indra/llcommon'), '-I' + str(work), str(source), '-o', str(exe)], env=env, check=True)
    subprocess.run(['nice', '-n', '19', str(exe), str(out), SHOT], env=env, check=True)
    for path in list(out.glob('settings-logs-*.rml')):
        text = path.read_text()
        assert 'data-model=' not in text and 'data-event-' not in text and '{{' not in text, path
        ET.fromstring(text)
    return sorted(out.glob('settings-logs-*.rml'))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--icons', type=Path, help='where the lab renderer reads images (default: --out/icons)')
    a = ap.parse_args()
    files = generate(ROOT, a.out, a.icons or a.out / 'icons')
    print('Report a problem + section fixtures:', len(files), 'in', a.out)


if __name__ == '__main__':
    main()
