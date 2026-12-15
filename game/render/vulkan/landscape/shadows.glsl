// Receiver plane depth offset, in normalized light-space depth per texel.
// Clamp near silhouettes, where interpolating the plane becomes ill-conditioned.
vec2 slopeInSun(vec3 normal, float texel){
    vec3 n=normal*solarFrame();
    float z=max(abs(n.z),.29)*(n.z<0.?-1.:1.);
    return n.xy/z*(texel/lightDepth);
}

float shadowQuad(sampler2D map,vec2 uv,float test,vec2 resolution){
    // Compare first and then interpolate the four visibilities. Bilinear
    // filtering the packed depths first would leak light at disjoint layers.
    vec4 depth=textureGather(map,uv,0)+textureGather(map,uv,1)*(1./255.);
    vec4 v=smoothstep(vec4(test-.000098),vec4(test+.000098),depth);
    vec2 a=fract(uv*resolution-.5);
    return mix(mix(v.w,v.z,a.x),mix(v.x,v.y,a.x),a.y);
}
float solarVisibility(sampler2D map,vec3 point,float fallback){
    vec3 q=lightSpace(point);
    float edge=min(.5-abs(q.x-.5),.5-abs(q.y-.5));
    if(edge<=.006||q.z<.002||q.z>.998)return fallback;
    vec2 resolution=vec2(textureSize(map,0));
    float metre=lightWidth/resolution.x;
    vec3 normal=normalize(N+vec3(0.,0.,1.e-6));
    vec2 gradient=slopeInSun(normal,metre);
    float bias=.000105+.000105*(1.-abs(dot(normal,sunDirection())));
    // Spray, water and distant reflections already integrate many overlapping
    // layers. A small bilinear tent is sufficient for their light coverage.
    if(f.material.x>=6.||f.flags.y==1.){
        vec2 inv=1./resolution;
        float lit=0.;
        for(int i=0;i<4;++i){
            vec2 offset=vec2((i&1)*2-1,(i&2)-1)*1.43;
            lit+=shadowQuad(map,q.xy+offset*inv,q.z+dot(offset,gradient)-bias,resolution);
        }
        return mix(fallback,lit*.25,smoothstep(.006,.024,edge));
    }
    // Blocker search in fixed world-space directions. A nearby fern casts a
    // tight contact shadow, a crown several metres up casts a wider penumbra.
    float sum=0.,weight=0.;
    vec2 v=vec2(.6,.8);
    for(int i=0;i<8;++i){
        vec2 delta=v*(.65+.87*float(i));
        v=mat2(-.73736888,.67549029,-.67549029,-.73736888)*v;
        vec2 d=texelFetch(map,ivec2(resolution*q.xy+delta),0).rg;
        float gap=(q.z+dot(gradient,delta)-solarDepth(d))*lightDepth;
        float m=smoothstep(.045,.21,gap);
        sum+=m*min(gap,12.);
        weight+=m;
    }
    if(weight<.001)return mix(fallback,shadowQuad(map,q.xy,q.z-bias,resolution),smoothstep(.006,.024,edge));
    float separation=sum/max(1.,weight);
    float penumbra=clamp(.79+.0087*separation/metre,.79,9.);
    float total=0.;
    vec2 axis=vec2(.96,.28);
    const int taps=10;
    for(int i=0;i<taps;++i){
        vec2 delta=axis*sqrt((float(i)+.5)/float(taps))*penumbra;
        float ref=q.z+dot(delta,gradient)-bias;
        total+=shadowQuad(map,q.xy+delta/resolution,ref,resolution);
        axis=mat2(-.73736888,.67549029,-.67549029,-.73736888)*axis;
    }
    return mix(fallback,total/float(taps),smoothstep(.006,.024,edge));
}
