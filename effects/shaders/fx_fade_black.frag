#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float left = PROGRESS > 0.0 ? TIME / PROGRESS - TIME : 1e6;
    float k = (P(0) > 0.0 ? smoothstep(0.0, P(0), TIME) : 1.0) * (P(1) > 0.0 ? smoothstep(0.0, P(1), left) : 1.0);
    vec4 c = texture(tex0, uv);
    o = vec4(c.rgb * k, c.a);
}
