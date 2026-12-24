#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec2 d = (uv - 0.5) * dot(uv - 0.5, uv - 0.5) * P(0) * 0.12;
    vec4 s = vec4(0.0);
    vec3 w = vec3(0.0);
    for (int i = 0; i < 9; ++i) {
        float k = float(i) / 8.0;
        vec3 m = max(vec3(1.0 - k * 2.0, 1.0 - abs(k - 0.5) * 2.0, k * 2.0 - 1.0), 0.0);
        vec4 c = texture(tex0, uv + d * (k * 2.0 - 1.0));
        s += vec4(c.rgb * m, c.a / 9.0);
        w += m;
    }
    o = vec4(s.rgb / w, s.a);
}
