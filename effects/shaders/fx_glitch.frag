#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float f = floor(TIME * P(1) * 12.0), on = step(1.0 - P(0) * 0.9, hash1(floor(f / 3.0) + 2.0));
    vec2 n = vec2(4.0, mix(60.0, 8.0, P(2)));
    float row = floor(uv.y * n.y + hash1(f) * 5.0), h = hash2(vec2(row, f + SEED * 100.0));
    float s = step(1.0 - P(0) * 0.5, h) * (hash2(vec2(row, f + 31.0)) - 0.5) * 0.35 * on;
    vec2 cell = floor(uv * vec2(ASPECT * n.y * 0.3, n.y * 0.5));
    float block = step(1.0 - P(0) * 0.06, hash2(cell + f * 1.7)) * on;
    vec2 p = uv + vec2(s + block * 0.12, block * 0.05);
    float k = (0.004 + abs(s) * 0.15) * on * P(0);
    vec4 g = texture(tex0, p);
    o = vec4(texture(tex0, p + vec2(k, 0.0)).r, g.g, texture(tex0, p - vec2(k, 0.0)).b, g.a);
    o.rgb = mix(o.rgb, vec3(o.a) - o.rgb, block * step(0.7, hash2(cell + f)) * 0.6);
}
