out vec2 UV;
flat out uint texIndex;
out vec4 nfsDataOut;
flat out uint debugDataOut;
out vec3 surfaceNormal;
out vec3 fragPosWorldSpace;
out float clipSpaceZ;
uniform float probeDepth=1.0;
uniform float probeAmbient=0.2;
void main() {
    vec2 corners[3] = vec2[3](vec2(-1,-1),vec2(3,-1),vec2(-1,3));
    gl_Position = vec4(corners[gl_VertexID],0,1);
    UV=vec2(0.5); texIndex=0u; nfsDataOut=vec4(vec3(probeAmbient),1);
    debugDataOut=0u; surfaceNormal=vec3(0,0,1);
    fragPosWorldSpace=vec3(0); clipSpaceZ=probeDepth;
}
