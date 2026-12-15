// All water optics and alpha blending take place in linear HDR before grading.
// Flow binds the solar map in the mineral slot; the reflection already
// contains the same daylight depth in its scene slot.
float flowLight(){
    if(f.flags.y==1.)return solarVisibility(sceneImage,world,1.);
    return solarVisibility(mineral,world,1.);
}
vec3 creekSurface(vec3 n,vec3 eye,float t) {
    vec3 p=texture(baseMap,st*vec2(.65,.48)+vec2(.013,.117)*t).rgb;
    vec3 q=texture(baseMap,st*vec2(1.44,1.27)+vec2(-.035,.24)*t).rgb;
    vec2 wave=vec2(q.b-.5,p.g-.5)+.41*vec2(p.b-.5,q.g-.5);
    vec3 normal=normalize(n+vec3(wave*vec2(.36,.58),0.));
    float fresnel=.023+.977*pow(1.-sat(dot(eye,normal)),5.);
    vec2 uv=gl_FragCoord.xy*f.flags.zw;
    vec2 bend=wave+normal.xy*.31;
    vec2 mirrorUV=uv+vec2(.026,.128)*bend;
    // Suppress reflected foreground leaking into unrelated banks at the
    // edge of the planar capture. Keep broken streaks below the waterfall.
    vec3 mirror=texture(sceneAux,clamp(mirrorUV,.003,.997)).rgb;
    float sunlit=flowLight();
    float surface=length(f.eyeTime.xyz-world);
    vec4 center=texelFetch(sceneImage,ivec2(gl_FragCoord.xy),0);
    float thickness=max(0.,center.a-surface);
    vec2 refractUV=uv+bend*vec2(.019,.015)*smoothstep(.01,.74,thickness);
    vec4 bent=texture(sceneImage,clamp(refractUV,.001,.999));
    // A stone in front of the ripple cannot be refracted into the pool.
    vec3 bed=mix(center.rgb,bent.rgb,smoothstep(.0,.15,bent.a-surface));
    vec3 extinction=exp(-min(6.,thickness)*vec3(.78,.24,.229));
    vec3 scatter=vec3(.004,.094,.081)*(.71+.21*p.r+.15*q.r)*(.71+.69*sunlit);
    vec3 transmission=mix(scatter,bed,extinction);
    // Break the mirror on the short wave facets, keep the bed in shallow water.
    float reflectivity=sat(.038+.67*fresnel+.23*max(0.,-bend.y));
    float wavelets=texture(baseMap,st*vec2(.865,1.11)+vec2(-.08,.21)*t).b;
    // A glint depends on the reflected view, not a bright pixel in
    // the noise texture. The surrounding sky comes from the planar capture.
    vec3 h=normalize(sunDirection()+eye);
    float facet=sat(dot(h,normal));
    // Unresolved capillary ripples are a second, rougher specular lobe.
    float micro=smoothstep(.44,.785,q.g*p.b+.31*p.g+.17*(wavelets-.44));
    float glint=pow(facet,74.)*.7+pow(facet,355.)*4.7+pow(facet,17.)*micro*1.94;
    vec3 sparkle=sunlightRGB()*sunlit*glint*(.47+.53*wavelets);
    reflectivity+=.19*smoothstep(.47,.75,wavelets);
    // Dense overlapping wave fronts in the impact pool, then longer ripples
    // downstream. Distort by the same waves used for reflection, not screen UV.
    vec2 offset=(world.xy-vec2(-.63,-1.84))*vec2(.71,1.);
    float radius=length(offset);
    float edge=radius-.24*t+.29*(p.r-.5)+.45*(wavelets-.5);
    float ripple=sin(17.*edge+2.4*q.b);
    float crest=smoothstep(.72,.985,ripple)*smoothstep(.43,.68,p.r);
    float tail=1.-smoothstep(2.,6.,radius);
    vec3 colorOut=mix(transmission,mirror,sat(reflectivity));
    float froth=tail*tail*smoothstep(.36,.72,p.r*.51+wavelets*.49)*(.2+.52*crest);
    float contact=1.-smoothstep(.018,.09,thickness);
    froth+=contact*smoothstep(.57,.72,p.b)*.48;
    vec3 white=vec3(.397,.56,.734)+.45*sunlightRGB()*sunlit;
    return mix(colorOut,white,sat(froth))+sparkle+white*.087*crest;
}

