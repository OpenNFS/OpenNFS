uniform mat4 projection, view;
uniform vec3 position;
uniform float radius;
out vec2 lampUV;
out float fogDepth;
void main() {
    const vec2 corners[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(1,1),
                                  vec2(-1,-1), vec2(1,1), vec2(-1,1));
    lampUV = corners[gl_VertexID];
    vec4 center = view * vec4(position, 1);
    center.xy += lampUV * radius;
    gl_Position = projection * center;
    fogDepth = gl_Position.z;
}
