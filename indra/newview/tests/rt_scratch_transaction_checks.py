#!/usr/bin/env python3
"""Execute production arena transactions with a fake Vulkan allocator/queue.

A device-idle wait drains submitted references, never recorded/unsubmitted ones.
The fixture compiles the real rtScratchLayout body, not a replacement state machine.
"""
import argparse
from pathlib import Path
import subprocess,tempfile,resource,re
resource.setrlimit(resource.RLIMIT_CORE,(0,0))
p=argparse.ArgumentParser();p.add_argument('root',type=Path);p.add_argument('--ref');p.add_argument('--case',choices=['grow','offset','fixed','shadow','shadow-fixed','both'],default='both');a=p.parse_args()
def read(path):
 return subprocess.check_output(['git','-C',str(a.root),'show',f'{a.ref}:{path}'],text=True) if a.ref else (a.root/path).read_text()
def function(text,start):
 b=text.index(start);e=text.index('{',b)+1;depth=1
 while depth:depth+=(text[e]=='{')-(text[e]=='}');e+=1
 return text[b:e]
shader=read('indra/newview/vkgfx/llcleanprojstochvk.cpp');hdr=read('indra/newview/vkgfx/llcleanrenderervk.h')
fn=function(shader,'bool LLCleanRendererVK::rtScratchLayout(')
extra=''
for method,params in [('rtScratchReflectionRecorded',''),('rtScratchPrepareShadow','VkCommandBuffer cmd')]:
 sig='void LLCleanRendererVK::'+method+'('
 extra+=function(shader,sig) if sig in shader else 'void LLCleanRendererVK::'+method+'('+params+') {}'
if not a.ref:
 record=function(shader,'void LLCleanRendererVK::recordProjStoch(')
 assert record.index('rtScratchPrepareShadow(cmd)') < record.index('mPdnKNow > 4u ?')
place=function(hdr,'static VkDeviceSize rtScratchPlace(')
ray=function(hdr,'static VkDeviceSize rtRayBytes(')
src=function(hdr,'static VkDeviceSize   giLayerSrcBase(')   # (#1713 A7: the layer source's place)
keep=function(hdr,'static VkDeviceSize   giHitKeepBytes(')
gi_bytes=function(hdr,'static VkDeviceSize   giHitBytes(')
extra+=function(shader,'VkDeviceSize LLCleanRendererVK::pdnSelBytesWanted(')
extra+=function(shader,'VkDeviceSize LLCleanRendererVK::pdnTilesBytes(')

glsl=read('indra/vkclean/shaders/clean_deferred_light.comp')
record_base=function(glsl,'uint rtrRecordBase(').replace('uint ', 'uint32_t ')
record_words=re.search(r'#define RTR_REC_WORDS (\d+)u',glsl).group(1)
# (rtrefl-merge) the records' header / list count: the shader's and the host's (rtRayBytes) agree
rec_lists=re.search(r'#define RTR_REC_LISTS (\d+)u',glsl)
host_lists=re.search(r'static constexpr uint32_t kRtRecLists = (\d+)u;',hdr)
assert rec_lists and host_lists and rec_lists.group(1)==host_lists.group(1), "RTR_REC_LISTS != kRtRecLists"
record_base='\n#define RTR_REC_LISTS '+rec_lists.group(1)+'u\n'+record_base
# Execute the shipped index expression, retaining its capacity-dependent bin prefix.
record_base=record_base.replace('RTR_REC_CAP','capacity').replace('rtrRecordBase()', 'rtrRecordBase(uint32_t capacity)')
assert 'rec.q[b + 4u] = uvec4(floatBitsToUint(h.o2w[2].yz)' in glsl

