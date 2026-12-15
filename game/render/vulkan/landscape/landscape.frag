#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "sun.glsl"
#include "indirect.glsl"
layout(set=0,binding=0) uniform sampler2D baseMap;
layout(set=0,binding=1) uniform sampler2D normalMap;
layout(set=1,binding=0) uniform sampler2D sceneImage;
layout(set=1,binding=1) uniform sampler2D sceneAux; // opaque: camera depth; flow: planar reflection
layout(set=2,binding=0) uniform sampler2D mineral;
layout(set=2,binding=1) uniform sampler2D mineralNormal;
layout(set=3,binding=0) uniform sampler2D probeAtlas;
layout(location=0) in vec3 world;
layout(location=1) in vec3 N;
layout(location=2) in vec2 st;
layout(location=3) in vec4 color;
layout(location=4) in vec2 visibility;
layout(location=0) out vec4 result;
layout(location=5) in vec3 indirect;

float sat(float x){return clamp(x,0.,1.);}
#include "shadows.glsl"
float hash(vec2 q){
    vec3 p=fract(q.xyx*.1031);
    p+=dot(p,p.yzx+33.33);
    return fract((p.x+p.y)*p.z);
}
float noise(vec2 p){
    vec2 i=floor(p),w=fract(p); w=w*w*(3.-2.*w);
    return mix(mix(hash(i),hash(i+vec2(1,0)),w.x),mix(hash(i+vec2(0,1)),hash(i+1.),w.x),w.y);
}
// Derive the local tangent frame from the projected surface. Degenerate UV
// triangles and untextured props retain their geometric normal.
vec3 mappedNormal(vec3 n,vec3 m){
    vec3 a=dFdx(world), b=dFdy(world);
    vec2 x=dFdx(st),y=dFdy(st);
    vec3 ta=cross(b,n),tb=cross(n,a);
    vec3 t=ta*x.x+tb*y.x, v=ta*x.y+tb*y.y;
    float inv=inversesqrt(max(1e-15,max(dot(t,t),dot(v,v))));
    return normalize(n*max(.37,m.z)+.62*inv*(m.x*t+m.y*v));
}
#include "daylight.glsl"
#include "creek.glsl"

