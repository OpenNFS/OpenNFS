uniform mat4 projection;
uniform vec3 corners[4];
out vec2 sunUV;
void main() {
    const int indices[6]=int[6](0,1,2,0,2,3);
    const vec2 uvs[4]=vec2[4](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,1));
    int index=indices[gl_VertexID];
    vec3 p=corners[index];
    vec4 projected=projection*vec4(p.x,p.y,-p.z,1);
    gl_Position=projected.xyww;
    sunUV=uvs[index];
}
