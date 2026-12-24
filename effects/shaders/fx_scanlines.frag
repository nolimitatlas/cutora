#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec2 q = uv * 2.0 - 1.0;
    q *= 1.0 + P(1) * 0.12 * (q.yx * q.yx);
    vec2 p = q * 0.5 + 0.5;
    vec4 c = texture(tex0, p);
    float s = 0.5 + 0.5 * cos(p.y * 2.0 * PI * 240.0), m = fract(p.x * 240.0 * ASPECT);
    vec3 g = vec3(step(m, 0.34), step(0.33, m) * step(m, 0.67), step(0.66, m)) * 0.6 + 0.8;
    vec3 v = c.rgb * mix(vec3(1.0), g * (0.65 + 0.5 * s), P(0));
    vec2 e = smoothstep(vec2(1.0), vec2(0.985), abs(q));
    o = vec4(clamp(v * e.x * e.y, 0.0, c.a), c.a);
}
