#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float r = length((uv - 0.5) * vec2(ASPECT, 1.0)) / P(1), k = max(1.0 - r, 0.0);
    o = texture(tex0, turn(uv, P(0) * 6.0 * k * k, 1.0));
}
