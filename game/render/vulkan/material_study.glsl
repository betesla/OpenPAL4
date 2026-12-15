layout(set=2,binding=0) uniform sampler2D surface_map;

// PC material experiment only. The original scene already has baked light.
// Reserve part of that irradiance for a controllable directional key rather
// than adding a second full exposure. Non-metals only, dielectric F0 = .04.
vec3 relight(vec3 legacy,vec3 diffuse){
    vec2 slope=vec2(state.fog_start,state.fog_end);
    vec2 pixel=vec2(state.fog_density,state.fog_factor);
    vec3 L=normalize(vec3(state.fog_r,state.fog_g,state.fog_b));
    // RenderDevice projects both axes with a minus sign. Position in the
    // camera basis avoids needing object-space normals in legacy BSP batches.
    vec3 P=vec3((1.-gl_FragCoord.xy*pixel)*slope,1.)/gl_FragCoord.w;
    vec3 a=dFdx(P), b=dFdy(P);
    vec2 x=dFdx(uv), y=dFdy(uv);
    vec3 raw=texture(surface_map,uv).rgb;
    vec3 V=normalize(-P);
    vec3 N=cross(a,b);
    if(dot(N,N)<1.e-16)return legacy;
    N=normalize(N);
    if(dot(N,V)<0.)N=-N;
    float det=x.x*y.y-x.y*y.x;
    float roughness=.72;
    if(state.fog_mode==-2 && abs(det)>1.e-13){
        // +V is down. Respect UV mirroring, account for non-square atlases.
        vec3 T=normalize((a*y.y-b*x.y)*sign(det));
        vec3 B=normalize(cross(N,T));
        if(dot(B,(b*x.x-a*y.x)*sign(det))<0.)B=-B;
        vec2 xy=(raw.rg*255.-128.)/127.;
        N=normalize(N*sqrt(max(.12,1.-dot(xy,xy)))+xy.x*T+xy.y*B);
        roughness=clamp(raw.b,.38,.96);
    }
    vec3 H=normalize(L+V);
    float nl=max(dot(N,L),0.), nv=max(dot(N,V),.03);
    float nh=max(dot(N,H),0.), vh=max(dot(V,H),0.);
    float alpha=roughness*roughness, alpha2=alpha*alpha;
    float d=nh*nh*(alpha2-1.)+1.;
    float D=alpha2/(3.14159265*d*d);
    float Vis=.5/max(1.e-5,nl*sqrt(nv*nv*(1.-alpha2)+alpha2)
                       +nv*sqrt(nl*nl*(1.-alpha2)+alpha2));
    float F=.04+.96*pow(clamp(1.-vh,0.,1.),5.);
    vec3 base=pow(max(diffuse,vec3(0.)),vec3(2.2));
    vec3 indirect=pow(max(legacy,vec3(0.)),vec3(2.2));
    // The original vertex colours and lightmaps modulate direct light too.
    // Estimate the key's visibility from the old irradiance, not albedo.
    float occ=clamp(dot(indirect,vec3(.24,.67,.09))/
                    (.012+dot(base,vec3(.24,.67,.09))),.025,1.);
    vec3 key=(indirect*(1.-F)+vec3(3.14159265*D*Vis*F*occ))*nl;
    vec3 result=.57*indirect+.88*key;
    return pow(max(result,vec3(0.)),vec3(1./2.2));
}
