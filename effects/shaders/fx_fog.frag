#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    vec2 q = uv * vec2(ASPECT, 1.0) * 2.0;
    float t = TIME * P(1) * 0.12;
    float f = fbm(q + vec2(t, 0.0) + fbm(q * 1.7 - vec2(t * 0.8, t * 0.3)) * 1.4);
    f = smoothstep(0.25, 0.8, f) * (0.4 + 0.8 * uv.y) * P(0);
    o = mix(c, vec4(u.c[0].rgb * c.a, c.a), clamp(f, 0.0, 1.0));
}
