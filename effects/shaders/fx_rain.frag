#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    float s = 0.0;
    for (int i = 0; i < 4; ++i) {
        float z = 1.0 + float(i) * 0.6;
        vec2 q = uv * vec2(ASPECT, 1.0);
        q.x += q.y * 0.12;
        q *= vec2(28.0, 2.2) * z;
        float col = floor(q.x);
        q.y -= TIME * P(1) * 9.0 * (0.8 + 0.4 * hash2(vec2(col, float(i))));
        vec2 g = vec2(col, floor(q.y));
        s += smoothstep(0.08, 0.0, abs(fract(q.x) - 0.5)) * smoothstep(0.0, 0.5, fract(q.y)) * step(1.0 - P(0) * 0.5, hash2(g + float(i) * 13.0)) * smoothstep(1.0, 0.6, fract(q.y));
    }
    o = lit(vec4(c.rgb * (1.0 - 0.15 * P(0)), c.a), vec3(0.75, 0.85, 1.0) * s * 0.35);
}
