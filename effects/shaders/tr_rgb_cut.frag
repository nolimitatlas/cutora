#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float v = 1.0 - abs(PROGRESS * 2.0 - 1.0), a = radians(P(1));
    vec2 d = vec2(cos(a) / ASPECT, -sin(a)) * v * P(0) * 0.25;
    vec3 m = smoothstep(vec3(0.25, 0.4, 0.55), vec3(0.45, 0.6, 0.75), vec3(PROGRESS));
    vec4 g = mix(from(uv), to(uv), m.g);
    o = vec4(mix(from(uv + d).r, to(uv + d).r, m.r), g.g, mix(from(uv - d).b, to(uv - d).b, m.b), g.a);
}
