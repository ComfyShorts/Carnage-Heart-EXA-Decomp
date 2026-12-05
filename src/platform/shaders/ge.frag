#version 450
// The GE's pixel stage on the GPU: the texture function and the alpha test, in the
// same integer arithmetic as the software GE (ge.c tex_function, plot_tx). Blending,
// the depth test and the write masks are pipeline state.
layout(location = 0) noperspective in vec4 v_color;
layout(location = 1) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

// SDL_GPU: fragment samplers are set 2, fragment uniforms set 3.
layout(set = 2, binding = 0) uniform sampler2D u_tex;
// mode.x: bit 0 textured, bits 1-3 texture function, bit 4 RGBA (alpha from the
// texture), bit 5 colour doubled; mode.y: alpha test function 0-7, or 8 = off;
// mode.z: alpha test reference; mode.w: its mask. env: the texture environment colour.
layout(set = 3, binding = 0) uniform Frag { ivec4 u_mode; vec4 u_env; };

bool compare(int f, int a, int b)
{
    switch (f) {
    case 0: return false;
    case 1: return true;
    case 2: return a == b;
    case 3: return a != b;
    case 4: return a < b;
    case 5: return a <= b;
    case 6: return a > b;
    default: return a >= b;
    }
}

void main()
{
    ivec4 p = ivec4(clamp(v_color, 0.0, 1.0) * 255.0 + 0.5);
    ivec4 c = p;
    if ((u_mode.x & 1) != 0) {
        ivec4 t = ivec4(texture(u_tex, v_uv) * 255.0 + 0.5);
        ivec4 e = ivec4(u_env * 255.0 + 0.5);
        int func = (u_mode.x >> 1) & 7;
        bool rgba = (u_mode.x & 16) != 0, dbl = (u_mode.x & 32) != 0;
        ivec3 r;
        if (func == 0)
            r = p.rgb * t.rgb / 255;
        else if (func == 1)
            r = rgba ? (t.rgb * t.a + p.rgb * (255 - t.a)) / 255 : t.rgb;
        else if (func == 2)
            r = (p.rgb * (255 - t.rgb) + e.rgb * t.rgb) / 255;
        else if (func == 3)
            r = t.rgb;
        else
            r = p.rgb + t.rgb;
        if (dbl)
            r *= 2;
        int a = !rgba ? p.a : func == 1 ? p.a : func == 3 ? t.a : p.a * t.a / 255;
        c = ivec4(min(r, ivec3(255)), min(a, 255));
    }
    if (u_mode.y < 8 && !compare(u_mode.y, c.a & u_mode.w, u_mode.z & u_mode.w))
        discard;
    o_color = vec4(c) / 255.0;
}
