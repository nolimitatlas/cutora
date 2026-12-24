#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 s = vec4(0.0);
    float j = hash2(uv * u.res.xy);
    for (int i = 0; i < 20; ++i)
        s += texture(tex0, turn(uv, P(0) * 0.6 * ((float(i) + j) / 20.0 - 0.5), 1.0));
    o = s / 20.0;
}
