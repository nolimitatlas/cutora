#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec2 q = (uv - 0.5) * vec2(ASPECT, 1.0);
    float r = length(q), k = mix(90.0, 15.0, P(2));
    o = texture(tex0, uv + q / max(r, 1e-3) * sin(r * k - TIME * P(1) * 8.0) * P(0) * 0.03);
}
