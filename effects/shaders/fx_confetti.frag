#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    for (int i = 0; i < 4; ++i) {
        float z = 6.0 + float(i) * 2.5;
        vec2 q = uv * vec2(ASPECT, 1.0) * z + vec2(sin(TIME * 1.3 + float(i) * 2.0) * 0.3 + float(i) * 3.7, -TIME * P(1) * (2.2 - float(i) * 0.25));
        vec2 g = floor(q), f = fract(q) - 0.5 - (vec2(hash2(g + 5.0), hash2(g + 6.0)) - 0.5) * 0.5;
        float a = TIME * (2.0 + 4.0 * hash2(g)) + hash2(g + 7.0) * 6.0;
        f = rot(a) * f;
        f.y /= max(abs(cos(a * 1.7)), 0.15);
        float m = step(abs(f.x), 0.07) * step(abs(f.y), 0.12) * step(1.0 - P(0) * 0.6, hash2(g + 70.0));
        vec3 k = 0.55 + 0.45 * cos(6.2831 * (hash2(g + 90.0) + vec3(0.0, 0.33, 0.67)));
        c = mix(c, vec4(k * c.a, c.a), m);
    }
    o = c;
}
