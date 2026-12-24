#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    float s = 0.0;
    for (int i = 0; i < 3; ++i) {
        vec2 q = uv * vec2(ASPECT, 1.0) * (6.0 + float(i) * 4.0) + float(i) * 11.0;
        vec2 g = floor(q), f = fract(q) - 0.5 - (vec2(hash2(g), hash2(g + 20.0)) - 0.5) * 0.6;
        float ph = hash2(g + 50.0), life = max(sin((TIME * P(1) * 0.8 + ph) * 2.0 * PI), 0.0);
        float k = (0.05 + 0.13 * P(2)) * life * life;
        float star = k * k / (abs(f.x * f.y) * 6.0 + dot(f, f) * 0.6 + 1e-4);
        s += min(star, 1.5) * step(1.0 - P(0) * 0.6, hash2(g + 77.0)) * smoothstep(0.5, 0.1, length(f));
    }
    o = lit(c, u.c[0].rgb * s);
}
