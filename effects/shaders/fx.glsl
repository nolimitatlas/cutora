// Shared by every effect and transition. An effect file includes this and writes
// `o` in main(). Textures hold premultiplied colour; sizes are relative to the
// picture height so results do not depend on resolution.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
layout(std140, binding = 0) uniform U {
    vec4 res;   // width, height, aspect, random seed of this instance
    vec4 t;     // seconds since the clip started, progress 0..1, pass number, (internal)
    vec4 p[6];  // parameters in the order of the manifest
    vec4 c[2];  // colours in the order of the manifest
} u;
layout(binding = 1) uniform sampler2D tex0; // effects: result so far. transitions: outgoing
layout(binding = 2) uniform sampler2D tex1; // effects: untouched input. transitions: incoming

#define P(i) u.p[(i) / 4][(i) % 4]
#define TIME u.t.x
#define PROGRESS u.t.y
#define PASS int(u.t.z + 0.5)
#define ASPECT u.res.z
#define SEED u.res.w
#define PI 3.14159265

float hash1(float n) { return fract(sin(n * 127.1 + SEED * 311.7) * 43758.5453); }
float hash2(vec2 p)
{
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float noise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash2(i), hash2(i + vec2(1, 0)), f.x), mix(hash2(i + vec2(0, 1)), hash2(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) { return 0.5 * noise(p) + 0.25 * noise(p * 2.03 + 7.1) + 0.125 * noise(p * 4.1 + 3.7) + 0.0625 * noise(p * 8.2); }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
mat2 rot(float a) { float s = sin(a), k = cos(a); return mat2(k, s, -s, k); }
// Rotates and scales uv around the centre without distorting the picture.
vec2 turn(vec2 p, float a, float zoom) { vec2 q = (p - 0.5) * vec2(ASPECT, 1.0); q = rot(a) * q / zoom; return q / vec2(ASPECT, 1.0) + 0.5; }
vec4 over(vec4 a, vec4 b) { return a + b * (1.0 - a.a); }
// Adds light on top of a picture, only where the picture is.
vec4 lit(vec4 c, vec3 l) { return vec4(min(c.rgb + l * c.a, vec3(c.a)), c.a); }
