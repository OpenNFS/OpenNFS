layout(location = 0) in vec3 screenPosition;
layout(location = 1) in vec4 vertexColour;
uniform vec2 displaySize;
out vec4 colour;
void main() {
    gl_Position = vec4(screenPosition.x / displaySize.x * 2.0 - 1.0,
                       1.0 - screenPosition.y / displaySize.y * 2.0,
                       screenPosition.z * 2.0 - 1.0, 1.0);
    colour = vertexColour;
}
