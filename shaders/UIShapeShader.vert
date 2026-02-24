layout (location = 0) in vec4 vertexPosition_modelspace; // <vec2 pos, vec2 unused>

uniform mat4 projectionMatrix;
uniform float layer;
out vec2 uv;

void main()
{
    gl_Position = projectionMatrix * vec4(vertexPosition_modelspace.xy, 0.0, 1.0);
    gl_Position.z = layer;
    uv = vertexPosition_modelspace.zw;
}
