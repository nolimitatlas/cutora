#version 440
// Places a layer on the canvas: position, mask, motion blur and blend mode.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
layout(std140, binding = 0) uniform U {
    vec4 res;    // canvas size in project pixels, layer size in project pixels
    vec4 t;
    vec4 m0;     // canvas position -> layer uv, now
    vec4 d0;     // offset now, offset before
    vec4 m1;     // the same matrix one shutter interval earlier
    vec4 o0;     // opacity, blend mode, motion blur samples, uses base texture
    vec4 mask;   // type, invert, feather, corner radius
    vec4 maskR;  // centre, half size (units of layer height)
    vec4 maskA;  // cos, sin
} u;
layout(binding = 1) uniform sampler2D tex0;
layout(binding = 2) uniform sampler2D base;

float maskAlpha(vec2 q)
{
    float type = u.mask.x;
    if (type < 0.5)
        return 1.0;
    float aspect = u.res.z / u.res.w;
    vec2 p = (q - 0.5) * vec2(aspect, 1.0) - u.maskR.xy;
    p = vec2(p.x * u.maskA.x + p.y * u.maskA.y, -p.x * u.maskA.y + p.y * u.maskA.x);
    vec2 h = u.maskR.zw;
    float d;
    if (type < 1.5) {
        float r = u.mask.w * min(h.x, h.y);
        vec2 e = abs(p) - h + r;
        d = length(max(e, 0.0)) + min(max(e.x, e.y), 0.0) - r;
    } else if (type < 2.5) {
        d = (length(p / h) - 1.0) * min(h.x, h.y);
    } else if (type < 3.5) {
        d = p.y;
    } else if (type < 4.5) {
        d = abs(p.y) - h.y;
    } else if (type < 5.5) { // heart
        vec2 s = vec2(abs(p.x) / h.x, -p.y / h.y) * vec2(1.13, 1.1) + vec2(0.0, 0.1);
        float a = s.x * s.x + s.y * s.y - 1.0;
        float f = a * a * a - s.x * s.x * s.y * s.y * s.y;
        d = sign(f) * pow(abs(f), 1.0 / 3.0) * 0.25 * min(h.x, h.y);
    } else { // five-pointed star
        vec2 s = p / h;
        float an = atan(s.x, -s.y), sec = 6.2831853 / 5.0;
        an = abs(mod(an + sec * 0.5, sec) - sec * 0.5);
        vec2 v = length(s) * vec2(cos(an), sin(an));
        vec2 a = vec2(1.0, 0.0), b = 0.42 * vec2(cos(sec * 0.5), sin(sec * 0.5));
        vec2 n = normalize(vec2(a.y - b.y, b.x - a.x));
        d = -dot(v - a, n) * min(h.x, h.y);
    }
    float px = 0.75 / u.res.w;
    float f = max(u.mask.z * 0.5, px);
    float a = 1.0 - smoothstep(-f, f, d);
    return u.mask.y > 0.5 ? 1.0 - a : a;
}

vec4 layerAt(vec2 c, float k, vec2 fw)
{
    vec4 m = mix(u.m0, u.m1, k);
    vec2 q = vec2(dot(m.xy, c), dot(m.zw, c)) + mix(u.d0.xy, u.d0.zw, k);
    vec2 e = clamp(min(q, 1.0 - q) / fw + 0.5, 0.0, 1.0); // smooth outer edge
    float a = e.x * e.y;
    return a <= 0.0 ? vec4(0.0) : texture(tex0, q) * a * maskAlpha(q);
}

float lum(vec3 c) { return dot(c, vec3(0.3, 0.59, 0.11)); }
vec3 clipColor(vec3 c)
{
    float l = lum(c), n = min(c.r, min(c.g, c.b)), x = max(c.r, max(c.g, c.b));
    if (n < 0.0) c = l + (c - l) * l / (l - n);
    if (x > 1.0) c = l + (c - l) * (1.0 - l) / (x - l);
    return c;
}
vec3 softLight(vec3 b, vec3 s)
{
    vec3 d = mix(((16.0 * b - 12.0) * b + 4.0) * b, sqrt(b), step(0.25, b));
    return mix(b - (1.0 - 2.0 * s) * b * (1.0 - b), b + (2.0 * s - 1.0) * (d - b), step(0.5, s));
}
vec3 blend(vec3 b, vec3 s)
{
    int m = int(u.o0.y + 0.5);
    if (m == 1) return b * s;
    if (m == 2) return b + s - b * s;
    if (m == 3) return mix(2.0 * b * s, 1.0 - 2.0 * (1.0 - b) * (1.0 - s), step(0.5, b));
    if (m == 4) return softLight(b, s);
    if (m == 5) return mix(2.0 * b * s, 1.0 - 2.0 * (1.0 - b) * (1.0 - s), step(0.5, s));
    if (m == 6) return min(b + s, 1.0);
    if (m == 7) return min(b, s);
    if (m == 8) return max(b, s);
    if (m == 9) return min(b / max(1.0 - s, 1e-4), 1.0);
    if (m == 10) return 1.0 - min((1.0 - b) / max(s, 1e-4), 1.0);
    if (m == 11) return abs(b - s);
    if (m == 12) return b + s - 2.0 * b * s;
    if (m == 13) return clipColor(s + lum(b) - lum(s));
    if (m == 14) return clipColor(b + lum(s) - lum(b));
    return s;
}

void main()
{
    vec2 c = uv * u.res.xy;
    vec2 fw = vec2(length(u.m0.xy), length(u.m0.zw)) * (u.res.y / u.t.z);
    fw = max(fw, 1e-6);
    int n = int(u.o0.z + 0.5);
    vec4 s = vec4(0.0);
    if (n <= 1) {
        s = layerAt(c, 0.0, fw);
    } else {
        for (int i = 0; i < n; ++i)
            s += layerAt(c, float(i) / float(n - 1), fw);
        s /= float(n);
    }
    s *= u.o0.x;
    if (u.o0.w > 0.5) {
        vec4 b = texture(base, uv);
        vec3 cb = b.a > 0.0 ? b.rgb / b.a : vec3(0.0);
        vec3 cs = s.a > 0.0 ? s.rgb / s.a : vec3(0.0);
        vec3 mixed = mix(cs, blend(clamp(cb, 0.0, 1.0), clamp(cs, 0.0, 1.0)), b.a);
        o = vec4(mixed * s.a + b.rgb * (1.0 - s.a), s.a + b.a * (1.0 - s.a));
    } else {
        o = s;
    }
}
