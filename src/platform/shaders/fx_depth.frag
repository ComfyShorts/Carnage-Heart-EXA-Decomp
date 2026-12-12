#version 450
// See-through effects drawn smaller (gpu.c fx_run): the scene's depth so far, made n
// times smaller for the effects' depth test. Each output pixel takes the depth at the
// middle of the n x n pixels under it (one sample: right whichever way the game's depth
// test points).
layout(set = 2, binding = 0) uniform sampler2D u_depth;
layout(set = 3, binding = 0) uniform Shrink { ivec4 u_n; };
layout(location = 0) in vec2 v_uv;

void main()
{
    int n = u_n.x;
    gl_FragDepth = texelFetch(u_depth, ivec2(gl_FragCoord.xy) * n + ivec2(n / 2), 0).r;
}
