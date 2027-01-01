R"glsl(
#ifdef BOUNCE
layout(location=1) in vec2 receiverUv;
layout(location=2) in vec3 receiverTint;
layout(set=0,binding=0) uniform sampler2D receiverTexture;
#ifdef USE_QUERY
layout(set=2,binding=2,std430) readonly buffer StaticHits { uvec4 records[]; } fixedWorld;
layout(set=2,binding=3,std430) readonly buffer MovingHits { uvec4 records[]; } movingWorld;
#endif

vec3 probe(vec3 w){
    return light.sky.rgb*(0.35+0.65*clamp(w.y*0.5+0.5,0.0,1.0));
}
// One world-anchored cosine sample. No screen color, history or depth lookup.
vec3 hemisphere(vec3 n){
    vec3 p=fract(floor(world*0.5)*vec3(.1031,.1030,.0973));
    p+=dot(p,p.yzx+33.33);
    vec2 u=fract((p.xx+p.yz)*p.zy);
    float phi=6.28318530718*u.x;
    vec3 t=normalize(cross(abs(n.y)<.98?vec3(0,1,0):vec3(1,0,0),n));
    return sqrt(max(0.0,1.0-u.y))*n+sqrt(u.y)*(t*cos(phi)+cross(n,t)*sin(phi));
}
#ifdef USE_QUERY
float secondaryVisibility(vec3 start,vec3 normal,vec3 L){
    if(light.tintShadow.w<=0.0)return 1.0;
    rayQueryEXT shadowRay;
    float bias=light.biasRange.x;
    rayQueryInitializeEXT(shadowRay,scene,gl_RayFlagsOpaqueEXT|gl_RayFlagsTerminateOnFirstHitEXT,
                          0xffu,start+normal*bias,bias,L,light.biasRange.y);
    while(rayQueryProceedEXT(shadowRay)){}
    bool obstructed=rayQueryGetIntersectionTypeEXT(shadowRay,true)==gl_RayQueryCommittedIntersectionTriangleEXT;
#ifdef AUDIT
    atomicAdd(light.visibilityQueries,1u);
    if(obstructed){
        atomicAdd(light.obstructions,1u);
        if(light.captureEnabled!=0u)
            auditPrimitive(2u,uint(rayQueryGetIntersectionInstanceCustomIndexEXT(shadowRay,true)),
                           uint(rayQueryGetIntersectionPrimitiveIndexEXT(shadowRay,true)));
    }
#endif
    return obstructed?1.0-light.tintShadow.w:1.0;
}
// Evaluate the same signed local lamps at the actual hit position. A bounded
// shadow ray ends at the lamp; geometry beyond it cannot darken the bounce.
vec3 secondaryLamps(vec3 point,vec3 n,vec3 albedo){
    vec3 sum=vec3(0);
    int count=clamp(int(light.biasRange.w),0,4);
    float bias=light.biasRange.x;
    for(int i=0;i<count;++i){
        vec3 delta=light.posRadius[i].xyz-point;
        float radius=light.posRadius[i].w,d2=dot(delta,delta);
        if(d2>=radius*radius || d2<=4.0*bias*bias)continue;
        float distanceToLamp=sqrt(d2);vec3 L=delta/distanceToLamp;
        float cosine=max(0.0,dot(n,L));if(cosine<=0.0)continue;
        float t=d2/(radius*radius),attenuation=(1.0-t)*(1.0-t)/(1.0+4.0*t);
        float visible=1.0;
        if(light.penumbra[i].x>0.0){
            rayQueryEXT shadowRay;
            rayQueryInitializeEXT(shadowRay,scene,gl_RayFlagsOpaqueEXT|gl_RayFlagsTerminateOnFirstHitEXT,
                0xffu,point+n*bias,bias,L,distanceToLamp-bias);
            while(rayQueryProceedEXT(shadowRay)){}
            bool blocked=rayQueryGetIntersectionTypeEXT(shadowRay,true)==gl_RayQueryCommittedIntersectionTriangleEXT;
            if(blocked)visible-=light.penumbra[i].x;
#ifdef AUDIT
            atomicAdd(light.pointRays,1u);
            if(blocked){
                atomicAdd(light.pointHits,1u);
                uint instanceId=uint(rayQueryGetIntersectionInstanceCustomIndexEXT(shadowRay,true));
                if(light.captureEnabled!=0u)
                    auditPrimitive(3u,instanceId,uint(rayQueryGetIntersectionPrimitiveIndexEXT(shadowRay,true)));
                if(instanceId==1u)
                    atomicAdd(light.pointMovingHits,1u);
            }
#endif
        }
        vec3 contribution=albedo*light.rgbPower[i].rgb*(light.rgbPower[i].w*cosine*attenuation*visible);
        sum+=contribution;
#ifdef AUDIT
        if(max(contribution.r,max(contribution.g,contribution.b))>0.001)atomicAdd(light.pointPartial,1u);
#endif
    }
    return sum;
}
vec3 traceSecondary(vec3 from,vec3 dir,bool glossy){
    rayQueryEXT hitRay;
    rayQueryInitializeEXT(hitRay,scene,gl_RayFlagsOpaqueEXT,0xffu,from,
                          light.biasRange.x,dir,light.bounce.w);
    while(rayQueryProceedEXT(hitRay)){}
    bool hit=rayQueryGetIntersectionTypeEXT(hitRay,true)==gl_RayQueryCommittedIntersectionTriangleEXT;
#ifdef AUDIT
    if(glossy){
        atomicAdd(light.reflectionQueries,1u);
        if(hit)atomicAdd(light.reflectionHits,1u);
    }else{
        atomicAdd(light.indirectQueries,1u);
        if(hit)atomicAdd(light.indirectHits,1u);
    }
#endif
    if(!hit)return glossy?probe(dir):vec3(0);
    uint id=uint(rayQueryGetIntersectionPrimitiveIndexEXT(hitRay,true));
    uint instanceId=uint(rayQueryGetIntersectionInstanceCustomIndexEXT(hitRay,true));
#ifdef AUDIT
    if(light.captureEnabled!=0u)auditPrimitive(glossy?0u:1u,instanceId,id);
#endif
    bool moving=instanceId==1u;
    uvec4 record;
    if(moving){
        if(light.sky.a==0.0 || id>=uint(movingWorld.records.length()))return vec3(0);
        record=movingWorld.records[id];
    }else{
        if(id>=uint(fixedWorld.records.length()))return vec3(0);
        record=fixedWorld.records[id];
    }
    if(record.x==0u)return vec3(0);
    vec2 w=rayQueryGetIntersectionBarycentricsEXT(hitRay,true);
    vec3 albedo=unpackUnorm4x8(record.y).rgb*(1.0-w.x-w.y)+
                unpackUnorm4x8(record.z).rgb*w.x+unpackUnorm4x8(record.w).rgb*w.y;
    vec3 n=normalize(unpackUnorm4x8(record.x).rgb*2.0-1.0);
    if(dot(n,dir)>0.0)n=-n;
    vec3 L=normalize(light.vectorStrength.xyz);
    float cosine=max(0.0,dot(n,L));
    float distanceToHit=rayQueryGetIntersectionTEXT(hitRay,true);
    vec3 point=from+dir*distanceToHit;
    vec3 outgoing=vec3(0);
    if(cosine>0.0){
        float visible=secondaryVisibility(point,n,L);
        outgoing=albedo*light.tintShadow.rgb*(cosine*visible*light.vectorStrength.w);
    }
    outgoing+=secondaryLamps(point,n,albedo);
#ifdef AUDIT
    if(max(outgoing.r,max(outgoing.g,outgoing.b))>0.001){
        if(glossy)atomicAdd(light.litReflections,1u);else atomicAdd(light.litIndirect,1u);
    }
#endif
    if(glossy)return outgoing+albedo*probe(n)*0.18;
    // Cosine-weighted diffuse estimator. Range taper limits the contribution
    // of distant walls; an empty hemisphere contributes no fake GI.
    return outgoing*(1.0-smoothstep(.7,1.0,distanceToHit/light.bounce.w));
}
#endif

