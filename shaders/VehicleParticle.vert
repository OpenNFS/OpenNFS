layout(location=0) in vec3 position;
layout(location=1) in vec3 textureCoordinate;
layout(location=2) in vec4 colour;
layout(location=3) in float additive;
uniform mat4 viewProjection;
uniform mat4 view;
out vec3 uv;
out vec4 tint;
out float emission;
out float fogDepth;
void main() {
    gl_Position = viewProjection * vec4(position, 1.0);
    fogDepth = max(0.0, -(view * vec4(position, 1.0)).z);
    uv = textureCoordinate;
    tint = colour;
    emission = additive;
}
