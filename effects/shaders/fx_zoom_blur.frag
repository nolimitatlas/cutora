#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec2 c = vec2(P(1), P(2));
    vec4 s = vec4(0.0);
    float j = hash2(uv * u.res.xy);
    for (int i = 0; i < 20; ++i)
        s += texture(tex0, c + (uv - c) * (1.0 - P(0) * 0.4 * (float(i) + j) / 20.0));
    o = s / 20.0;
}
