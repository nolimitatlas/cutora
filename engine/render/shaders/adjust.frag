#version 440
// All colour controls in one pass.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
layout(std140, binding = 0) uniform U {
    vec4 res;   // size, aspect, seed
    vec4 t;
    vec4 a;     // exposure, brightness, contrast, saturation
    vec4 b;     // vibrance, temperature, tint, hue (radians)
    vec4 c;     // highlights, shadows, fade, sharpness
    vec4 d;     // vignette, grain, lut amount, lut size
    vec4 lift, gamma, gain; // w: has curves, has hsl, strength of the whole pass
    vec4 hsl[8];
} u;
layout(binding = 1) uniform sampler2D tex0;
layout(binding = 2) uniform sampler2D curves;
layout(binding = 3) uniform sampler2D lut;

const vec3 W = vec3(0.2126, 0.7152, 0.0722);

vec3 toHsv(vec3 c)
{
    vec4 p = mix(vec4(c.bg, -1.0, 2.0 / 3.0), vec4(c.gb, 0.0, -1.0 / 3.0), step(c.b, c.g));
    vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
    float d = q.x - min(q.w, q.y);
    return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + 1e-10)), d / (q.x + 1e-10), q.x);
}
vec3 toRgb(vec3 c)
{
    vec3 p = abs(fract(c.xxx + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0);
    return c.z * mix(vec3(1.0), clamp(p - 1.0, 0.0, 1.0), c.y);
}
float hash(vec2 p)
{
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
vec3 sampleLut(vec3 c)
{
    float n = u.d.w;
    c = clamp(c, 0.0, 1.0) * (n - 1.0);
    float z = floor(c.b), f = c.b - z;
    vec2 p = vec2((c.r + 0.5) / (n * n), (c.g + 0.5) / n);
    vec3 lo = texture(lut, p + vec2(z / n, 0.0)).rgb;
    vec3 hi = texture(lut, p + vec2(min(z + 1.0, n - 1.0) / n, 0.0)).rgb;
    return mix(lo, hi, f);
}

void main()
{
    vec4 src = texture(tex0, uv);
    if (src.a <= 0.0) {
        o = vec4(0.0);
        return;
    }
    vec3 c = src.rgb / src.a;
    if (u.c.w > 0.0) {
        vec2 px = 1.0 / u.res.xy;
        vec3 n = texture(tex0, uv + vec2(px.x, 0)).rgb + texture(tex0, uv - vec2(px.x, 0)).rgb
               + texture(tex0, uv + vec2(0, px.y)).rgb + texture(tex0, uv - vec2(0, px.y)).rgb;
        c += (c - n * 0.25 / src.a) * u.c.w * 2.0;
    }
    vec3 before = c;

    c *= exp2(u.a.x * 2.0);
    c *= vec3(1.0 + 0.3 * u.b.y, 1.0 + 0.04 * u.b.y - 0.2 * u.b.z, 1.0 - 0.3 * u.b.y) * vec3(1.0 + 0.1 * u.b.z, 1.0, 1.0 + 0.1 * u.b.z);
    c += u.a.y * 0.4;
    c = (c - 0.5) * (u.a.z > 0.0 ? 1.0 + u.a.z * 1.2 : 1.0 + u.a.z * 0.8) + 0.5;
    c = max(c, 0.0);

    float l = dot(c, W);
    c += c * u.c.x * smoothstep(0.35, 1.0, l) * 0.6;
    c += (c * 0.8 + 0.06) * u.c.y * (1.0 - smoothstep(0.0, 0.55, l)) * 0.9;

    c = max(c * (1.0 + u.gain.rgb * 0.8) + u.lift.rgb * 0.35 * (1.0 - clamp(c, 0.0, 1.0)), 0.0);
    c = pow(c, exp2(-u.gamma.rgb * 1.2));

    if (u.b.w != 0.0) { // rotate around the grey axis
        float s = sin(u.b.w), k = cos(u.b.w);
        const vec3 g = vec3(0.57735);
        c = c * k + cross(g, c) * s + g * dot(g, c) * (1.0 - k);
    }
    l = dot(c, W);
    float mx = max(c.r, max(c.g, c.b)), mn = min(c.r, min(c.g, c.b));
    float sat = 1.0 + u.a.w + u.b.x * (1.0 - clamp(mx - mn, 0.0, 1.0));
    c = mix(vec3(l), c, max(sat, 0.0));

    if (u.gamma.w > 0.5) {
        vec3 h = toHsv(clamp(c, 0.0, 1.0));
        // Band centres: red, orange, yellow, green, aqua, blue, purple, magenta.
        const float centre[9] = float[9](0.0, 0.0833, 0.1667, 0.3333, 0.5, 0.6667, 0.7639, 0.8611, 1.0);
        vec3 shift = vec3(0.0);
        for (int i = 0; i < 8; ++i) {
            float x = clamp((h.x - centre[i]) / (centre[i + 1] - centre[i]), 0.0, 1.0);
            if (h.x >= centre[i] && h.x <= centre[i + 1])
                shift = mix(u.hsl[i].xyz, u.hsl[(i + 1) % 8].xyz, smoothstep(0.0, 1.0, x));
        }
        float w = smoothstep(0.02, 0.2, h.y);
        h.x = fract(h.x + shift.x * 0.0833 * w);
        h.y = clamp(h.y * (1.0 + shift.y * w), 0.0, 1.0);
        h.z = h.z * (1.0 + shift.z * 0.6 * w * h.y);
        c = toRgb(h);
    }
    if (u.lift.w > 0.5) {
        c = clamp(c, 0.0, 1.0) * (255.0 / 256.0) + 0.5 / 256.0;
        c = vec3(texture(curves, vec2(c.r, 0.5)).r, texture(curves, vec2(c.g, 0.5)).g, texture(curves, vec2(c.b, 0.5)).b);
    }
    if (u.d.w > 1.5)
        c = mix(c, sampleLut(c), u.d.z);

    c = c * (1.0 - 0.25 * u.c.z) + 0.12 * u.c.z;
    vec2 q = (uv - 0.5) * vec2(min(u.res.z, 1.6), 1.0);
    float v = smoothstep(0.25, 0.95, length(q));
    c = u.d.x > 0.0 ? c * (1.0 - v * u.d.x) : c + v * -u.d.x * 0.7;
    if (u.d.y > 0.0)
        c += (hash(floor(uv * u.res.xy * min(1.0, 1080.0 / u.res.y)) + u.t.x * 61.7) - 0.5) * u.d.y * 0.35;

    c = mix(before, c, u.gain.w);
    o = vec4(clamp(c, 0.0, 1.0) * src.a, src.a);
}