void main(){
    if(f.flags.y==7.){
        result=texelFetch(sceneImage,ivec2(gl_FragCoord.xy),0);
        return;
    }
    if(f.flags.y==9.){
        bool leaf=f.material.x==4.;
        if(leaf && texture(baseMap,st).a<.39)discard;
        float d=gl_FragCoord.z*255.;
        result=vec4(floor(d)/255.,fract(d),leaf?.54:1.,1.);
        return;
    }
    if(f.flags.y==6.){
        if(f.material.x==4. && texture(baseMap,st).a<.39)discard;
        float d=clamp(length(world-f.eyeTime.xyz)/128.,0.,1.)*255.;
        // BA stores projected depth for actors on the main target. A
        // fourth-root curve preserves precision near the far plane.
        float z=sqrt(sqrt(max(0.,1.-gl_FragCoord.z)))*255.;
        result=vec4(floor(d)/255.,fract(d),floor(z)/255.,fract(z));
        return;
    }
    if(f.flags.y>3.5){
        result=vec4(skyRadiance(normalize(world)),65504.);
        return;
    }
    int kind=int(f.material.x);
    if(f.flags.y>1.5){
        vec4 texel=texture(baseMap,st);
        if(kind==4 && texel.a<.39)discard;
        // Low-frequency albedo only. The fine scan relief has no reliable
        // footprint at probe spacing; use the geometric reflector normal.
        vec3 rho=pow(texel.rgb,vec3(2.2))*color.rgb*f.material.z;
        if(kind==4)rho=foliage(rho,f.material.w)*.64;
        if(kind==1)rho=mix(vec3(dot(rho,vec3(.24,.67,.09))),rho,.28)*.8+.022;
        if(kind==3)rho*=.6;
        if(world.z<0.)rho*=lightThroughWater(world,f.eyeTime.w);
        float d=gl_FragCoord.z*255.;
        result=vec4(floor(d)/255.,fract(d),packReflector(rho,normalize(N+vec3(0.,0.,1.e-6))));
        return;
    }
    if(f.flags.y>.5 && world.z<.015)discard;
    float t=f.eyeTime.w;
    vec3 origin=f.eyeTime.xyz;
    if(f.flags.y>.5)origin.z=-origin.z;
    vec3 toEye=origin-world;
    float dist=length(toEye);
    vec3 eye=toEye/max(.0001,dist);
    vec3 n=normalize(N+vec3(0.,0.,1e-6));
    if(dot(n,eye)<0.)n=-n;

    // The HDR opaque target keeps the eye distance in alpha. Resolve
    // transparent fragments against that surface before evaluating flow.
    if(kind>=6 && f.flags.y==0.){
        float solid=texelFetch(sceneImage,ivec2(gl_FragCoord.xy),0).a;
        if(dist>solid+max(.001,.00048*solid))discard;
    }
    vec3 sprayColor;
    float spray=suspendedSpray(eye,dist,t,sprayColor);
    if(kind==6){
        result=vec4(mix(creekSurface(n,eye,t),sprayColor,spray),1.);
        return;
    }
    if(kind>6){
        if(world.z<-.003)discard;
        vec4 flow=cascade(kind,t,n,eye);
        result=vec4(mix(flow.rgb,sprayColor,spray),flow.a);
        return;
    }
    vec3 geometric=n;
    vec4 sampleColor=texture(baseMap,st,kind==1?-.49:0.);
    if(kind==4 && sampleColor.a<.39)discard;
    vec3 albedo=pow(sampleColor.rgb,vec3(2.2))*color.rgb*f.material.z;
    vec4 surface=texture(normalMap,st,kind==1?-.49:0.);
    vec3 mapped=surface.xyz*2.-1.;
    if(kind==3 && f.material.w>.5){
        vec2 dx=vec2(1./float(textureSize(normalMap,0).x),0.);
        vec2 gradient=vec2(texture(normalMap,st-dx).r-texture(normalMap,st+dx).r,
                           texture(normalMap,st-dx.yx).r-texture(normalMap,st+dx.yx).r);
        mapped=normalize(vec3(gradient*14.,1.));
    }
    n=mappedNormal(n,mapped);
    float rough=mix(f.material.y,surface.a,.61);
    if(kind==1){
        granite(albedo,rough,n);
    }else if(kind==2 && f.material.w<.5){
        albedo*=vec3(.84,.92,.81);
    }else if(kind==3){
        // World-space projections avoid stretching around the trunk sides.
        vec2 sideUV=world.yz*vec2(.73,.40);
        float side=smoothstep(.42,.92,abs(geometric.x));
        vec3 sideColor=texture(baseMap,sideUV).rgb;
        albedo=mix(albedo,pow(sideColor,vec3(2.2)),side);
        float relief=f.material.w>.5?mix(surface.r,texture(normalMap,sideUV).r,side):.5;
        albedo=mix(albedo,vec3(dot(albedo,vec3(.23,.69,.08))),.46);
        albedo*=vec3(.83,.782,.736)*(.28+1.36*smoothstep(.47,.79,relief));
        rough=.83;
        if(f.options.x>.5)microRelief(world*1.71,n,albedo,0.);
    }else if(kind==4){
        albedo=foliage(albedo,f.material.w);
        rough=max(rough,.69);
    }
    float localAO=contactVisibility(geometric,dist);
    vec3 c=brdf(albedo,n,eye,rough,kind==4?.54:0.,localAO);
    if(kind==5){
        float chlorophyll=smoothstep(.05,.35,albedo.r-albedo.g);
        c*=mix(.72,.39,chlorophyll);
    }
    float range=max(0.,dist-18.);
    float air=1.-exp(-.0082*range);
    c=mix(c,horizon,air);
    result=vec4(mix(c,sprayColor,spray),dist);
}
