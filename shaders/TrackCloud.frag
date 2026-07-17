in vec2 cloudUV;
in vec2 cloudShade;
in float fogDepth;
uniform sampler2D cloudTexture;
out vec4 colour;
void main() {
    colour=texture(cloudTexture,cloudUV)*vec4(vec3(cloudShade.x),cloudShade.y);
    colour.rgb=ApplyTrackFog(colour.rgb,fogDepth);
}
