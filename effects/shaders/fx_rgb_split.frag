#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float a = radians(P(1)), k = P(0) * 0.04 * (1.0 + P(2) * (noise(vec2(TIME * 12.0, SEED * 9.0)) * 3.0 - 1.5));
    vec2 d = vec2(cos(a) / ASPECT, -sin(a)) * k;
    vec4 r = texture(tex0, uv + d), g = texture(tex0, uv), b = texture(tex0, uv - d);
    o = vec4(r.r, g.g, b.b, max(g.a, max(r.a, b.a)));
}
