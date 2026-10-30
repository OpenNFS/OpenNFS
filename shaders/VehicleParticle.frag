in vec3 uv;
in vec4 tint;
in float emission;
in float fogDepth;
uniform sampler2DArray sprites;
out vec4 colour;
void main() {
    vec4 sampleColour = texture(sprites, uv) * tint;
    if (sampleColour.a < 0.003) discard;
    float visibility = 1.0;
    if (fogEnabled) {
        float depth = max(fogDepth, 1.0);
        float exponent = floor(log2(depth));
        float coordinate = clamp(exponent * 4.0 + 8.0 - 8.0 * exp2(exponent) / depth, 0.0, 63.0);
        int index = int(floor(coordinate));
        visibility -= mix(fogTable[index], fogTable[min(index + 1, 63)], fract(coordinate));
    }
    vec3 rgb = mix(emission > 0.5 ? vec3(0.0) : fogColour, sampleColour.rgb, visibility);
    // Premultiplied output supports ordinary alpha and additive sprites in the
    // same depth-sorted batch. World depth is tested but never overwritten.
    colour = vec4(rgb * sampleColour.a, emission > 0.5 ? 0.0 : sampleColour.a);
}
