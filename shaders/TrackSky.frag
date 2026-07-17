in vec3 viewRay;
out vec4 colour;
uniform sampler2D panorama;
uniform uint panoramaOnly;
uniform vec2 horizonShape; // Radius, rotation in radians.
uniform vec3 gradientShape; // Base height, relative middle, relative top.
uniform vec2 imageLimits;
uniform vec3 skyFlags; // Black horizon, has panorama, camera-facing strip.
uniform vec3 stripForward;
uniform vec3 stripShape; // Centre texture coordinate, circumference, camera height.
uniform vec3 skyTop, skyBottom, oppositeSkyBottom, earthTop, earthBottom;
uniform vec3 cameraForward;

void main() {
    const float tau = 6.28318530718;
    // Track geometry reflects original X into OpenNFS world coordinates.
    vec3 direction = normalize(vec3(-viewRay.x, viewRay.y, viewRay.z));
    float angle = atan(direction.x, direction.z) + horizonShape.y;
    float height = direction.y / max(length(direction.xz), 0.00001) * horizonShape.x;
    float panoramaU = angle/tau;
    if (skyFlags.z > 0.5) {
        float depth = max(dot(direction,stripForward),0.00001);
        vec3 right = vec3(stripForward.z,0.0,-stripForward.x);
        panoramaU = stripShape.x + dot(direction,right)/(depth*stripShape.y);
        height = direction.y/depth*horizonShape.x + stripShape.z;
    }
    float relativeHeight = height - gradientShape.x;
    float fogDepth = dot(normalize(viewRay),cameraForward)*horizonShape.x/max(length(direction.xz),0.00001);
    if (skyFlags.z > 0.5)
        fogDepth = dot(normalize(viewRay),cameraForward)*horizonShape.x/max(dot(direction,stripForward),0.00001);
    vec3 horizonColour = mix(oppositeSkyBottom, skyBottom, 0.5 + 0.5 * cos(angle));
    vec3 background;
    if (relativeHeight >= gradientShape.y) {
        float amount = clamp((relativeHeight-gradientShape.y) / max(gradientShape.z-gradientShape.y,0.001),0.0,1.0);
        background = mix(horizonColour,skyTop,amount);
    } else {
        background = mix(earthBottom,earthTop,clamp(relativeHeight/max(gradientShape.y,0.001),0.0,1.0));
        background = ApplyTrackFog(background,fogDepth);
    }
    if (skyFlags.x > 0.5) background = vec3(0.0);
    vec4 horizon=vec4(0.0);
    if (skyFlags.y > 0.5 && height >= imageLimits.x && height <= imageLimits.y) {
        vec2 uv = vec2(panoramaU, (imageLimits.y-height)/(imageLimits.y-imageLimits.x));
        horizon = texture(panorama,uv);
        horizon.rgb = ApplyTrackFog(horizon.rgb,fogDepth);
        background = mix(background,horizon.rgb,horizon.a);
    }
    colour = panoramaOnly!=0u ? horizon : vec4(background,1.0);
}
