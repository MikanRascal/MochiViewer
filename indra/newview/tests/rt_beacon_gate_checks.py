#!/usr/bin/env python3
"""Execute production GI admission and beacon publication across recording/epoch transitions."""
from pathlib import Path
import argparse,subprocess,tempfile,resource
from rt_beacon_mode_checks import function
resource.setrlimit(resource.RLIMIT_CORE,(0,0))
p=argparse.ArgumentParser();p.add_argument('root',type=Path);p.add_argument('--ref');a=p.parse_args()
def read(path):
 return subprocess.check_output(['git','-C',str(a.root),'show',a.ref+':'+path],text=True) if a.ref else (a.root/path).read_text()
r=read('indra/newview/vkgfx/llcleanrenderervk.cpp');g=read('indra/newview/vkgfx/llcleangivk.cpp')
ready=function(r,'bool LLCleanRendererVK::rtBcReady(') if 'bool LLCleanRendererVK::rtBcReady(' in r else 'bool LLCleanRendererVK::rtBcReady(bool,bool) const {return true;}'
record=function(g,'void LLCleanRendererVK::recordGI(');record=record[:record.index('    // (#1608 STEREO)')]+ '}\n'
# Retain the actual admission branch, history hold and beginFrame transaction.
frame=function(r,'void LLCleanRendererVK::rtBcFrameBegin(')
trace=function(g,'bool LLCleanRendererVK::giTraceReady(')
cpp=r'''
#include <cstdint>
#include <cassert>
#include <cstdio>
using VkPipeline=uint64_t;using VkCommandBuffer=uint64_t;
constexpr uint64_t VK_NULL_HANDLE=0;
constexpr uint32_t VK_STRUCTURE_TYPE_MEMORY_BARRIER_2=0,VK_STRUCTURE_TYPE_DEPENDENCY_INFO=0;
constexpr uint64_t VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT=1,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT=2;
constexpr uint64_t VK_ACCESS_2_TRANSFER_WRITE_BIT=1,VK_ACCESS_2_SHADER_STORAGE_READ_BIT=2,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT=4;
struct VkMemoryBarrier2{uint32_t type;uint64_t srcStageMask=0,srcAccessMask=0,dstStageMask=0,dstAccessMask=0;};
struct VkDependencyInfo{uint32_t type;uint32_t memoryBarrierCount=0;VkMemoryBarrier2* pMemoryBarriers=nullptr;};
uint32_t current=1,writes=0;
uint32_t vkAddrCurrentFrame(){return current;}
void vkCmdPipelineBarrier2(uint64_t,VkDependencyInfo*){}
void vkCmdUpdateBuffer(uint64_t,uint64_t,uint64_t,uint64_t,const void*){++writes;}
struct GpuBuffer{uint64_t buffer=0,address=0,size=0;void* mapped=nullptr;};
struct Dn{int begins=0;uint32_t parity=7;bool allocated()const{return true;}uint32_t width()const{return 32;}uint32_t height()const{return 24;}
 void beginFrame(uint32_t,uint32_t){++begins;parity^=1;}};
struct Surf{unsigned layer(){return 0;}unsigned frame(){return 0;}};
struct RT{bool tlasValid(){return true;}uint64_t consumerSet(){return 1;}};
struct VKDeferPush{};
struct Job{bool active=false;bool pending()const{return active;}};
namespace llcleanvq{constexpr uint32_t kLayoutLayers=2u;}
struct LLCleanRendererVK{
 static constexpr uint32_t kRtBcKernels=11,kRtBcArmFrames=4,kRtBcSlots=1024,kRtBcMagic=0x1128beac,kLgBcWord=60,kOdCounterBytes=256;
 bool mRtBcNow=false;Job mRtBcJob;uint32_t mRtBcMode=1,mRtBcMask=0x7ff,mRtBcArmed=0,mRtBcTag=0;
 uint32_t mRtBcRecordingFrame=~0u,mRtBcRecordingMode=0;uint64_t mRtBcRecordingAddress=0;
 VkPipeline mRtBcPipe[11]={};GpuBuffer mRtBc,mOdCounter;
 bool mRtReflNow=false,mRtSplitNow=false,mGiNow=true,mGiSplitNow=true,mGiShadeSplitNow=true,mPdnNow=false,mGiTraceBegun=false;
 struct Note{uint32_t frame=0,tag=0,bcMode=0;bool rtRefl=false,rtSplit=false,gi=false,giSplit=false,giShadeSplit=false,pdn=false,bcNow=false;}mRtBcNotes[4];
 using RtBcFrameNote=Note;uint32_t mRtBcNoteN=0;
 Dn* mGiDn;Surf* mDnSurf=nullptr;RT* mRT;VkPipeline mRtReflLayout=1;
 GpuBuffer mGiHit{3};uint32_t mViewCount=1;int holds=0;
 struct Prep{bool headersDone=true,giLists=true;uint64_t giBuffer=3;uint32_t giWidth=32,giHeight=24,giViews=1;}mLightPrep;
 bool giSplitReady(uint32_t,uint32_t)const{return true;}
 static constexpr uint32_t VQR_GI=1; // (#1678 round 8: the GI ray-request region -- always admitted here)
 bool visQueueEnsure(uint32_t,uint64_t,uint32_t,uint32_t){return true;}bool mGiTransmitOn=false;
 uint32_t giEntries()const{return 32u*24u;}   // (#1713 A7: the texels + the layer receivers -- none here)
 uint32_t giTraceW()const{return 32u;}uint32_t giTraceH()const{return 24u;}
 struct GiCfg{uint32_t hitShadow=1;};GiCfg giCfg()const{return {};}
 void giHoldHistory(uint64_t){++holds;}
 bool rtBcReady(bool,bool)const;void rtBcFrameBegin(uint64_t);bool giTraceReady()const;
 void recordGI(uint64_t,const VKDeferPush&,uint32_t,bool);
};
'''+ready+frame+trace+record+r'''
int main(){
 Dn dn;RT rt;LLCleanRendererVK r{};r.mGiDn=&dn;r.mRT=&rt;
 auto attempt=[&](bool admitted){r.mGiTraceBegun=false;int old=dn.begins;auto parity=dn.parity;r.recordGI(1,{},0,false);
  assert(dn.begins==old+(admitted?1:0));if(!admitted)assert(dn.parity==parity && !r.mGiTraceBegun);};
 // Actual first-GI admission must fail closed before a normal LIGHT can execute.
 attempt(false);
 for(auto& pipe:r.mRtBcPipe)pipe=1;
 r.mRtBc={1,0x100000,4096,&r};r.mOdCounter={2,0,256,nullptr};
 for(unsigned k=0;k<4;++k){r.mRtBcNow=false;r.rtBcFrameBegin(1);attempt(false);++current;}
 assert(r.mRtBcArmed==4 && writes==8);
 r.mRtBcNow=true;attempt(false); // global ready / prior frame address is insufficient
 r.rtBcFrameBegin(1);attempt(true);
 r.mRtBcPipe[9]=0;attempt(false);r.mRtBcPipe[9]=1;
 r.mRtBcJob.active=true;attempt(false);r.mRtBcJob.active=false;
 ++current;attempt(false); // previous recording cannot admit this one
 r.mOdCounter={};r.rtBcFrameBegin(1);attempt(false); // transient address publication failure
 r.mOdCounter={2,0,256,nullptr};r.rtBcFrameBegin(1);attempt(true);
 r.mRtBcMode=2;r.mRtBcMask=9;r.rtBcFrameBegin(1);attempt(false); // reflection-only never normal GI
 assert(r.rtBcReady(false,true));
 r.mRtBcMode=1;r.mRtBcMask=0x7ff;attempt(false); // settings change: old stamp invalid
 r.rtBcFrameBegin(1);attempt(true);
 r.mRtBc.address+=4096;attempt(false); // resource generation/backing mismatch
 r.mRtBcArmed=0;r.mRtBcNow=false;attempt(false); // device recovery
 r.mRtBcMode=0;attempt(true);
 std::puts("PASS actual GI admission + beacon publication: unbound, 3/4, stale frame/BDA/mode, missing twin, pending job, transient failure, recovery, mode2 hold; held parity unchanged");
}
'''
with tempfile.TemporaryDirectory() as td:
 src=Path(td)/'gate.cpp';exe=Path(td)/'gate';src.write_text(cpp)
 subprocess.run(['g++','-std=c++17','-O1','-fsanitize=address,undefined',str(src),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
