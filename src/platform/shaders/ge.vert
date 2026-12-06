#version 450
// The GE's primitives on the GPU: screen-space vertices from ge.c, in the buffer's 1x
// pixels, z 0..1, the clip w (1 in through mode and for sprites) so that texture
// coordinates are perspective-correct as in the software GE, texture coordinates
// 0..1, colour as 4 bytes, fog and the specular colour. No transform: ge.c already did it.
// The position goes out with w = 1 and the texture coordinates as u/w, v/w and 1/w,
// interpolated across the screen and divided per pixel (ge.frag), as the software GE
// does. Giving the GPU the clip w instead lost whole triangles that reach far off the
// screen near the camera (the battle floor: seen with Mesa's Vulkan driver).
layout(location = 0) in vec4 a_pos;   // x, y, z, w
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;
layout(location = 3) in float a_fog;  // 1 = no fog
layout(location = 4) in vec4 a_spec;  // the separate specular colour
layout(location = 0) noperspective out vec4 v_color; // the software GE: linear on screen
layout(location = 1) noperspective out vec3 v_uvq; // u/w, v/w, 1/w
layout(location = 2) noperspective out float v_fog;
layout(location = 3) noperspective out vec3 v_spec;

// SDL_GPU: vertex uniforms are set 1. x, y: 2 / the buffer's 1x size.
layout(set = 1, binding = 0) uniform Screen { vec4 u_scale; };

void main()
{
    v_color = a_color;
    float q = 1.0 / a_pos.w;
    v_uvq = vec3(a_uv * q, q);
    v_fog = a_fog;
    v_spec = a_spec.rgb;
    gl_Position = vec4(a_pos.x * u_scale.x - 1.0, 1.0 - a_pos.y * u_scale.y, a_pos.z, 1.0);
}
