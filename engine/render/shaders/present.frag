#version 440
// Final step: fits the canvas into the view and rounds to 8 bits without banding.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
layout(std140, binding = 0) uniform U {
    vec4 res;   // target size
    vec4 t;
    vec4 rect;  // canvas rectangle in target uv: x, y, w, h
    vec4 back;  // colour outside
    vec4 f;     // keep alpha (straight), dither
} u;
layout(binding = 1) uniform sampler2D tex0;
float hash(vec2 p)
{
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
void main()
{
    vec2 q = (uv - u.rect.xy) / u.rect.zw;
    if (any(lessThan(q, vec2(0.0))) || any(greaterThan(q, vec2(1.0)))) {
        o = u.back;
        return;
    }
    vec4 c = texture(tex0, q);
    if (u.f.x > 0.5)
        c.rgb = c.a > 0.0 ? c.rgb / c.a : vec3(0.0);
    else
        c.a = 1.0;
    c.rgb += (hash(uv * u.res.xy) - 0.5) / 255.0 * u.f.y;
    o = c;
}
