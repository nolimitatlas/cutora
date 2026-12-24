#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    vec2 q = (uv - 0.5) * vec2(ASPECT, 1.0);
    float a = atan(q.y, q.x) / (2.0 * PI) + 0.5, f = floor(TIME * P(1) * 14.0);
    float l = smoothstep(0.62, 0.95, noise(vec2(a * 180.0, f * 13.0))) * smoothstep(P(2) * 0.8, P(2) * 0.8 + 0.4, length(q) * (0.8 + 0.4 * hash2(vec2(floor(a * 180.0), f))));
    o = c + (vec4(u.c[0].rgb * c.a, c.a) - c) * l * P(0);
}