#ifndef USE_QUERY
// Conservative raster fallback: direct specular highlight from the actual
// moving lamp, with the same bounded dynamic hull visibility as direct light.
// This is not a reflected scene or an emulated ray-query hit.
vec3 fallbackLamps(vec3 from,vec3 normal,vec3 reflected,float rough){
    vec3 sum=vec3(0);
    int count=clamp(int(light.biasRange.w),0,4);
    float bias=light.biasRange.x;
    for(int i=0;i<count;++i){
        vec3 delta=light.posRadius[i].xyz-from;
        float radius=light.posRadius[i].w,d2=dot(delta,delta);
        if(d2>=radius*radius || d2<=4.0*bias*bias)continue;
        float distanceToLamp=sqrt(d2);vec3 L=delta/distanceToLamp;
        float cosine=max(0.0,dot(normal,L));if(cosine<=0.0)continue;
        float alignment=max(0.0,dot(reflected,L));
        float highlight=pow(alignment,mix(128.0,4.0,rough*rough))*cosine;
        if(highlight<=1.e-6)continue;
        float t=d2/(radius*radius),attenuation=(1.0-t)*(1.0-t)/(1.0+4.0*t);
        float occlusion=(light.hullCount==0u || light.penumbra[i].x<=0.0)?0.0:
            proxyShadow(from,L,distanceToLamp,max(0.015,light.penumbra[i].y/distanceToLamp));
        vec3 contribution=light.rgbPower[i].rgb*(light.rgbPower[i].w*highlight*attenuation*(1.0-light.penumbra[i].x*occlusion));
        sum+=contribution;
#ifdef AUDIT
        if(max(contribution.r,max(contribution.g,contribution.b))>0.001)atomicAdd(light.pointPartial,1u);
#endif
    }
    return sum;
}
#endif

