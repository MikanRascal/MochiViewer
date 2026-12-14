#version 450
// vkclean - distant horizon foliage impostor shadow map alpha-test fragment shader.

layout(set = 0, binding = 3) uniform sampler2D uFoliageMask;
layout(location = 0) in vec2 v_mask_uv;

void main()
{
    if (texture(uFoliageMask, v_mask_uv).r < 0.45)
        discard;
}
