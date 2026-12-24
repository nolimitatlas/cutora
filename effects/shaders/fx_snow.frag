#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    float s = 0.0;
    for (int i = 0; i < 5; ++i) {
        float z = 1.0 + float(i) * 0.7;
        vec2 q = uv * vec2(ASPECT, 1.0) * 5.0 * z + vec2(sin(TIME * 0.6 + float(i)) * 0.4 + float(i) * 7.0, -TIME * P(1) * 1.6);
        vec2 g = floor(q), f = fract(q) - 0.5;
        vec2 r = (vec2(hash2(g + float(i)), hash2(g + 40.0 + float(i))) - 0.5) * 0.7;
        s += smoothstep(0.14 * (0.4 + P(2)), 0.0, length(f - r)) * step(1.0 - P(0) * 0.8, hash2(g + 9.0)) * (1.0 - float(i) * 0.14);
    }
    o = lit(c, vec3(s * 0.9));
}
