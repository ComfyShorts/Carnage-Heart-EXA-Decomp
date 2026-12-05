#version 450
// The GE's primitives on the GPU: screen-space vertices from ge.c, in the buffer's 1x
// pixels, z 0..1, the clip w (1 in through mode and for sprites) so that texture
// coordinates are perspective-correct as in the software GE, texture coordinates
// 0..1, colour as 4 bytes. No transform: ge.c already did it.
layout(location = 0) in vec4 a_pos;   // x, y, z, w
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;
layout(location = 0) noperspective out vec4 v_color; // the software GE: linear on screen
layout(location = 1) out vec2 v_uv;

// SDL_GPU: vertex uniforms are set 1. x, y: 2 / the buffer's 1x size.
layout(set = 1, binding = 0) uniform Screen { vec4 u_scale; };

void main()
{
    v_color = a_color;
    v_uv = a_uv;
    float w = a_pos.w;
    gl_Position = vec4((a_pos.x * u_scale.x - 1.0) * w, (1.0 - a_pos.y * u_scale.y) * w, a_pos.z * w, w);
}
