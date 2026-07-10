uniform sampler2D sunTexture;
in vec2 sunUV;
out vec4 colour;
void main() { colour=texture(sunTexture,sunUV); }
