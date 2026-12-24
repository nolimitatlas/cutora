#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    vec3 s = vec3(0.0);
    for (int i = 0; i < 3; ++i) {
        vec2 q = uv * vec2(ASPECT, 1.0) * (2.5 + float(i)) + vec2(float(i) * 5.0 + TIME * P(1) * 0.08, TIME * P(1) * 0.15 * (1.0 + float(i) * 0.4));
        vec2 g = floor(q), f = fract(q) - 0.5 - (vec2(hash2(g + 3.0), hash2(g + 8.0)) - 0.5) * 0.5;
        float r = (0.10 + 0.14 * P(2)) * (0.6 + 0.6 * hash2(g)), d = length(f);
        float k = smoothstep(r, r * 0.86, d) * (0.5 + 0.5 * smoothstep(r * 0.6, r, d)) * step(0.45, hash2(g + 30.0));
        s += mix(u.c[0].rgb, u.c[1].rgb, hash2(g + 60.0)) * k * (0.6 + 0.4 * sin(TIME + hash2(g) * 6.0));
    }
    o = vec4(c.rgb + s * P(0) * (c.a - c.rgb), c.a);
}
