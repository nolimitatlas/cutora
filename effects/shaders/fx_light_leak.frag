#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float t = TIME * P(1) * 0.25 + SEED * 10.0;
    vec2 q = (uv - 0.5) * vec2(ASPECT, 1.0);
    float a = fbm(q * 1.2 + vec2(t, -t * 0.6)), b = fbm(q * 0.8 - vec2(t * 0.7, t) + 5.0);
    float edge = smoothstep(0.15, 0.95, length(q * vec2(0.8, 1.0)) + (a - 0.45) * 0.9);
    vec3 l = mix(u.c[0].rgb, u.c[1].rgb, b * 1.4) * edge * (0.5 + a) * P(0) * 1.3;
    vec4 c = texture(tex0, uv);
    o = vec4(c.rgb + l * (c.a - c.rgb), c.a);
}
