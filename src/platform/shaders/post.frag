#version 450
// The picture effects of the settings menu (Graphics > Picture effects), on the finished
// picture before it is scaled to the window: FXAA edge smoothing, sharpening, then
// brightness, contrast, saturation and gamma. With the defaults (all off) the picture
// is unchanged, and the port doesn't run this pass at all.
layout(set = 2, binding = 0) uniform sampler2D u_picture; // a linear (bilinear) sampler
layout(set = 3, binding = 0) uniform Post {
    vec4 u_size;  // width, height, 1 / width, 1 / height
    vec4 u_color; // brightness (added), contrast, saturation, 1 / gamma
    vec4 u_fx;    // sharpening 0..1, FXAA on (1) or off (0)
};
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

vec3 at(vec2 uv) { return texture(u_picture, uv).rgb; }

// FXAA, the short form: look along the edge through this pixel (from the brightness
// of the four diagonal neighbours) and blend a few samples taken along it. Where the
// wider blend would bring in a colour from outside the neighbourhood's range, keep
// the narrower one.
vec3 fxaa(vec2 uv, vec3 m)
{
    vec2 px = u_size.zw;
    float nw = luma(at(uv + vec2(-1.0, -1.0) * px)), ne = luma(at(uv + vec2(1.0, -1.0) * px));
    float sw = luma(at(uv + vec2(-1.0, 1.0) * px)), se = luma(at(uv + vec2(1.0, 1.0) * px));
    float lm = luma(m);
    float lo = min(lm, min(min(nw, ne), min(sw, se)));
    float hi = max(lm, max(max(nw, ne), max(sw, se)));
    if (hi - lo < max(0.0312, hi * 0.125))
        return m; // no edge here
    vec2 dir = vec2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    float reduce = max((nw + ne + sw + se) * (0.25 / 8.0), 1.0 / 128.0);
    float k = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * k, vec2(-8.0), vec2(8.0)) * px;
    vec3 a = 0.5 * (at(uv + dir * (1.0 / 3.0 - 0.5)) + at(uv + dir * (2.0 / 3.0 - 0.5)));
    vec3 b = a * 0.5 + 0.25 * (at(uv - dir * 0.5) + at(uv + dir * 0.5));
    float lb = luma(b);
    return lb < lo || lb > hi ? a : b;
}

// Sharpening that adapts to the local contrast (the idea of AMD's FidelityFX CAS): the
// four neighbours are subtracted with a weight that is smaller where the neighbourhood
// already has strong contrast, so edges don't get bright halos.
vec3 sharpen(vec2 uv, vec3 c, float amount)
{
    vec2 px = u_size.zw;
    vec3 n = at(uv + vec2(0.0, -px.y)), s = at(uv + vec2(0.0, px.y));
    vec3 w = at(uv + vec2(-px.x, 0.0)), e = at(uv + vec2(px.x, 0.0));
    vec3 lo = min(c, min(min(n, s), min(w, e)));
    vec3 hi = max(c, max(max(n, s), max(w, e)));
    vec3 room = clamp(min(lo, 1.0 - hi) / max(hi, vec3(1.0 / 256.0)), 0.0, 1.0);
    vec3 wt = sqrt(room) * (-1.0 / mix(8.0, 5.0, amount));
    return clamp((c + (n + s + w + e) * wt) / (1.0 + 4.0 * wt), 0.0, 1.0);
}

void main()
{
    vec3 c = at(v_uv);
    vec3 col = u_fx.y > 0.5 ? fxaa(v_uv, c) : c;
    if (u_fx.x > 0.0)
        col += sharpen(v_uv, c, u_fx.x) - c;
    col = (col - 0.5) * u_color.y + 0.5 + u_color.x;
    col = mix(vec3(luma(col)), col, u_color.z);
    col = pow(clamp(col, 0.0, 1.0), vec3(u_color.w));
    o_color = vec4(col, 1.0);
}
