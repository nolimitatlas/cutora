#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    float f = floor(TIME * 24.0);
    vec2 q = uv * vec2(ASPECT, 1.0) * 1080.0 / P(1);
    float g = (hash2(floor(q) + f * 7.3) + noise(q * 0.7 + f * 3.1)) - 1.0;
    float l = luma(c.rgb);
    o = vec4(clamp(c.rgb + g * P(0) * 0.32 * (1.0 - 0.6 * l) * c.a, 0.0, c.a), c.a);
}