cpp=r'''
#include <algorithm>
#include <cstdint>
#include <cassert>
#include <set>
#include <cstring>
#include <map>
#include "llcleanrtscratch.h"
using VkDeviceSize=uint64_t;using VkBuffer=uint64_t;
using VkCommandBuffer=uint64_t;
constexpr int VK_STRUCTURE_TYPE_MEMORY_BARRIER_2=0,VK_STRUCTURE_TYPE_DEPENDENCY_INFO=0;
constexpr uint64_t VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT=1,VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT=2,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT=4;
constexpr uint64_t VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT=1,VK_ACCESS_2_SHADER_STORAGE_READ_BIT=2,VK_ACCESS_2_TRANSFER_WRITE_BIT=4,VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT=8;
struct VkMemoryBarrier2{int type;uint64_t srcStageMask=0,srcAccessMask=0,dstStageMask=0,dstAccessMask=0;};
struct VkDependencyInfo{int type;unsigned memoryBarrierCount=0;VkMemoryBarrier2* pMemoryBarriers=nullptr;};
std::map<std::pair<uint64_t,uint64_t>,uint32_t> memory;unsigned barriers=0;
void vkCmdPipelineBarrier2(uint64_t,VkDependencyInfo*){++barriers;}
void vkCmdUpdateBuffer(uint64_t,uint64_t buffer,uint64_t off,uint64_t bytes,const uint32_t* words){for(unsigned i=0;i<bytes/4;++i)memory[{buffer,off+i*4}]=words[i];}
constexpr uint64_t VK_NULL_HANDLE=0, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT=1,VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT=2,
 VK_BUFFER_USAGE_TRANSFER_DST_BIT=4,VK_BUFFER_USAGE_TRANSFER_SRC_BIT=8,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT=1,
 VK_OBJECT_TYPE_BUFFER=1,VKMEM_DENOISE=0;
constexpr int VK_SUCCESS=0;
struct GpuBuffer {VkBuffer buffer=0;uint64_t address=0,size=0;};
struct Sink{template<class T>Sink& operator<<(T){return *this;}} sink;
#define LL_WARNS(x) sink
#define LL_INFOS(x) sink
#define LL_WARNS_ONCE(x) sink
#define LL_ENDL 0
struct VkMemScope{VkMemScope(int){}};
std::set<uint64_t> live, submitted, recorded;
unsigned id=0,waits=0,allocations=0;bool refuse=false;
int vkDeviceWaitIdle(int){++waits;submitted.clear();return VK_SUCCESS;}
double pdnClock(){return 0;}
uint64_t vkAddrCurrentFrame(){return 1;}
struct VkDeviceContext {
 struct SoftAllocScope{SoftAllocScope(VkDeviceContext*){}};
 int device(){return 1;}
 struct Limits{uint32_t maxStorageBufferRange=0xFFFFFFFFu;} lim;
 const Limits& limits(){return lim;}
 GpuBuffer createBuffer(uint64_t n,uint64_t,uint64_t,bool){
  ++allocations;if(refuse)return {};live.insert(++id);return {id, uint64_t(id)*0x100000000ull,n};
 }
 void destroyBuffer(GpuBuffer& b){assert(!submitted.count(b.buffer));live.erase(b.buffer);b={};}
 void setObjectName(uint64_t,uint64_t,const char*){}
};
struct LLCleanRendererVK {
 VkDeviceContext* mCtx;bool mTexPressure=false,mPdnVisTiles=false,mRtScratchPrestep=false;
 bool mRtScratchModeSet=false,mRtScratchFixedMax=false,mRtScratchFixedTried=false;
 uint64_t mRtScratchGeneration=0,mRtScratchBackingGeneration=0;
 GpuBuffer mRtScratch,mRtRec,mGiHit,mPdnSel,mPdnVis;
 uint64_t mRtScrGiBytes=0,mRtScrGiKeep=0,mPdnSelBytes=0,mPdnVisBytes=0,mPdnSelOff=0,mPdnVisOff=0,mRtRecOff=0;
 uint32_t mRtRecWantedCap=0,mRtScrRayCap=0,mRtRecCap=0,mGiHitW=0,mGiHitH=0,mPdnSelW=0,mPdnSelH=0,mPdnVisSlots=0;
 double mRtRecRetryAt=0,mGiHitRetryAt=0,mPdnSelRetryAt=0;
 struct RtScratchPending{bool gi=false,pdn=false;uint64_t giBytes=0,giKeep=0,selBytes=0,visBytes=0;}mRtScratchPending;
 void writeGiBindings(){}void writePdnSelBinding(){}
 struct LightPrep{bool pdnHeaderDirty=false;}mLightPrep;
 uint32_t mViewCount=1;
 static constexpr uint32_t kPdnAdZWords=64;
 uint32_t pdnKMax() const {return 16;}
 VkDeviceSize pdnSelBytesWanted(uint32_t,uint32_t) const;
 VkDeviceSize pdnTilesBytes(uint32_t,uint32_t) const;
 void rtScratchReflectionRecorded();void rtScratchPrepareShadow(VkCommandBuffer);
 bool rtScratchLayout(VkDeviceSize,VkDeviceSize,VkDeviceSize,VkDeviceSize);
 static constexpr uint32_t kRtRecLists='''+host_lists.group(1)+r'''u;
 void rtRecPartition(){}
'''+place+'\n'+ray+'\n'+src+'\n'+keep+'\n'+gi_bytes+r'''
};
'''+fn+extra+record_base+r'''
constexpr uint32_t recordWords='''+record_words+r'''u;

int main(int,char** argv){
 if(std::strncmp(argv[1],"shadow",6)==0){
  const bool fixed=std::strcmp(argv[1],"shadow-fixed")==0;
  VkDeviceContext ctx;LLCleanRendererVK r{};r.mCtx=&ctx;r.mRtScratchPrestep=true;
  r.mRtScratchFixedMax=fixed;r.mRtScratchModeSet=true;r.mRtRecWantedCap=5120;
  assert(r.rtScratchLayout(0,0,4096*80,16+4096*8));
  const auto header=std::make_pair(r.mPdnVis.buffer,r.mPdnVisOff);
  memory[header]=0; // light prep's header, before reflections
  const uint64_t recordBase=16ull*rtrRecordBase(r.mRtRecCap);
  uint64_t rtStore=r.mRtRecOff+recordBase+638u*recordWords*16u+4u*16u; // real q4 store of an admitted dense ray
  if(!fixed){
   // (rtrefl-merge) the record word over the early shadow header: which quad it is depends on the lists before the
   // records (13 since list 12) -- a record of the capacity, quad-aligned, stored there by RT TRACE
   const uint64_t rel=r.mPdnVisOff-r.mRtRecOff-recordBase;
   assert(r.mPdnVisOff>=r.mRtRecOff+recordBase && rel%16u==0u && rel/(recordWords*16u)<r.mRtRecCap);
   rtStore=r.mRtRecOff+recordBase+rel;
  }
  memory[{r.mRtRec.buffer,rtStore}]=0x3f800000u;
  if(fixed)assert(rtStore!=r.mPdnVisOff && memory[header]==0);
  else assert(rtStore==r.mPdnVisOff && memory[header]==0x3f800000u);
  r.rtScratchReflectionRecorded();r.rtScratchPrepareShadow(1);
  assert(memory[header]==0 && "reflection q4 overwrote early shadow indirect count before SELECT");
  assert(barriers==(fixed?0u:2u));return 0;
 }
 if(std::strcmp(argv[1],"fixed")==0){
  VkDeviceContext ctx;LLCleanRendererVK r{};r.mCtx=&ctx;
  r.mRtScratchFixedMax=true;r.mRtScratchModeSet=true;r.mRtScratchPrestep=true;
  r.mRtRecWantedCap=222720;
  assert(r.rtScratchLayout(0,0,0,0));
  const auto backing=r.mRtScratch;const auto address=r.mRtRec.address;
  assert(backing.size==llcleanrtscratch::total && r.mRtRecCap==llcleanrtscratch::rays);
  assert(r.rtRayBytes(llcleanrtscratch::rays)==llcleanrtscratch::rayBytes);
  assert(r.giHitBytes(1024,4096,llcleanrtscratch::layers)==llcleanrtscratch::gi);
  assert(r.giHitBytes(1024,1024*4,llcleanrtscratch::layers)==llcleanrtscratch::gi); // four admitted views
  assert(r.giHitBytes(1024,4096,0)<llcleanrtscratch::gi); // (no layer receivers: within the limit)
  assert(llcleanrtscratch::total==3439969232ull);   // (rtrefl-merge: + list 12, 16 B + 4 B per ray)
  for(unsigned views=1;views<=4;++views){
   r.mViewCount=views;
   // Narrow extents maximize the adaptive tile overhead relative to texels.
   const uint32_t h=llcleanrtscratch::pixels/views;
   const uint64_t n=uint64_t(h)*views;
   assert(r.pdnSelBytesWanted(1,h)<=llcleanrtscratch::sel);
   assert(16+n*21u*8u+r.pdnTilesBytes(1,h)<=llcleanrtscratch::vis);
  }
  assert(llcleanrtscratch::selOff==520732928ull && llcleanrtscratch::visOff==1191821568ull && llcleanrtscratch::rayOff==1930019584ull);
  for(unsigned k=0;k<4;++k){
   r.mRtRecWantedCap=k?111360:222720;
   assert(r.rtScratchLayout(k?110469248:0,k?24944768:0,k?71270400:0,k?57128016:0));
   assert(r.mRtScratch.buffer==backing.buffer && r.mRtRec.address==address);
   assert(r.mRtRecOff==llcleanrtscratch::rayOff && r.mPdnSelOff==llcleanrtscratch::selOff && r.mPdnVisOff==llcleanrtscratch::visOff);
   assert(allocations==1 && r.mRtRecCap==llcleanrtscratch::rays);
  }
  r.mRtRecWantedCap=llcleanrtscratch::rays;
  assert(r.rtScratchLayout(llcleanrtscratch::gi,r.giHitKeepBytes(1024,4096,llcleanrtscratch::layers),llcleanrtscratch::sel,llcleanrtscratch::vis));
  assert(r.mRtScratch.buffer==backing.buffer && r.mRtRec.address==address && allocations==1);
  r.mRtRecWantedCap=0;
  assert(r.rtScratchLayout(0,0,0,0));
  assert(r.mRtScratch.buffer==backing.buffer && !r.mRtRec.buffer && !r.mRtRecCap && allocations==1);
  r.mRtRecWantedCap=222720;
  assert(r.rtScratchLayout(0,0,0,0) && r.mRtRec.address==address && allocations==1);
  assert(!r.rtScratchLayout(llcleanrtscratch::gi+16,0,0,0));
  assert(r.mRtScratch.buffer==backing.buffer && r.mRtRec.address==address && allocations==1);
  // Refusal is latched. A second demand must not allocate or publish a null BDA.
  LLCleanRendererVK failed{};failed.mCtx=&ctx;failed.mRtScratchFixedMax=failed.mRtScratchModeSet=failed.mRtScratchPrestep=true;
  failed.mRtRecWantedCap=64;refuse=true;const auto tried=allocations;
  assert(!failed.rtScratchLayout(0,0,0,0));
  failed.mRtRecWantedCap=128;
  assert(!failed.rtScratchLayout(0,0,0,0));
  assert(allocations==tried+1 && !failed.mRtRec.address && !failed.mRtRecCap);
  refuse=false;
  LLCleanRendererVK limited{};limited.mCtx=&ctx;
  limited.mRtScratchFixedMax=limited.mRtScratchModeSet=limited.mRtScratchPrestep=true;
  ctx.lim.maxStorageBufferRange=128u*1024u*1024u;
  assert(!limited.rtScratchLayout(llcleanrtscratch::gi,128,0,0));
  assert(!limited.mRtScratch.buffer && allocations==tried+1);
  return 0;
 }
 const bool grow=std::strcmp(argv[1],"grow")==0;
 VkDeviceContext ctx;LLCleanRendererVK r{};r.mCtx=&ctx;
 r.mRtScratchPrestep=true;r.mRtRecWantedCap=64;
 assert(r.rtScratchLayout(grow?1024:65536,256,grow?0:16384,grow?0:16384));
 const auto old=r.mRtScratch;const auto bda=r.mRtRec.address;const auto off=r.mRtRecOff;
 recorded.insert(old.buffer);r.mRtScratchPrestep=false;
 // The legacy mid-recording growth: old commands have captured this exact BDA.
 if(grow)r.rtScratchLayout(1024,256,16384,16384);
 else r.rtScratchLayout(65536,512,16384,16384);
 assert(live.count(old.buffer) && "device idle freed a backing still named by an unsubmitted command");
 assert(r.mRtScratch.buffer==old.buffer && r.mRtRec.address==bda && r.mRtRecOff==off);
 assert((grow?r.mRtScratchPending.pdn:r.mRtScratchPending.gi) && "mid-recording request was lost");
 // Submit those recorded commands, then enter the next pre-recording transaction.
 recorded.erase(old.buffer);submitted.insert(old.buffer);r.mRtScratchPrestep=true;
 auto request=r.mRtScratchPending;r.mRtScratchPending={};
 assert(r.rtScratchLayout(grow?1024:request.giBytes,grow?256:request.giKeep,16384,16384));
 assert(submitted.empty() && waits>0);
}
'''
with tempfile.TemporaryDirectory(prefix='scratch-tx-') as td:
 f=Path(td)/'transaction.cpp';exe=Path(td)/'transaction';f.write_text(cpp)
 subprocess.run(['g++','-std=c++17','-O1','-fsanitize=undefined,address','-I'+str(a.root/'indra/newview/vkgfx'),str(f),'-o',str(exe)],check=True)
 for case in (['grow','offset','fixed','shadow','shadow-fixed'] if a.case=='both' and not a.ref else ['grow','offset'] if a.case=='both' else [a.case]):subprocess.run([str(exe),case],check=True)
print('PASS production arena transactions: grow, same-backing offsets, fixed-MAX/admission/refusal, aliased shadow header, disjoint fixed header')
