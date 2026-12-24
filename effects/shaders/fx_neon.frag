#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec2 d = vec2(1.0 / ASPECT, 1.0) * 0.0018;
    float gx = 0.0, gy = 0.0;
    for (int i = -1; i <= 1; ++i) {
        float w = i == 0 ? 2.0 : 1.0, f = float(i);
        gx += w * (luma(texture(tex0, uv + d * vec2(1.0, f)).rgb) - luma(texture(tex0, uv + d * vec2(-1.0, f)).rgb));
        gy += w * (luma(texture(tex0, uv + d * vec2(f, 1.0)).rgb) - luma(texture(tex0, uv + d * vec2(f, -1.0)).rgb));
    }
    vec4 c = texture(tex0, uv);
    float e = smoothstep(0.08, 0.7, length(vec2(gx, gy)));
    vec3 n = mix(u.c[0].rgb, u.c[1].rgb, 0.5 + 0.5 * sin(TIME * 1.5 + (uv.x + uv.y) * 5.0));
    o = vec4(mix(c.rgb, min(c.rgb * P(1) + n * e * 1.5 * c.a, vec3(c.a)), P(0)), c.a);
}
