#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float n = mix(160.0, 8.0, sqrt(P(0)));
    vec2 g = vec2(floor(n * ASPECT), n);
    o = P(0) <= 0.0 ? texture(tex0, uv) : texture(tex0, (floor(uv * g) + 0.5) / g);
}
