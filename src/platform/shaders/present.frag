#version 450
// The picture, sampled texel for texel (SDL_GPU: fragment samplers are set 2).
layout(set = 2, binding = 0) uniform sampler2D u_picture;
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

void main()
{
    o_color = vec4(texture(u_picture, v_uv).rgb, 1.0);
}
