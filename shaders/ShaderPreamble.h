// This file is prepended onto every GLSL shader to enable sharing of data between C++ and OpenGL
#pragma once

#define MAX_CAR_CONTRIB_LIGHTS 10
#define MAX_TRACK_CONTRIB_LIGHTS 20
#define MAX_SPOTLIGHTS 16
#define CSM_NUM_CASCADES 3

#ifndef __cplusplus
uniform bool fogEnabled;
uniform vec3 fogColour;
uniform float fogTable[64];

vec3 ApplyTrackFog(vec3 inputColour, float depth) {
    if (!fogEnabled) return inputColour;
    // The original Glide table has four reciprocal-depth intervals per power
    // of two. Interpolate its byte entries in that coordinate, not linearly in W.
    float w=max(depth,1.0);
    float exponent=floor(log2(w));
    float coordinate=clamp(exponent*4.0 + 8.0 - 8.0*exp2(exponent)/w,0.0,63.0);
    int index=int(floor(coordinate));
    float amount=mix(fogTable[index],fogTable[min(index+1,63)],fract(coordinate));
    return mix(inputColour,fogColour,amount);
}
#endif
