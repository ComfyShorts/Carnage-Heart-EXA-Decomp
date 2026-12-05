#version 450
// The GE's primitives on the GPU (step 2): screen-space vertices from ge.c, in the
// buffer's 1x pixels, z 0..1, colour as 4 bytes. No transform: ge.c already did it.
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec4 a_color;
layout(location = 0) out vec4 v_color;

// SDL_GPU: vertex uniforms are set 1. x, y: 2 / the buffer's 1x size.
layout(set = 1, binding = 0) uniform Screen { vec4 u_scale; };

void main()
{
    v_color = a_color;
    gl_Position = vec4(a_pos.x * u_scale.x - 1.0, 1.0 - a_pos.y * u_scale.y, a_pos.z, 1.0);
}
