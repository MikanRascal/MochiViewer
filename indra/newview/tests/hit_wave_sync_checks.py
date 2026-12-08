#!/usr/bin/env python3
"""Check the production TRACE -> indirect-bin publication, without Vulkan execution.

Accept a source root or --ref REV (git show, no checkout). In particular --ref
e8678c62d4 must fail: compute visibility does not publish indirect argument reads.
"""
import argparse
from pathlib import Path
import re
import subprocess

p = argparse.ArgumentParser()
p.add_argument('root', type=Path)
p.add_argument('--ref')
a = p.parse_args()
path = 'indra/newview/vkgfx/llcleanrenderervk.cpp'
s = (subprocess.check_output(['git', '-C', str(a.root), 'show', f'{a.ref}:{path}'], text=True)
     if a.ref else (a.root / path).read_text())
def function(text, head):
    b = text.index(head)
    e = text.index('{', b) + 1
    depth = 1
    while depth:
        depth += (text[e] == '{') - (text[e] == '}')
        e += 1
    return text[b:e]
# (rtrefl-merge) the TRACE -> bins publication lives in the shared reflection round (recordRtRound), the bins' reset in
# rtRecResetHeaders; recordRtReflect records the round only with records (recs)
reflect = function(s, 'void LLCleanRendererVK::recordRtReflect(')
rnd = function(s, 'void LLCleanRendererVK::recordRtRound(')
rst = function(s, 'void LLCleanRendererVK::rtRecResetHeaders(')
rm = rnd[rnd.index('VkMemoryBarrier2 rm{'):rnd.index('rtRecResetHeaders(cmd')]
def flags(member):
    return re.search(r'rm\.' + member + r'\s*=([^;]+);', rm)[1]
assert 'VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT' in flags('srcStageMask')
assert 'VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT' in flags('srcAccessMask')
assert 'VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT' in flags('dstStageMask'), 'TRACE bin args are not ordered before DRAW_INDIRECT'
assert 'VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT' in flags('dstAccessMask'), 'TRACE bin args are not made visible to indirect reads'
reset = rnd.index('rtRecResetHeaders(cmd')
trace = rnd.index('mRtSplitPipe[RTS_TRACE]')
publish = rnd.index('vkCmdPipelineBarrier2(cmd, &rd)', trace)
consume = rnd.index('mRtRecOff + bin * 16u + 4u', trace)
assert reset < trace < publish < consume
recs = reflect.index('if (recs)\n')
assert recs < reflect.index('recordRtRound(cmd'), 'zero-capacity frame must not execute bin consumers'
after = rst[rst.index('vkCmdUpdateBuffer(cmd, mRtRec.buffer'):]
assert 't.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT' in after
assert 'VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT' in after, 'empty-bin zero args need transfer -> indirect visibility'
print('PASS production TRACE write -> indirect-bin read stage/access and command ordering')
