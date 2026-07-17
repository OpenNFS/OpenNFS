layout(location=0) in vec3 position;
layout(location=1) in vec2 uv;
layout(location=2) in vec2 shade;
uniform mat4 projectionRotation;
uniform float cameraHeight;
uniform vec2 uvOffset;
out vec2 cloudUV;
out vec2 cloudShade;
out float fogDepth;
void main() {
    vec4 projected=projectionRotation*vec4(-position.x,position.y-cameraHeight,position.z,1.0);
    gl_Position=projected.xyww;
    fogDepth=projected.w;
    cloudUV=uv+uvOffset;
    cloudShade=shade;
}
