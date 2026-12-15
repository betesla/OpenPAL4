#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "sun.glsl"
layout(set=0,binding=0) uniform sampler2D solarMap;
layout(location=0) in vec3 world;
layout(set=1,binding=0) uniform sampler2D sceneImage;
layout(set=1,binding=1) uniform sampler2D cameraDepth;
layout(location=2) in vec2 st;
layout(location=0) out vec4 result;
#include "resolve.glsl"
#include "aerial.glsl"

void main(){
    // Write opaque depth into the game's actual depth attachment, so that
    // existing world actors are occluded even at a different shading resolution.
    ivec2 pixel=ivec2(st*vec2(textureSize(cameraDepth,0)));
    vec4 depthSample=texelFetch(cameraDepth,pixel,0);
    vec2 packed=depthSample.ba;
    float z=dot(packed,vec2(1.,1./255.));
    gl_FragDepth=clamp(1.-z*z*z*z,0.,1.);
    float dist=128.*dot(depthSample.rg,vec2(1.,1./255.));
    vec3 c=filmic(inScattering(f.eyeTime.xyz,normalize(world),dist,resolveLinear(st)));
    result=vec4(f.material.x>.5?springGrade(c):c,1.);
}
