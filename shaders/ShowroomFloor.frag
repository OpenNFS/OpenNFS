in vec2 screen;
out vec4 color;
uniform mat4 inverseViewProjection;
uniform vec3 eye;
uniform float floorHeight;
uniform vec4 footprint;
void main() {
    vec4 farPoint = inverseViewProjection * vec4(screen, 1.0, 1.0);
    vec3 ray = normalize(farPoint.xyz / farPoint.w - eye);
    float t = (floorHeight - eye.y) / ray.y;
    vec3 base = vec3(0.075, 0.080, 0.090);
    if (t > 0.0) {
        vec3 p = eye + ray * t;
        float pool = exp(-dot(p.xz, p.xz) * 0.025);
        vec2 shadowPosition = (p.xz - footprint.xy) / footprint.zw;
        float shadow = exp(-dot(shadowPosition, shadowPosition) * 1.3);
        base += vec3(0.055) * pool;
        base *= 1.0 - shadow * 0.8;
    }
    color = vec4(base, 1.0);
}
