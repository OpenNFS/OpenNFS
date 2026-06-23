in vec2 textureUV;
uniform sampler2D modelTexture;
out vec4 colour;
void main() { colour=texture(modelTexture,textureUV); if(colour.a<0.1) discard; }
