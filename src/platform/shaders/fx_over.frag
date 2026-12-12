#version 450
// See-through effects drawn smaller (gpu.c fx_run), laid over the full-size picture:
// each of their pixels covers n x n pixels here. Colour = what the effects added, alpha
// = how much of the picture under them still shows (the blend: src x 1 + dst x alpha).
layout(set = 2, binding = 0) uniform sampler2D u_fx;
layout(set = 3, binding = 0) uniform Over { ivec4 u_n; };
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

void main()
{
    o_color = texelFetch(u_fx, ivec2(gl_FragCoord.xy) / u_n.x, 0);
}
