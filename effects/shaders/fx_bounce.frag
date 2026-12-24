#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float b = abs(sin(TIME * P(1) * PI));
    o = texture(tex0, turn(uv, 0.0, 1.0 + P(0) * 0.2) + vec2(0.0, (b - 0.5) * P(0) * 0.18));
}
