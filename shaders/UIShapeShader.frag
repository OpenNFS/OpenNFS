out vec4 color;

uniform vec4 colour;
uniform int fill;
in vec2 uv;

void main()
{
    color = colour;
    if (fill == 1) color.a *= 1.0 - smoothstep(0.0, 1.0, uv.x);
    if (fill == 2) color.a *= pow(max(0.0, 1.0 - length(uv * 2.0 - 1.0)), 2.0);
    if (fill == 3) color.a *= 1.0 - smoothstep(0.0, 1.0, uv.y);
    if (fill == 4) color.a *= smoothstep(0.0, 1.0, uv.y);
}
