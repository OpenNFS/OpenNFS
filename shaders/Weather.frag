in vec2 uv;
in float brightness;
uniform sampler2D weatherTexture;
out vec4 colour;
void main() {
    vec4 sampleColour = texture(weatherTexture, uv);
    colour = vec4(sampleColour.rgb * sampleColour.a * brightness, 0.0);
}
