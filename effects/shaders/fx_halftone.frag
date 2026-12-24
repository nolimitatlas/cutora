#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
float dots(vec2 q, float a, float v) { q = rot(a) * q; vec2 g = fract(q) - 0.5; return smoothstep(0.08, -0.08, length(g) - sqrt(clamp(1.0 - v, 0.0, 1.0)) * 0.7); }
void main()
{
    vec4 c = texture(tex0, uv);
    vec2 q = uv * vec2(ASPECT, 1.0) * mix(220.0, 45.0, P(1));
    vec3 h = vec3(1.0) - vec3(dots(q, 0.26, c.r), dots(q, 1.31, c.g), dots(q, 0.0, c.b));
    o = vec4(mix(c.rgb, h * c.a, P(0)), c.a);
}
