#include "ssnewuisettingsview.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <map>
using namespace sssettings;
int main(){
 DebugIndex idx;for(size_t i=0;i<5000;++i){std::string name="RenderTest"+std::to_string(i);idx.keys.push_back({name,i%2?"Lighting control":"Network setting","base","F32",ssprefs::fold(name+" "+(i%2?"Lighting control":"Network setting")),i,i%3==0});}
 idx.filter();assert(idx.matches.size()==5000);idx.query="LIGHTING";idx.filter();assert(idx.matches.size()==2500);idx.move(200);assert(idx.selected==200&&idx.first+idx.pageSize>idx.selected);idx.query="no setting matches this";idx.filter();assert(idx.matches.empty());idx.move(1);idx.query="";idx.nondefault=true;idx.filter();assert(idx.matches.size()==1667);idx.keys[idx.matches[0]].hidden=true;idx.filter();assert(idx.matches.size()==1666);
 const auto start=std::chrono::steady_clock::now();for(int i=0;i<100;++i){idx.query=i%2?"render":"light";idx.filter();}const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
 // Graph stability (perf-page item 1): ~100 Hz noisy frames. Fixed-boundary buckets: evaluated
 // 8 ms apart, every completed bucket keeps its value (the line only slides), the axis does not move.
 {ssmetrics::Series noisy;unsigned seed=7;for(int i=0;i<9000;++i){seed=seed*1103515245u+12345u;const double jitter=double((seed>>16)%1000)/1000.;noisy.append({i*.01,10.+jitter*2.,ssmetrics::Validity::Valid,0});}
  const auto wa=window(firstSampleAt(noisy,80.),80.),wb=window(firstSampleAt(noisy,80.008),80.008);assert(!wa.filling());
  const auto pa=buckets(noisy,wa),pb=buckets(noisy,wb);assert(pa.size()==pb.size()&&pa.size()<=graphPoints);
  for(size_t i=0;i+1<pa.size();++i){assert(pa[i].count==pb[i].count&&pa[i].mean==pb[i].mean);assert(std::abs((pa[i].x-pb[i].x)*wa.span-.008)<1e-6||pa[i].x==0||pb[i].x==0);}
  Scale scale;scale.update(plottedTop(pa),4,80);const double ceiling=scale.ceiling;assert(ceiling==15.);for(int k=0;k<50;++k)scale.update(plottedTop(buckets(noisy,window(0,80.+k*.1))),4,80.+k*.1);assert(scale.ceiling==ceiling);
  // one 120 ms hitch is a spike mark, never a rescale
  noisy.samples[8950].value=120.;const auto ph=buckets(noisy,window(0,89.99));scale.update(plottedTop(ph),4,89.99);assert(scale.ceiling==ceiling);bool marked=false;for(const auto& p:ph)marked=marked||spike(p);assert(marked);
  assert(spikeBars(ph,scale.ceiling,500,130).size()==2);   // one bar: {top, bottom}
  // a sustained rise grows the axis at once; a fall shrinks it only after 5 s
  scale.update(30,4,91);assert(scale.ceiling==40.);scale.update(10,4,92);assert(scale.ceiling==40.);scale.update(10,4,96);assert(scale.ceiling==40.);scale.update(10,4,97.1);assert(scale.ceiling==15.);}
 // Frame generation (owner, 2026-11-25): paced real frames alternate 17 / 28.8 ms with a 37 ms frame
 // every 0.35 s around a steady ~23 ms. The old mean rule marked every bucket; now none is a spike,
 // while a real 80 ms hitch still is.
 {ssmetrics::Series fg;int k=0;for(double at=0;at<60;++k){double ms=k%2?28.8:17.;if(k%15==7)ms=37.;if(k==1300)ms=80.;fg.append({at,ms,ssmetrics::Validity::Valid,0});at+=ms/1000.;}
  const auto pts=buckets(fg,window(0,59.9));int spikes=0,oldRule=0;double hitchAt=-1;for(const auto& s:fg.samples)if(s.value==80.)hitchAt=s.at;
  for(const auto& p:pts){if(p.count&&p.peak>=p.mean*1.5&&p.peak-p.mean>=2.)++oldRule;if(spike(p)){++spikes;assert(p.peak==80.);}}
  assert(oldRule>60&&spikes==1&&hitchAt>0);}
 // Left-to-right fill (item 7): 12 s retained -> first sample at the left edge, "now" at 20%.
 {ssmetrics::Series young;for(int i=0;i<=120;++i)young.append({100.+i*.1,12.,ssmetrics::Validity::Valid,0});const auto w=window(firstSampleAt(young,112.),112.);assert(w.filling()&&std::abs(w.nowX-.2)<1e-9&&w.begin==100.);
  const auto p=buckets(young,w);assert(p.front().x==0.&&p.back().x<=.2+1e-9);const auto axis=timeAxis(w);assert(axis.left=="−12 s"&&!axis.showLeft&&std::abs(axis.nowX-.2)<1e-9);
  int drawn=0;for(const auto& v:polyline(p,15,500,130)){++drawn;assert(v.x>=0&&v.x<=100.+1e-6&&v.y>=0&&v.y<=130);}assert(drawn>10);
  const auto full=window(firstSampleAt(young,200.),200.);assert(!full.filling()&&full.begin==140.);}
 // Readings are labelled, never "X / Y" (items 2 and 5); units scale.
 {std::map<std::string,ssmetrics::Reading> r;auto put=[&](const char* id,double v){r[id].sample={1,v,ssmetrics::Validity::Valid,0};};put("rss",6.2);put("vram",13.7);put("budget",16.73);put("available",172.4);put("net:in",2100);put("net:out",96);put("net:loss",.2);put("cpu",5.2);put("wait",6.8);put("present",.3);put("sleep",0);
  auto read=[&](const char* id){return r[id];};ssmetrics::Series none;
  auto memory=familyText(families[4],read,none,1);assert(memory.first=="RAM 6.2 GB"&&memory.second=="VRAM 13.7 GB"&&memory.extra.find("VRAM 16.7 GB")!=std::string::npos);
  auto network=familyText(families[3],read,none,1);assert(network.first=="Down 2.1 MB/s"&&network.second=="Up 96 KB/s");
  auto cpu=familyText(families[1],read,none,1);assert(cpu.first=="Work 5.2 ms"&&cpu.second=="Waits 6.8 ms");
  assert(format(Unit::Gib,.5)=="512 MB"&&format(Unit::Ms,15,true)=="15 ms"&&niceCeiling(11.5)==15.&&niceCeiling(41)==50.);}
 // Memory breakdown (item 3): VRAM rows partition usage, sorted descending.
 {VramInput v;v.valid=true;const double mb=1048576.;v.usage=11927*mb;v.budget=17137*mb;v.tracked=10854*mb;v.swapchain=96*mb;v.overhead=977*mb;v.categories={{"tex",1169*mb},{"targets",4391*mb},{"denoise",3028*mb},{"geom",443*mb},{"ui",244*mb},{"mirror",0}};
  v.details={{"targets","giRadiance",900*mb},{"targets","rtReflRecords",600*mb},{"denoise","dnSpecHistory",1500*mb}};
  auto list=vramList(v);double sum=0,previous=1e30;for(size_t i=0;i<list.rows.size();++i){if(list.rows[i].depth)continue;sum+=list.rows[i].bytes;assert(previous>=list.rows[i].bytes);previous=list.rows[i].bytes;}
  // parts sit under their parent and, with "Everything else here", add up to it
  assert(list.rows[1].depth==1&&list.rows[1].label=="giRadiance"&&list.rows[3].label=="Everything else here"&&std::abs(list.rows[1].bytes+list.rows[2].bytes+list.rows[3].bytes-list.rows[0].bytes)<1);assert(std::abs(sum-v.usage)<1);assert(list.rows.front().label=="Render targets and history");for(const auto& row:list.rows)assert(row.label!="Mirrors");
  RamInput ram;ram.valid=true;ram.rss=2014*mb;ram.textureCopies=83*mb;ram.meshStore=274*mb;auto r=ramList(ram);assert(r.heading=="RAM 2.0 GB · process (RSS)"&&r.rows.size()==2&&r.rows[0].label=="Mesh geometry store");}
 // Slider values read in their units (phase 2): the owner's 101 / 66 read "No limit"; mid-range complexity in ARC.
 {auto at=[](const char* binding,double value,float minimum,float maximum,float step){ssprefs::Placement p{};p.binding=binding;p.kind="slider";ssprefs::State st;st.minimum=minimum;st.maximum=maximum;st.increment=step;st.value=std::to_string(value);return ssprefs::numericCaption(p,st);};
  assert(at("IndirectMaxComplexity",101,1,101,1)=="No limit");assert(at("IndirectMaxComplexity",1,1,101,1)=="20,000");assert(at("IndirectMaxComplexity",100,1,101,1)=="350,000");
  assert(at("IndirectMaxNonImpostors",66,1,66,1)=="No limit");assert(at("IndirectMaxNonImpostors",12,1,66,1)=="12 avatars");
  assert(at("RenderAvatarLODFactor",.5,0,1,.125)=="50%");assert(at("RenderFarClip",256,8,4096,8)=="256 m");assert(at("RenderFPSLimit",0,0,240,1)=="No limit");assert(at("RenderFPSLimit",60,0,240,1)=="60 FPS");
  assert(at("RenderVolumeLODFactor",1.25,0,8,.125)=="1.25×"&&at("RenderExposure",1,.5,4,.1)=="1.0×");assert(at("RenderMaxPartCount",8192,0,8192,256)=="8192 particles");}
 // Pass tree (item 6): envelopes / sums never enter it; groups are sums of their passes; queues separate.
 // (Was: largest-child group values with q_async_busy as a leaf -- replaced by the owner's 2026-11-24 report.)
 {std::vector<ActivePass> passes={{"g_defer_shadowvis",false,7.5,.1},{"g_defer_shadowsel",false,2.4,.1},{"p_dlssrr",false,6.8,.1},{"q_async_busy",true,7.3,.1},{"probe_frame",false,.4,.1},{"g_gtao_half",true,.87,.1},{"c_vol_integrate",true,.29,.1},{"p_bloom",false,50.,2.},{"g_sky",false,0.,.1}};
  std::set<std::string> expanded;std::vector<TreeNode> tree;for(int i=0;i<10;++i){tree=passTree(passes,expanded);for(const auto& n:tree)if(!n.leaf)expanded.insert(n.id);}
  double graphics=-1,async=-1;int leaves=0;for(const auto& n:tree){if(n.depth==0)(n.async?async:graphics)=n.ms;if(n.leaf){++leaves;assert(n.pass!="q_async_busy"&&n.pass!="probe_frame"&&n.pass!="p_bloom"&&n.pass!="g_sky");}}
  assert(leaves==5&&std::abs(graphics-16.7)<1e-9&&std::abs(async-1.16)<1e-9&&tree[0].label=="Graphics queue");
  for(const auto& parent:tree)if(!parent.leaf){double sum=0;for(const auto& child:tree)if(child.parent==parent.id)sum+=child.ms;assert(std::abs(sum-parent.ms)<1e-9);}
  const auto note=excludedPasses(passes);assert(note.find("Async segment work sum 7.3 ms")!=std::string::npos&&note.find("All probe work per frame")!=std::string::npos);}
 auto body=performanceShell();assert(body.find("family-gpu")!=std::string::npos&&body.find("metricPage(")==std::string::npos);assert(body.find("<slgraph id=\"graph-frame\"")!=std::string::npos&&body.find("line-frame-0")==std::string::npos&&body.find("key-frame-spike")!=std::string::npos&&body.find("memoryBreakdown")!=std::string::npos&&body.find(" / ")==std::string::npos);auto debug=debugShell();assert(debug.find("debug-row-23")!=std::string::npos&&debug.find("debug-row-24")==std::string::npos);assert(debug.find("debugNumber(")==std::string::npos&&debug.find("debugString(ev.value)")==std::string::npos&&debug.find("debugNotation(ev.value)")==std::string::npos&&debug.find("debugRange\" class=\"range\" type=\"range\" data-event-change=\"debugNumber")==std::string::npos);assert(debug.find("id=\"debugApply\"")!=std::string::npos&&debug.find("debugApply()")!=std::string::npos&&debug.find("debugEdited()")!=std::string::npos);auto about=aboutCard("support","Version","Long text\nSecond line");assert(about.find("about-measure")!=std::string::npos&&about.find("readonly")!=std::string::npos);
 // Debug description fold (owner r6): a comment longer than three lines folds with "Show more"; a short one gets
 // neither the fold nor the link; what the user opened stays open across selections and a rebuilt shell.
 {const float line=20.f;const auto npos=std::string::npos;
  const auto shortOne=descriptionFold(3*line,line,false);assert(!shortOne.folded&&!shortOne.link);
  assert(!descriptionFold(3*line+4.f,line,false).link);   // rounding, not a fourth line
  const auto longOne=descriptionFold(7*line,line,false);assert(longOne.folded&&longOne.link&&std::string(longOne.label)=="Show more");
  const auto opened=descriptionFold(7*line,line,true);assert(!opened.folded&&opened.link&&std::string(opened.label)=="Show less");
  assert(!descriptionFold(7*line,0.f,false).link&&!descriptionFold(7*line,0.f,false).folded);   // not laid out yet: no guess
  DescriptionFolds folds;folds.toggle("base/RenderFarClip");assert(folds.expanded("base/RenderFarClip")&&!folds.expanded("base/Other")&&!folds.expanded("account/RenderFarClip"));
  const auto rebuilt=debugShell();assert(folds.expanded("base/RenderFarClip")&&descriptionFold(7*line,line,folds.expanded("base/RenderFarClip")).link);
  folds.toggle("base/RenderFarClip");assert(!folds.expanded("base/RenderFarClip"));
  const auto fold=rebuilt.find("id=\"debugCommentFold\" class=\"debug-comment\""),text=rebuilt.find("id=\"debugComment\" class=\"debug-comment-text\""),more=rebuilt.find("id=\"debugMore\" class=\"link debug-more\""),boolean=rebuilt.find("id=\"debugBoolean\"");
  assert(fold!=npos&&text>fold&&more>text&&boolean>more);   // the link under the text, outside the value controls
  const auto link=rebuilt.substr(more,rebuilt.find("</span>",more)-more);assert(link.find("data-event-click=\"debugMore()\"")!=npos&&link.find("display:none")!=npos&&link.find("Show more")!=npos);
  const std::string sheet=css;assert(sheet.find(".debug-comment.folded { max-height:60dp; overflow:hidden; }")!=npos&&sheet.find(".debug-comment-text { white-space:pre-wrap; line-height:20dp; }")!=npos);
  assert(sheet.find(".debug-more {")!=npos&&sheet.find(".debug-more {")==sheet.find(".debug-more { display:inline-block;"));
 }
 std::cout<<"Round3 CPU PASS: 5000-key immediate indexed filtering (100 filters "<<ms<<" ms), virtual selection, stable fixed-bucket graphs that fill left to right, labelled readings, memory breakdown, envelope-free summed pass tree and selectable content-height cards; long debug descriptions fold to three lines with Show more\n";
}
