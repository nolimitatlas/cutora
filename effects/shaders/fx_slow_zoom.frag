#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float k = P(0) > 0.0 ? 1.0 + P(0) * 0.5 * PROGRESS : 1.0 - P(0) * 0.5 * (1.0 - PROGRESS);
    o = texture(tex0, turn(uv, 0.0, k));
}
