#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv), s = vec4(0.0);
    for (int i = 0; i < 3; ++i) {
        float a = float(i) * 2.0944 + TIME * 0.4;
        s += texture(tex0, uv + vec2(cos(a) / ASPECT, sin(a)) * P(1) * 0.18) * vec4(i == 0 ? 1.0 : 0.25, i == 1 ? 1.0 : 0.25, i == 2 ? 1.0 : 0.25, 1.0);
    }
    vec4 k = vec4(s.rgb / 1.5, s.a / 3.0);
    o = vec4(mix(c.rgb, min(max(c.rgb, k.rgb), vec3(c.a)), P(0)), c.a);
}
