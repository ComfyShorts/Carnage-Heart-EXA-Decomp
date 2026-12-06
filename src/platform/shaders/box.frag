#version 450
// A picture made n times smaller: each output pixel is the plain average of the n x n
// pixels under it (the anti-aliasing setting's supersampling, as the software GE's
// psp_display_snapshot_hi does it; also the 1x picture copied back into VRAM).
layout(set = 2, binding = 0) uniform sampler2D u_picture;
layout(set = 3, binding = 0) uniform Box { ivec4 u_n; };
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

void main()
{
    int n = u_n.x;
    ivec2 base = ivec2(gl_FragCoord.xy) * n;
    vec4 acc = vec4(0.0);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            acc += texelFetch(u_picture, base + ivec2(x, y), 0);
    o_color = acc / float(n * n);
}
