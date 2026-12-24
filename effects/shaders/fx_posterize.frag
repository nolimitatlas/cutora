#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    float n = floor(P(1)) - 1.0;
    o = vec4(mix(c.rgb, min(floor(c.rgb * n + 0.5) / n, vec3(c.a)), P(0)), c.a);
}
