in vec2 lampUV;
in float fogDepth;
uniform vec3 lampColour;
out vec4 colour;
void main() {
    float distanceSquared = dot(lampUV, lampUV);
    if (distanceSquared >= 1.0) discard;
    float glow = exp(-distanceSquared * 5.0) * (1.0 - distanceSquared);
    // Additive light fades out in fog rather than adding the fog's own colour.
    colour = vec4(ApplyTrackFog(lampColour * glow, fogDepth), 1);
}
