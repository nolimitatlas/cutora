#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float f = floor(TIME * 18.0), h = hash1(f);
    vec2 p = uv + (vec2(hash1(f + 1.0), hash1(f + 2.0)) - 0.5) * 0.006 * P(0);
    vec4 c = texture(tex0, p);
    float l = luma(c.rgb);
    vec3 v = mix(c.rgb, mix(vec3(l), l * vec3(1.15, 0.95, 0.72), P(2)), P(0));
    v *= 1.0 - (0.12 * h + 0.45 * smoothstep(0.35, 0.95, length((uv - 0.5) * vec2(1.2, 1.0)))) * P(0);
    float scratch = 0.0, dust = 0.0;
    for (int i = 0; i < 3; ++i) {
        float x = hash1(floor(TIME * 3.0 + float(i) * 0.7) + float(i) * 17.0);
        scratch += smoothstep(0.0012, 0.0, abs(uv.x - x - (noise(vec2(uv.y * 4.0, f)) - 0.5) * 0.004)) * step(0.45, hash1(f + float(i) * 5.0));
    }
    for (int i = 0; i < 6; ++i) {
        vec2 q = vec2(hash1(f * 3.0 + float(i)), hash1(f * 5.0 + float(i) + 40.0));
        vec2 d = (uv - q) * vec2(ASPECT, 1.0);
        dust += smoothstep(0.006 * (0.4 + hash1(f + float(i) + 70.0)), 0.0, length(d) * (0.7 + 0.6 * noise(d * 400.0)));
    }
    v += (scratch * 0.35 - dust * 0.8) * P(1) * c.a;
    v += (hash2(uv * u.res.xy + f * 9.0) - 0.5) * 0.12 * P(0) * c.a;
    o = vec4(clamp(v, 0.0, c.a), c.a);
}
