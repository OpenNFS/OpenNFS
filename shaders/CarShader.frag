// Interpolated values from the vertex shaders
in vec2 envUV;
in vec2 UV;

// Diffuse and Specular
in vec3 surfaceNormal;
in vec3 toLightVector[MAX_CAR_CONTRIB_LIGHTS];
in vec3 toCameraVector;

// CSM inputs
in vec3 fragPosWorldSpace;
in float clipSpaceZ;

flat in uint texIndex;
flat in uint polyFlag;

// Ouput data
out vec4 color;

// Values that stay constant for the whole mesh.
uniform sampler2DArray textureArray;
uniform sampler2D envMapTextureSampler;
uniform sampler2D carTextureSampler;
uniform sampler2DArrayShadow shadowMapArray;

uniform vec4 lightColour[MAX_CAR_CONTRIB_LIGHTS];
uniform vec3 attenuation[MAX_CAR_CONTRIB_LIGHTS];

uniform vec4 carColour;
uniform vec4 carSecondaryColour;
uniform vec4 carInteriorColour;
uniform vec4 carDriverColour;
uniform vec4 paintAlphaCodes;
uniform float shineDamper;
uniform float reflectivity;
uniform float envReflectivity;

uniform bool showroom;
uniform bool multiTextured;
uniform bool polyFlagged;

// CSM uniforms
uniform mat4 lightSpaceMatrices[CSM_NUM_CASCADES];
uniform float cascadePlaneDistances[CSM_NUM_CASCADES];

// Select cascade based on view-space depth
int SelectCascade(float depth) {
    for (int i = 0; i < CSM_NUM_CASCADES; ++i) {
        if (depth < cascadePlaneDistances[i]) {
            return i;
        }
    }
    return CSM_NUM_CASCADES - 1;
}

// Calculate shadow with PCF for a specific cascade
float ShadowCalculationCSM(int cascadeIndex, vec3 worldPos) {
    // Transform to light space for selected cascade
    vec4 lightSpacePos = lightSpaceMatrices[cascadeIndex] * vec4(worldPos, 1.0);

    // Perspective divide
    vec3 projCoords = lightSpacePos.xyz / lightSpacePos.w;

    // Transform to [0,1] range
    projCoords = projCoords * 0.5 + 0.5;

    // Check if outside shadow map
    if (any(lessThan(projCoords, vec3(0.0))) || any(greaterThan(projCoords, vec3(1.0)))) {
        return 0.0;
    }

    // Dynamic bias based on cascade (larger cascades need larger bias)
    float bias = 0.0005 * float(cascadeIndex + 1);
    float currentDepth = projCoords.z - bias;

    // 3x3 PCF with hardware shadow comparison
    float shadow = 0.0;
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMapArray, 0).xy);

    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            vec2 offset = vec2(x, y) * texelSize;
            shadow += texture(shadowMapArray, vec4(projCoords.xy + offset, float(cascadeIndex), currentDepth));
        }
    }
    shadow /= 9.0;

    return 1.0 - shadow;  // Return shadow amount (0 = no shadow, 1 = full shadow)
}

// Calculate shadow with cascade blending for smooth transitions
float ShadowCalculationWithBlending(vec3 worldPos, float viewDepth) {
    if (viewDepth >= cascadePlaneDistances[CSM_NUM_CASCADES - 1]) return 0.0;
    int cascadeIndex = SelectCascade(viewDepth);
    float shadow = ShadowCalculationCSM(cascadeIndex, worldPos);

    // Blend between cascades at boundaries
    if (cascadeIndex < CSM_NUM_CASCADES - 1) {
        float blendStart = cascadePlaneDistances[cascadeIndex] - 5.0;  // Start blending 5 units before boundary

        if (viewDepth > blendStart) {
            float blendFactor = (viewDepth - blendStart) / 5.0;
            blendFactor = smoothstep(0.0, 1.0, blendFactor);

            float nextShadow = ShadowCalculationCSM(cascadeIndex + 1, worldPos);
            shadow = mix(shadow, nextShadow, blendFactor);
        }
    }

    float fade = 1.0 - smoothstep(cascadePlaneDistances[CSM_NUM_CASCADES - 1] * .85, cascadePlaneDistances[CSM_NUM_CASCADES - 1], viewDepth);
    return shadow * fade;
}

