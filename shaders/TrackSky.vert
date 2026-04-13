out vec3 viewRay;
uniform mat4 inverseProjection;
uniform mat3 cameraRotation;

void main() {
    vec2 corner = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vec2 clip = corner * 2.0 - 1.0;
    vec4 ray = inverseProjection * vec4(clip, 1.0, 1.0);
    viewRay = cameraRotation * ray.xyz;
    gl_Position = vec4(clip, 1.0, 1.0);
}
