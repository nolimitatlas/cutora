#version 440
// Turns a decoded picture into premultiplied RGB: colour matrix, tone mapping,
// crop, rotation, mirroring and chroma key.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
layout(std140, binding = 0) uniform U {
    vec4 res;    // output size, source size (as displayed)
    vec4 t;
    vec4 crop;   // left, top, width, height
    vec4 kind;   // 0 rgba / 1 yuv420 / 2 nv12, sample scale, full range, matrix
    vec4 flags;  // rotation / 90, flip h, flip v, transfer (1 PQ, 2 HLG)
    vec4 key;    // rgb, enabled
    vec4 keyp;   // similarity, smoothness, spill, premultiplied
    vec4 steady; // stabilisation: a, b, shift in picture heights around the centre
    vec4 shape;  // width / height
} u;
layout(binding = 1) uniform sampler2D tex0;
layout(binding = 2) uniform sampler2D tex1;
layout(binding = 3) uniform sampler2D tex2;

vec3 yuv(vec3 c)
{
    if (u.kind.z < 0.5)
        c = vec3((c.x - 16.0 / 255.0) * 255.0 / 219.0, (c.yz - 128.0 / 255.0) * 255.0 / 224.0);
    else
        c.yz -= 128.0 / 255.0;
    float kr = u.kind.w > 1.5 ? 0.2627 : u.kind.w > 0.5 ? 0.2126 : 0.299;
    float kb = u.kind.w > 1.5 ? 0.0593 : u.kind.w > 0.5 ? 0.0722 : 0.114;
    float r = c.x + 2.0 * (1.0 - kr) * c.z;
    float b = c.x + 2.0 * (1.0 - kb) * c.y;
    return vec3(r, (c.x - kr * r - kb * b) / (1.0 - kr - kb), b);
}

vec3 toneMap(vec3 c)
{
    c = clamp(c, 0.0, 1.0);
    vec3 lin; // 1.0 = reference white (203 nits)
    if (u.flags.w < 1.5) {
        vec3 e = pow(c, vec3(1.0 / 78.84375));
        lin = pow(max(e - 0.8359375, 0.0) / (18.8515625 - 18.6875 * e), vec3(1.0 / 0.1593017578125)) * (10000.0 / 203.0);
    } else {
        vec3 s = mix(c * c / 3.0, (exp((c - 0.55991073) / 0.17883277) + 0.28466892) / 12.0, step(0.5, c));
        lin = s * pow(max(dot(s, vec3(0.2627, 0.6780, 0.0593)), 1e-5), 0.2) * (1000.0 / 203.0);
    }
    lin = mat3(1.6605, -0.1246, -0.0182, -0.5876, 1.1329, -0.1006, -0.0728, -0.0083, 1.1187) * lin;
    lin = max(lin, 0.0);
    // Leaves everything up to 0.7 alone and rolls the highlights off smoothly.
    float m = max(lin.r, max(lin.g, lin.b));
    if (m > 0.7) {
        float x = m - 0.7;
        lin *= (0.7 + 0.3 * x / (x + 0.3)) / m;
    }
    return pow(lin, vec3(1.0 / 2.2));
}

vec4 fetch(vec2 p)
{
    p = u.crop.xy + p * u.crop.zw;
    vec2 q = (p - 0.5) * vec2(u.shape.x, 1.0);
    p = vec2(u.steady.x * q.x - u.steady.y * q.y, u.steady.y * q.x + u.steady.x * q.y) + u.steady.zw;
    p = p / vec2(u.shape.x, 1.0) + 0.5;
    if (u.flags.x > 2.5) p = vec2(1.0 - p.y, p.x);
    else if (u.flags.x > 1.5) p = 1.0 - p;
    else if (u.flags.x > 0.5) p = vec2(p.y, 1.0 - p.x);
    if (u.kind.x < 0.5) {
        vec4 c = texture(tex0, p);
        return u.keyp.w > 0.5 ? c : vec4(c.rgb * c.a, c.a);
    }
    vec3 c;
    c.x = texture(tex0, p).r;
    c.yz = u.kind.x > 1.5 ? texture(tex1, p).rg : vec2(texture(tex1, p).r, texture(tex2, p).r);
    c = yuv(c * u.kind.y);
    if (u.flags.w > 0.5)
        c = toneMap(c);
    return vec4(clamp(c, 0.0, 1.0), 1.0);
}

vec2 chroma(vec3 c) { return vec2(dot(c, vec3(-0.1146, -0.3854, 0.5)), dot(c, vec3(0.5, -0.4542, -0.0458))); }

void main()
{
    vec2 p = uv;
    if (u.flags.y > 0.5) p.x = 1.0 - p.x;
    if (u.flags.z > 0.5) p.y = 1.0 - p.y;
    vec4 c;
    vec2 ratio = u.res.zw * u.crop.zw / u.res.xy;
    if (max(ratio.x, ratio.y) > 1.5) { // shrinking: average so that fine detail does not shimmer
        vec2 d = 0.25 / u.res.xy;
        c = 0.25 * (fetch(p + d * vec2(-1, -1)) + fetch(p + d * vec2(1, -1)) + fetch(p + d * vec2(-1, 1)) + fetch(p + d));
    } else {
        c = fetch(p);
    }
    if (u.key.w > 0.5 && c.a > 0.0) {
        vec3 rgb = c.rgb / c.a;
        vec2 k = chroma(u.key.rgb), q = chroma(rgb);
        float d = distance(q, k);
        float lo = u.keyp.x * 0.5;
        float a = smoothstep(lo, lo + 0.005 + u.keyp.y * 0.5, d);
        // Remove what is left of the key colour from the edges.
        vec2 n = normalize(k + 1e-5);
        float spill = max(dot(q, n), 0.0) * u.keyp.z;
        vec2 s = n * spill;
        rgb -= vec3(1.5748 * s.y, -0.1873 * s.x - 0.4681 * s.y, 1.8556 * s.x);
        c = vec4(clamp(rgb, 0.0, 1.0) * c.a * a, c.a * a);
    }
    o = c;
}
