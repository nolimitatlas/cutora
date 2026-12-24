#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec2 k = vec2(ASPECT, 1.0), q = (uv - 0.5) * k, s = (vec2(P(1), P(2)) - 0.5) * k, d = q - s;
    float r = length(d), an = atan(d.y, d.x);
    vec3 l = u.c[0].rgb * (0.05 / (r + 0.03) + 0.25 * exp(-r * 5.0)) * (0.8 + 0.2 * sin(an * 12.0 + noise(vec2(an * 6.0, 1.0)) * 4.0));
    l += u.c[0].rgb * exp(-abs(d.y) * 90.0) * exp(-abs(d.x) * 2.0) * 0.6;
    for (int i = 0; i < 5; ++i) {
        float f = -0.4 - 0.35 * float(i), z = 0.03 + 0.05 * hash1(float(i));
        float h = length(q - s * f);
        l += mix(vec3(0.3, 0.6, 1.0), vec3(1.0, 0.6, 0.3), hash1(float(i) + 9.0)) * smoothstep(z, z * 0.8, h) * 0.14;
    }
    vec4 c = texture(tex0, uv);
    o = lit(c, l * P(0));
}