void main(){
    vec4 carTexColor = multiTextured ? texture(textureArray, vec3(UV, texIndex)).rgba : texture(carTextureSampler, UV ).rgba;
    if (paintAlphaCodes.x >= 0.0) {
        // Imported palette selectors are material IDs, not opacity. Resolve
        // the nearest ID after filtering, retaining opaque and cut-out texels.
        float code = carTexColor.a * 255.0;
        float closest = min(code, 255.0 - code);
        int slot = -1;
        for (int i = 0; i < 4; ++i) {
            float distance = abs(code - paintAlphaCodes[i]);
            if (distance < closest) { closest = distance; slot = i; }
        }
        if (slot >= 0) {
            vec4 palette[4] = vec4[4](carColour, carSecondaryColour, carInteriorColour, carDriverColour);
            carTexColor.rgb *= palette[slot].rgb;
        } else if (code < 127.5) discard;
        carTexColor.a = 1.0;
    } else if (carTexColor.a < 0.35) {
        if (showroom) discard;
        color = vec4(0.0, 0.0, 0.0, 0.0);
        return;
    } else if ((carTexColor.a < 0.8 && carTexColor.a > 0.75)) {
        carTexColor = carTexColor * carSecondaryColour;
        if (carColour.a > 0.0f) {
            carTexColor.r = carTexColor.r / carSecondaryColour.a;
            carTexColor.g = carTexColor.g / carSecondaryColour.a;
            carTexColor.b = carTexColor.b / carSecondaryColour.a;
        }
    } else if (carTexColor.a < 0.75){
        carTexColor = carTexColor * carColour;
        if (carColour.a > 0.0f) {
            carTexColor.r = carTexColor.r / carColour.a;
            carTexColor.g = carTexColor.g / carColour.a;
            carTexColor.b = carTexColor.b / carColour.a;
        }
    }
    vec4 envTexColor = texture( envMapTextureSampler, envUV ).rgba;

    vec3 unitNormal = normalize(surfaceNormal);
    vec3 unitVectorToCamera = normalize(toCameraVector);

    vec3 totalDiffuse = vec3(0.0f);
    vec3 totalSpecular = vec3(0.0f);

    float shadow = showroom ? 0.0 : ShadowCalculationWithBlending(fragPosWorldSpace, clipSpaceZ);
    for(int i = 0; i < MAX_CAR_CONTRIB_LIGHTS; ++i){
        if (length(lightColour[i].rgb) < .001) continue;
        float distance = length(toLightVector[i]);
        float attenFactor = i == 0 && !showroom ? 1.0 : max(.001, attenuation[i].x + attenuation[i].y * distance + attenuation[i].z * distance * distance);
        float visibility = i == 0 ? 1.0 - shadow : 1.0;
        vec3 unitLightVector = normalize(toLightVector[i]);
        // Diffuse
        float nDot1 = dot(unitNormal, unitLightVector);
        float brightness = max(nDot1, 0.0);
        vec3 lightDirection = -unitLightVector;
        vec3 reflectedLightDirection = reflect(lightDirection, unitNormal);
        // Specular
        float specularFactor = dot(reflectedLightDirection, unitVectorToCamera);
        specularFactor = max(specularFactor, 0.0);
        float dampedFactor = pow(specularFactor, showroom ? 32.0 : shineDamper);
        totalDiffuse += (visibility * brightness * lightColour[i].xyz)/attenFactor;
        totalSpecular += (visibility * dampedFactor * (showroom ? max(reflectivity, 0.65) : reflectivity) * lightColour[i].xyz)/attenFactor;
    }


    if (showroom) {
        // A white studio key and fill lights reveal the original paint and mesh.
        // No CSM texture exists in the front end; keep this separate from race lighting.
        vec3 studioDiffuse = min(vec3(0.32) + totalDiffuse * 0.8, vec3(1.4));
        vec3 studioSpecular = totalSpecular * 0.9;
        vec3 lit = studioDiffuse * carTexColor.rgb + studioSpecular + envReflectivity * envTexColor.rgb * 0.35;
        color = vec4(lit / (vec3(1.0) + lit * 0.35), 1.0);
        return;
    }

    float fill = length(lightColour[0].rgb) > .001 ? .32 : .18;
    vec3 lighting = (vec3(fill) + totalDiffuse) * carTexColor.rgb + totalSpecular
                  + envReflectivity * envTexColor.rgb * .2;
    color = vec4(lighting, 1.0);
    color.rgb = ApplyTrackFog(color.rgb,clipSpaceZ);
}
