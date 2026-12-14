#version 460
#extension GL_GOOGLE_include_directive : require
// vkclean -- SPLIT TRANSPARENCY: WORN-RIGID AVATAR ALPHA OCCUPANCY + MIN VIEW DEPTH (LLCleanBlendSplitVK).
// Writes nearest view depth (m, MIN blend over 1e20 clear) into 2W x 2H R32F for worn-rigid alpha attachments.
#define BS_SET 2
#include "clean_bs_common.glsl"
layout(location = 5) in vec3 v_world_pos;
layout(location = 0) out float outOcc;

void main()
{
    outOcc = max(dot(v_world_pos - bs.cam.xyz, bs.fwd.xyz), 0.0);
}
