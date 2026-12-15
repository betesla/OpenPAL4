// Integrate extinction and in-scattering along the camera segment. The
// shadow map keeps sun shafts behind the actual blockers, even in reflections
// sampled by the pool (the view segment itself ends at the water plane).
vec3 inScattering(vec3 eye,vec3 ray,float distanceToWorld,vec3 base){
    const int steps=36;
    float limit=min(32.,distanceToWorld);
    if(ray.z<-.0001 && eye.z>0.)limit=min(limit,-eye.z/ray.z);
    float ds=limit/float(steps);
    vec3 dp=ray*ds;
    vec3 dsun=lightSpace(eye+dp)-lightSpace(eye);
    vec3 shadowStart=lightSpace(eye);
    float covered=0.,radiant=0.;
    for(int i=0;i<steps;i++){
        float t=float(i)+.5;
        vec3 uvw=shadowStart+dsun*t;
        vec3 p=eye+dp*t;
        vec2 valley=(p.xy-vec2(-.85,-4.6))*vec2(.157,.123);
        float mist=exp2(-dot(valley,valley)-.49*max(0.,p.z-2.3));
        float density=ds*(.00022+.0096*mist);
        float lit=0.;
        if(all(greaterThan(uvw,vec3(.002)))&&all(lessThan(uvw,vec3(.998)))){
            float depth=solarDepth(textureLod(solarMap,uvw.xy,0.).rg);
            lit=smoothstep(-.002,.002,depth-uvw.z);
        }
        radiant+=density*lit*exp(-covered);
        covered+=density;
    }
    float mu=dot(sunDirection(),ray);
    float g=.54;
    float phase=(1.-g*g)*pow(1.+g*g-2.*g*mu,-1.5);
    float extinction=exp(-covered);
    return base*extinction+vec3(.065,.119,.153)*(1.-extinction)
           +sunlightRGB()*(.102*min(phase,1.34)*radiant);
}
