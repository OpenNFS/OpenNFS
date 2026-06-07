layout(location = 0) in vec2 position;
layout(location = 1) in vec3 textureAndBrightness;
uniform vec2 displaySize;
out vec2 uv;
out float brightness;
void main() {
    gl_Position = vec4(position.x / displaySize.x * 2.0 - 1.0,
                       1.0 - position.y / displaySize.y * 2.0, 0.0, 1.0);
    uv = textureAndBrightness.xy;
    brightness = textureAndBrightness.z;
}