vec4 cascade(int kind,float t,vec3 n,vec3 eye){
    float sunlit=flowLight();
    float facing=dot(n,sunDirection());
    vec3 direct=sunlightRGB()*sunlit;
    // v follows ballistic fall time in the source mesh. Different advection
    // rates shear the smaller eddies away from the main flow.
    vec2 uv=st+vec2(0.,t*f.material.w);
    vec3 a=texture(baseMap,uv).rgb;
    vec3 b=texture(baseMap,uv*vec2(2.3,1.43)+vec2(.28,.16*t)).rgb;
    float bubbles=.53*a.b+.28*b.r+.19*a.r;
    if(kind==7){
        vec2 coord=vec2(st.x*.67,uv.y*.64);
        coord.x+=.063*(a.r-.5)+.028*(b.b-.5);
        float crest=texture(baseMap,coord).r;
        float strands=texture(baseMap,coord*vec2(1.82,3.06)+vec2(.41,t*.22)).b;
        float veil=.39*crest+.24*a.r+.13*b.b+.24*strands;
        float air=smoothstep(.27,.675,veil);
        float breakup=smoothstep(.18,.86,a.r*.57+b.b*.43);
        float foot=1.-smoothstep(.4,2.6,world.z);
        float density=smoothstep(.0,.19,color.a)*sat(.13+color.a*.73+.115*foot);
        float sparkle=smoothstep(.68,.92,bubbles)*.7;
        // Preserve bright threads and dark gaps beneath the falling sheet.
        float white=.026+1.26*air*air+.132*breakup+.175*foot+sparkle;
        vec3 hue=mix(vec3(.265,.454,.693),vec3(.85,.935,1.),air);
        float alpha=density*(.097+.733*air+.223*breakup);
        // Allow small rivulets to disperse, rather than projecting bright
        // uninterrupted strings all the way down to the pool.
        if(f.material.w>1.)alpha*=mix(1.,smoothstep(.20,.61,veil),.72*foot);
        float side=sat(.46+.54*facing);
        float through=sat(-facing)*(.46+.82*pow(sat(dot(-eye,sunDirection())),3.));
        vec3 skylit=vec3(.56,.739,.946)*(1.+.24*n.z);
        vec3 illumination=skylit+direct*(.085+.30*side+through*(1.-.74*air));
        return vec4(white*hue*illumination,alpha);
    }
    vec3 froth=vec3(.59,.765,.943)+direct*(.14+.189*sat(facing));
    if(kind==9)return vec4(froth*1.55,.33);
    float foam=smoothstep(.18,.79,bubbles);
    vec3 whitewater=froth*(.27+1.23*foam);
    float alpha=color.a*(.031+.461*foam)*smoothstep(.08,.45,bubbles);
    return vec4(whitewater,alpha*smoothstep(-.025,.051,world.z));
}

// Smooth, local entrained droplets. Integrate only the visible part of the
// ray through an ellipsoid at the toe of the falls, not a full-screen haze.
float suspendedSpray(vec3 eye,float dist,float t,out vec3 incident){
    incident=vec3(0.);
    vec3 radius=vec3(3.35,1.74,.91);
    vec3 delta=world-vec3(-.62,-1.97,.47);
    vec3 d=eye/radius;
    float nearest=clamp(-dot(delta/radius,d)/dot(d,d),0.,dist);
    vec3 nearP=delta+nearest*eye;
    float footprint=dot(nearP/radius,nearP/radius);
    if(footprint>=1.)return 0.;
    // Illuminate at the actual point in the spray, not the bank behind it.
    vec3 mid=world+nearest*eye;
    float lit=(f.material.x>=6. && f.flags.y==0.)?solarVisibility(mineral,mid,0.):
              solarVisibility(sceneImage,mid,0.);
    incident=vec3(.495,.619,.763)+sunlightRGB()*(.27*lit);
    float span=sqrt((1.-footprint)/dot(d,d));
    float visible=min(dist,nearest+span)-max(0.,nearest-span);
    vec2 p=nearP.xz+vec2(.17,-.21)*t;
    float density=.32+.41*noise(1.86*p)+.27*noise(4.95*p);
    return (1.-footprint)*density*min(.48,visible*.157);
}
