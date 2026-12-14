#!/usr/bin/env python3
"""Execute the production FG admission hook against CPU recording doubles.

No viewer object/link, Vulkan device, GPU or testbox. Covers refusal at every
fallible gate, selection-only frames and the actual color/guide/overlay order.
"""
from pathlib import Path
import argparse
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
VK = ROOT / 'indra/newview/vkgfx'
SH = ROOT / 'indra/vkclean/shaders'


def body(source, signature):
    start = source.index('{', source.index(signature))
    depth = 0
    for pos in range(start, len(source)):
        depth += (source[pos] == '{') - (source[pos] == '}')
        if depth == 0:
            return source[start + 1:pos]
    raise AssertionError(signature)


context = (VK / 'llvulkancontext.cpp').read_text()
hook = body(context, 'mImpl->mWorld->mWorldOverlayHook =')
assert 'fgOverlays=(fgCount != 0 && layer && !vrWorld && !sdrFrame)' in context
world = (VK / 'llcleanrenderervk.cpp').read_text()
header = (VK / 'llcleanrenderervk.h').read_text()
outline = (VK / 'llcleanseloutlinevk.cpp').read_text()
phys = (VK / 'llcleanphysshapevk.cpp').read_text()
record = body(world, 'void LLCleanRendererVK::recordWorld(VkCommandBuffer cmd')
selection = body(record, 'auto selection =')
assert 'const VkImageView selLayer = admitted ? colorView : lateLayer;' in selection
assert 'mSelectionWorld = admitted;' in selection and selection.rfind('mSelectionWorld = false;') > selection.index('recordSelOutline(')
assert selection.index('recordWireframe(') < selection.index('recordPhysShapes(') < selection.index('recordSelection(') < selection.index('recordSelOutline(')
assert 'mSelectionWorld ? mColorFormat : uiLayerFormat()' in header
for name in ('mSelFgVisPipe', 'mSelFgHidPipe', 'mSelFgRigVisPipe', 'mSelFgRigHidPipe'):
    assert f'// hdr-late: linear {name}' in world
    assert re.search(r'registerDisplayPipeline\(fg, &' + name + r'.*?false, 0u, true\);', world, re.S)
assert 'mSelectionWorld ? s.fgDraw[pass] : s.draw[pass]' in phys
phys_fg = body(phys, 'bool LLCleanRendererVK::physShapeFgEnsure(')
for requirement in ('d.fragSpec = &spec;', 'd.colorFormat = selectionFormat();', 's.fgFormat != selectionFormat()'):
    assert requirement in phys_fg
assert 'selectionSpec(displayLinearOutput(), pass == 0)' in body(outline, 'const VkPipeline* LLCleanRendererVK::selClassicPipes(')
cluster = body(outline, 'bool LLCleanRendererVK::ensureClusterSelectionPipelines(')
assert 'selectionSpec(displayLinearOutput(), classic && pass == 0)' in cluster
assert 'd.colorFormat = (masking || avatarIds) ? kMaskFormat : selectionFormat();' in cluster
prepare = body(outline, 'bool LLCleanRendererVK::prepareFrameGenSelection(')
assert 'std::all_of(classic, classic + 6' in prepare
assert 'const GpuImage* images[] = {&sourceDepth, &sourceMotion, &depth, &motion};' in prepare
assert 'mSelectionWorld = true;' in prepare and '~Restore() { flag = false; }' in prepare
assert 'VK_IMAGE_LAYOUT_GENERAL' in prepare
assert 'if (fg) d.fragSpec = selectionSpec(linear);' in body(outline, 'static bool ensureSelOutline(')
for text, signature in ((world, 'void LLCleanRendererVK::recordSelection('), (world, 'void LLCleanRendererVK::recordWireframe('),
                        (phys, 'void LLCleanRendererVK::recordPhysShapes('), (outline, 'void LLCleanRendererVK::recordClusterSelection(')):
    fn = body(text, signature)
    assert 'pushSelectionView(' in fn and 'pushDrawView(' not in fn, signature
# An admitted record must not allocate or change descriptor contents after it starts color.
guides = body(outline, 'void LLCleanRendererVK::recordFrameGenSelectionGuides(')
assert not any(x in guides for x in ('createBuffer(', 'createImage', 'vkUpdateDescriptorSets', 'requestComputePipeline'))
assert 's.sets[slot]' in guides and 'vkCmdDispatch(' in guides
select_shader = (SH / 'clean_select.frag').read_text()
mask_shader = (SH / 'clean_sel_mask.frag').read_text()
edge_shader = (SH / 'clean_sel_outline.frag').read_text()
assert 'layout(early_fragment_tests) in;' in select_shader and 'layout(early_fragment_tests) in;' in mask_shader
assert 'selectionWriteDepth(' in select_shader and 'gl_FragCoord.z, true)' in mask_shader
assert 'guide.depths[guide.dims.x * guide.dims.y + index]' in edge_shader and 'selectionWriteDepth(address, px, z, false)' in edge_shader
assert 'c = selectionLinear(c) * pc.u_sun_color.z;' in select_shader and 'kSelectionClassicHidden ? sqrt(c) : c' in select_shader
compute = (SH / 'clean_selection_fg.comp').read_text()
assert 'if (nearest==0u) return;' in compute and 'texelFetch(uMotion,motionPixel,0).xy' in compute
assert 'previous.xy/previous.w-current' in compute and 'p.jitter*0.5*vec2(guide.dims.xy)' in compute

