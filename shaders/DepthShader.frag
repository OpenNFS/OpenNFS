// Ouput data
layout(location = 0) out float fragmentdepth;

// Discard pixels for depth buffer based on Alpha (This might nerf perf)
in vec2 UV;
flat in uint texIndex;
uniform sampler2DArray textureArray;
uniform sampler2D carTexture;
uniform bool singleTexture;
uniform float alphaCutoff;

void main(){
    vec4 tempColor = (singleTexture ? texture(carTexture, UV) : texture(textureArray, vec3(UV, texIndex))).rgba;
    if (tempColor.a < alphaCutoff)
         discard;

    // Not really needed, OpenGL does it anyway
    fragmentdepth = gl_FragCoord.z;
}