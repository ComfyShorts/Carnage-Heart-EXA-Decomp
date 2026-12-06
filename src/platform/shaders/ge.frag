#version 450
// The GE's pixel stage on the GPU: the texture function, the specular colour, fog and
// the alpha test, in the
// same integer arithmetic as the software GE (ge.c tex_function, plot_tx). Blending,
// the depth test and the write masks are pipeline state.
layout(location = 0) noperspective in vec4 v_color;
layout(location = 1) noperspective in vec3 v_uvq; // u/w, v/w, 1/w (ge.vert)
layout(location = 2) noperspective in float v_fog;
layout(location = 3) noperspective in vec3 v_spec;
layout(location = 0) out vec4 o_color;

// SDL_GPU: fragment samplers are set 2, fragment uniforms set 3.
layout(set = 2, binding = 0) uniform sampler2D u_tex;
// mode.x: bit 0 textured, bits 1-3 texture function, bit 4 RGBA (alpha from the
// texture), bit 5 colour doubled, bit 6 fog, bit 7 the specular colour added;
// mode.y: alpha test function 0-7, or 8 = off; mode.z: alpha test reference; mode.w:
// its mask; bit 8: mipmapped, the level worked out here as the software GE does it.
// env: the texture environment colour. fogc: the fog colour. lod.x: TLEVEL's bias,
// lod.y: non-zero for TLEVEL constant (the level is the bias), lod.z: anisotropic
// filtering's most samples (1 = off).
layout(set = 3, binding = 0) uniform Frag { ivec4 u_mode; vec4 u_env; vec4 u_fogc; vec4 u_lod; };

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

// The texture's colour. Mipmapped: the level from the largest part of the texel step
// across and down the pixel, plus the bias (ge.c lod_of and draw_triangle); at or under
// 0 the magnifying filter on level 0, as the sampler does with that level.
vec4 sample_tex()
{
    vec2 v_uv = v_uvq.xy / v_uvq.z;
    if ((u_mode.x & 256) == 0)
        return texture(u_tex, v_uv);
    vec2 ts = vec2(textureSize(u_tex, 0));
    // The texel step across and down the pixel, worked out from u/w, v/w and 1/w (flat
    // over the triangle, so their screen steps are exact) as ge.c does: the exact rate at
    // this pixel, not the difference to the next one.
    vec3 qx = dFdx(v_uvq), qy = dFdy(v_uvq);
    vec2 dx = (qx.xy - v_uv * qx.z) / v_uvq.z * ts, dy = (qy.xy - v_uv * qy.z) / v_uvq.z * ts;
    if (u_lod.y == 0.0 && u_lod.z > 1.0) {
        // Anisotropic filtering (the settings menu), as ge.c draw_triangle: up to lod.z
        // samples spread along the footprint's long axis, each from the level of the
        // long axis divided by the sample count, so slanted ground stays sharp.
        float lx = length(dx), ly = length(dy);
        float major = max(lx, ly), minor = min(lx, ly);
        vec2 axis = (lx >= ly ? dx : dy) / ts;
        float n = minor > 0.0 ? ceil(major / minor) : u_lod.z;
        n = clamp(n, 1.0, u_lod.z);
        float s = major / n;
        float lod = (s > 0.0 ? log2(s) : -16.0) + u_lod.x;
        if (n <= 1.0)
            return textureLod(u_tex, v_uv, lod);
        vec4 acc = vec4(0.0);
        for (int i = 0; i < 16; i++) {
            if (float(i) >= n)
                break;
            float o = (float(i) + 0.5) / n - 0.5;
            acc += textureLod(u_tex, v_uv + axis * o, lod);
        }
        return acc / n;
    }
    float step = max(max(abs(dx.x), abs(dx.y)), max(abs(dy.x), abs(dy.y)));
    float lod = u_lod.y != 0.0 ? u_lod.x : (step > 0.0 ? log2(step) : -16.0) + u_lod.x;
    return textureLod(u_tex, v_uv, lod);
}

void main()
{
    ivec4 p = ivec4(clamp(v_color, 0.0, 1.0) * 255.0 + 0.5);
    ivec4 c = p;
    if ((u_mode.x & 1) != 0) {
        ivec4 t = ivec4(sample_tex() * 255.0 + 0.5);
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
    if ((u_mode.x & 128) != 0) /* add_spec */
        c.rgb = min(c.rgb + ivec3(clamp(v_spec, 0.0, 1.0) * 255.0 + 0.5), ivec3(255));
    if ((u_mode.x & 64) != 0 && v_fog < 1.0) { /* fog_mix */
        int k = int(v_fog * 256.0 + 0.5);
        ivec3 f = ivec3(u_fogc.rgb * 255.0 + 0.5);
        c.rgb = (c.rgb * k + f * (256 - k)) >> 8;
    }
    if (u_mode.y < 8 && !compare(u_mode.y, c.a & u_mode.w, u_mode.z & u_mode.w))
        discard;
    o_color = vec4(c) / 255.0;
}