void bounceMain(){
    vec3 g=cross(dFdx(world),dFdy(world));
    vec3 albedo=clamp(texture(receiverTexture,receiverUv).rgb*receiverTint,0.0,1.0);
    vec3 toEye=light.eye.w>0.5?light.eye.xyz-world:-light.eye.xyz;
    float fogAmount=fogVisibility();
    if(!(dot(g,g)>1.e-18 && dot(toEye,toEye)>1.e-12 && fogAmount>0.0)){
        gain=vec4(0);return;
    }
    vec3 n=normalize(g),v=normalize(toEye);
    if(dot(n,v)<0.0)n=-n;
    float rough=light.bounce.y;
    float reflectivity=light.bounce.x*(1.0-.65*rough)*fogAmount;
    vec3 from=world+n*light.biasRange.x;
    vec3 incoming=vec3(0),indirect=vec3(0);
    vec3 h=hemisphere(n);
    if(reflectivity>0.0){
        vec3 r=mix(reflect(-v,n),h,rough*rough);
        r=dot(r,r)>.00001?normalize(r):n;
#ifdef USE_QUERY
        incoming=traceSecondary(from,r,true);
#else
        incoming=probe(r)+fallbackLamps(from,n,r,rough);
#endif
    }
    if(light.bounce.z>0.0){
#ifdef USE_QUERY
        indirect=traceSecondary(from,h,false);
#else
        indirect=probe(n)*0.2; // unoccluded environment fill, not a traced bounce
#endif
    }
    // ONE / ONE_MINUS_SRC_ALPHA preserves the installed material and adds
    // radiance even to dark receivers. The attachment's alpha is unchanged.
    gain=vec4(reflectivity*incoming+
              (1.0-reflectivity)*albedo*indirect*(light.bounce.z*fogAmount),reflectivity);
}
#endif
)glsl"
