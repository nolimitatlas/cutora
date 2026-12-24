#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec2 q = (uv - 0.5) * vec2(ASPECT, 1.0);
    float r = length(q);
    q *= (1.0 + P(0) * 1.6 * (r * r - 0.35)) / P(1);
    o = texture(tex0, q / vec2(ASPECT, 1.0) + 0.5);
}
