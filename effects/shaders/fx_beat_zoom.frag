#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float b = fract(TIME * P(1) / 60.0), k = exp(-b * 6.0) * P(0) * 0.5;
    vec4 s = vec4(0.0);
    for (int i = 0; i < 10; ++i)
        s += texture(tex0, turn(uv, 0.0, 1.0 + k * (1.0 - 0.25 * float(i) / 10.0)));
    o = s / 10.0;
}
