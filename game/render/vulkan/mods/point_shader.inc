R"glsl(
#ifdef POINTS
layout(location=1) in vec2 receiverUv;
layout(location=2) in vec3 receiverTint;
layout(set=0,binding=0) uniform sampler2D receiverTexture;
float visibilityAt(int index,vec3 from,vec3 L,vec3 n){
#ifdef USE_QUERY
    vec3 cfg=light.penumbra[index].xyz;
    if(cfg.x<=0.0)return 1.0;
    // A stable stratified disk perpendicular to the line to the emitter.
    // No time jitter and no screen/depth proxy. Rays end AT the emitter.
    vec3 x=normalize(cross(abs(L.y)<.98?vec3(0,1,0):vec3(1,0,0),L));
    vec3 y=cross(L,x);
    float blocked=0.0;
    int count=clamp(int(cfg.z),1,4);
    float bias=light.biasRange.x;
    for(int sampleId=0;sampleId<count;++sampleId){
        float a=6.28318530718*(float(sampleId)+0.125)/float(count);
        vec3 point=light.posRadius[index].xyz;
        if(count>1)point+=(cos(a)*x+sin(a)*y)*(cfg.y*.70710678);
        vec3 delta=point-from;
        float distanceToLight=length(delta);
        if(distanceToLight<=2.0*bias || dot(delta,n)<=0.0)continue;
        rayQueryEXT q;
        rayQueryInitializeEXT(q,scene,gl_RayFlagsOpaqueEXT|gl_RayFlagsTerminateOnFirstHitEXT,
            0xffu,from,bias,delta/distanceToLight,distanceToLight-bias);
        while(rayQueryProceedEXT(q)){}
        bool hit=rayQueryGetIntersectionTypeEXT(q,true)==gl_RayQueryCommittedIntersectionTriangleEXT;
        if(hit)blocked+=1.0;
#ifdef AUDIT
        atomicAdd(light.pointRays,1u);
        if(hit){
            atomicAdd(light.pointHits,1u);
            uint instanceId=uint(rayQueryGetIntersectionInstanceCustomIndexEXT(q,true));
            if(light.captureEnabled!=0u)
                auditPrimitive(0u,instanceId,uint(rayQueryGetIntersectionPrimitiveIndexEXT(q,true)));
            if(instanceId==1u)
                atomicAdd(light.pointMovingHits,1u);
        }
#endif
    }
#ifdef AUDIT
    if(blocked>0.0 && blocked<float(count))atomicAdd(light.pointPartial,1u);
#endif
    return 1.0-cfg.x*(blocked/float(count));
#else
    vec2 cfg=light.penumbra[index].xy;
    if(cfg.x<=0.0 || light.hullCount==0u)return 1.0;
    vec3 delta=light.posRadius[index].xyz-from;
    float d=length(delta);
    if(d<=2.0*light.biasRange.x)return 1.0;
    return 1.0-cfg.x*proxyShadow(from,delta/d,d,max(0.015,cfg.y/d));
#endif
}
void pointMain(){
    vec3 albedo=clamp(texture(receiverTexture,receiverUv).rgb*receiverTint,0.0,1.0);
    vec3 g=cross(dFdx(world),dFdy(world));
    float fogAmount=fogVisibility();
    gain=vec4(0);
    if(!(dot(g,g)>1e-18 && fogAmount>0.0))return;
    vec3 n=normalize(g);
    vec3 toEye=light.eye.w>0.5?light.eye.xyz-world:-light.eye.xyz;
    if(dot(n,toEye)<0.0)n=-n;
    vec3 sum=vec3(0);
    int count=clamp(int(light.biasRange.w),0,4);
    for(int i=0;i<count;++i){
        vec3 delta=light.posRadius[i].xyz-world;
        float r=light.posRadius[i].w,d2=dot(delta,delta);
        if(d2>=r*r || d2<1.e-10)continue;
        vec3 L=delta*inversesqrt(d2);
        float cosine=dot(n,L);
        if(cosine<=0.0)continue;
        // Finite at the center. Exactly zero at the range, with zero slope.
        float t=d2/(r*r),attenuation=(1.0-t)*(1.0-t)/(1.0+4.0*t);
        float visible=visibilityAt(i,world+n*light.biasRange.x,L,n);
        sum+=light.rgbPower[i].rgb*(light.rgbPower[i].w*cosine*attenuation*visible);
#ifdef AUDIT
        countReceiver();
        atomicAdd(light.fragments,1u);
#endif
    }
    gain=vec4(albedo*sum*fogAmount,0.0);
}
#endif
)glsl"