fixture = r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>
#include <new>
#include <string>
#include <vector>
using VkCommandBuffer=int; using VkImageView=int; using VkImage=int;
struct Vec2 { float x=0,y=0; };
struct Mat4 { float v[16]{}; Mat4() { for(int i=0;i<4;++i)v[i*5]=1; }
    float* operator[](int i){return v+i*4;} };
namespace glm { using mat4=Mat4; }
struct Extent {uint32_t width=1280,height=720;};
struct GpuImage {Extent extent{};int format=0,image=0,view=0;};
std::vector<std::string> trace;
int failure=0;
struct LLRenderVK {
    struct FrameGenOverlay {
        const GpuImage* sourceDepth=nullptr; const GpuImage* sourceMotion=nullptr;
        const GpuImage* depth=nullptr; const GpuImage* motion=nullptr;
        VkImageView color=0; int colorFormat=0; float whiteNits=0;
        Mat4 reprojection; Vec2 jitterNdc;
    };
    bool pending=false,recorded=false;
    bool worldOverlayPending(){return pending&&!recorded;}
    bool prepareFrameGenOverlay(uint32_t slot,const FrameGenOverlay& o){
        assert(slot==1&&o.color==10&&o.colorFormat==16&&o.whiteNits==203);
        trace.push_back("prepare-gizmos");if(failure==7)throw std::bad_alloc();return failure!=3;
    }
    void recordFrameGenOverlay(VkCommandBuffer,uint32_t,const FrameGenOverlay& o,VkImageView d,uint32_t w,uint32_t h){
        assert(o.color==10&&d==11&&w==1920&&h==1080);
        trace.push_back("gizmos-world");recorded=true;
    }
    void recordWorldOverlay(VkCommandBuffer,uint32_t,VkImageView color,VkImageView depth,VkImage image,uint32_t,uint32_t,bool){
        assert(color==20&&depth==11&&image==12);trace.push_back("ui-replay");
        if(worldOverlayPending()) trace.push_back("gizmos-ui");
    }
} gVK;
struct World {
    GpuImage sourceDepth{{1280,720},32,100,101},sourceMotion{{1280,720},2,102,103};
    Mat4 reprojection; float jitter[4]{0,0,.001f,-.002f};
    bool frameGenInputs(const GpuImage*& d,const GpuImage*& m){d=&sourceDepth;m=&sourceMotion;return failure!=1;}
    const float* taaReproj(int){return reprojection.v;}
    const float* frameGenOverlayJitter(){return jitter;}
    bool prepareFrameGenSelection(uint32_t w,uint32_t h,const GpuImage& d,const GpuImage& m,const GpuImage& outD,const GpuImage& outM){
        assert(w==1920&&h==1080&&&d==&sourceDepth&&&m==&sourceMotion);
        assert(outD.image!=d.image&&outM.image!=m.image);
        trace.push_back("prepare-selection");if(failure==8)throw std::bad_alloc();return failure!=4;
    }
    void beginFrameGenSelection(VkCommandBuffer){trace.push_back("begin-selection");}
    void recordFrameGenSelectionGuides(VkCommandBuffer){
        trace.push_back("selection-guides");
    }
    uint32_t capturePending(){return 0;} bool liveSnapPoint2Pending(){return false;}
};
struct Impl {
    struct FgInputs {bool written=false;const GpuImage* depth=nullptr;const GpuImage* motion=nullptr;};
    struct Present {
        GpuImage depth{{1280,720},32,200,201},motion{{1280,720},2,202,203};
        const GpuImage& fgDepth(uint32_t slot){assert(slot==2);return depth;}
        const GpuImage& fgMotion(uint32_t slot){assert(slot==2);return motion;}
        bool inputsFit(Extent,int,Extent,int){return failure!=2;}
    } mFgPresent;
    bool mFgOverlayGuidesReady=false,mFgOverlayRefused=false;
    uint32_t mFgOverlaySlot=99;
    bool recordFrameGenInputs(VkCommandBuffer,uint32_t slot,const FgInputs& in){
        assert(slot==2&&in.written&&in.depth&&in.motion);
        if(failure==5)return false;trace.push_back("copy-guides");return true;
    }
};
int main(){
unsigned cases=0;
for(int flags=0;flags<32;++flags)for(failure=0;failure<10;++failure){
    trace.clear();Impl impl;Impl* state=&impl;World world;World* W=&world;
    bool uiRecords=flags&1,fgOverlays=flags&2,selectionPending=flags&4,gizmos=flags&8,refused=flags&16;
    gVK.pending=gizmos;gVK.recorded=false;state->mFgOverlayRefused=refused;
    if(failure==6)world.reprojection.v[0]=std::numeric_limits<float>::quiet_NaN();
    if(failure==9)world.jitter[2]=std::numeric_limits<float>::infinity();
    uint32_t slot=1,fgSlot=2;int worldFormat=16;float white=203;VkImageView uiOverlayView=20;
    auto hook=[&](VkCommandBuffer c,VkImageView color,VkImageView depth,VkImage depthImage,uint32_t w,uint32_t h,
        bool selectionPending,const std::function<void(bool)>& selection){
''' + hook + r'''
    };
    const std::function<void(bool)> selection=[](bool admitted){trace.push_back(admitted?"selection-world":"selection-ui");};
    hook(1,10,11,12,1920,1080,selectionPending,selection);
    bool attempted=uiRecords&&fgOverlays&&(selectionPending||gizmos);
    bool ok=attempted&&!refused&&failure!=1&&failure!=2&&failure!=5&&failure!=6&&failure!=9&&
        !(gizmos&&(failure==3||failure==7))&&!(selectionPending&&(failure==4||failure==8));
    assert(state->mFgOverlayGuidesReady==ok);
    assert(state->mFgOverlayRefused==(refused||(attempted&&!ok)));
    auto position=[](const char* event){auto i=std::find(trace.begin(),trace.end(),event);return i==trace.end()?-1:int(i-trace.begin());};
    if(ok){
        assert(position("selection-world")>position("copy-guides")&&position("selection-ui")==-1);
        assert(state->mFgOverlaySlot==2);
        if(selectionPending)assert(position("begin-selection")<position("selection-world")&&position("selection-guides")>position("selection-world"));
        if(gizmos){assert(position("gizmos-world")>position("selection-world"));
            if(selectionPending)assert(position("gizmos-world")>position("selection-guides"));}
        assert(position("gizmos-ui")==-1);
    }else{
        assert(position("selection-world")==-1&&position("selection-guides")==-1&&position("gizmos-world")==-1&&position("begin-selection")==-1);
        assert(position("selection-ui")>=0);
        if(uiRecords){assert(position("ui-replay")>position("selection-ui"));if(gizmos)assert(position("gizmos-ui")>position("selection-ui"));}
    }
    ++cases;
}
std::cout<<"PASS: production admission hook "<<cases<<" cases; world selection -> guides -> gizmos; refused UI selection -> gizmos\n";
}
'''
parser = argparse.ArgumentParser()
parser.add_argument('--compiler', default='c++')
parser.add_argument('--shaders', action='store_true', help='compile and validate the changed GLSL and linear/classic specializations')
args = parser.parse_args()
with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp) / 'fg_selection.cpp'
    exe = Path(tmp) / 'fg_selection'
    src.write_text(fixture)
    subprocess.run([args.compiler, '-std=c++20', '-O1', '-Wall', '-Wextra', '-Werror',
                    '-Wno-misleading-indentation', str(src), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('PASS: all selection families use the admitted world format, paper-white conversion, exact raster coverage and slot-owned guides')

if args.shaders:
    with tempfile.TemporaryDirectory() as tmp:
        for filename, defines in (('clean_select.frag', []), ('clean_sel_mask.frag', []),
                ('clean_sel_mask.frag', ['-DSEL_MASK_SET=3']), ('clean_sel_outline.frag', []),
                ('clean_sel_outline.vert', []), ('clean_selection_fg.comp', [])):
            binary = Path(tmp) / (filename + ('-cluster' if defines else '') + '.spv')
            subprocess.run(['glslc', '--target-env=vulkan1.3', '-O', *defines,
                            str(SH / filename), '-o', str(binary)], check=True)
            subprocess.run(['spirv-val', '--target-env', 'vulkan1.3', str(binary)], check=True)
            print('PASS: GLSL/SPIR-V', filename, ' '.join(defines))
            variants = ('0:0 1:0', '0:1 1:0', '0:1 1:1') if filename == 'clean_select.frag' else ('0:0', '0:1') if filename == 'clean_sel_outline.frag' else ()
            for constants in variants:
                specialized = binary.with_suffix('.specialized.spv')
                subprocess.run(['spirv-opt', '--set-spec-const-default-value', constants,
                                '--freeze-spec-const', '-O', str(binary), '-o', str(specialized)], check=True)
                subprocess.run(['spirv-val', '--target-env', 'vulkan1.3', str(specialized)], check=True)
                print('PASS: specialized SPIR-V', filename, constants)
