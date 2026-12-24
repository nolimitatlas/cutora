#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float k = mix(40.0, 5.0, P(2)), t = TIME * P(1) * 4.0;
    o = texture(tex0, uv + vec2(sin(uv.y * k + t) / ASPECT, cos(uv.x * k * ASPECT + t * 0.8)) * P(0) * 0.05);
}
