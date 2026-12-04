R"(
#ifndef GL2
uniform vec3 p4_q01_water; // material family, elapsed seconds, daylight
uniform int p4_water_reflection_capture; // 0 color, 1 opaque receiver, 2 alpha-blended receiver

float waterHash(vec2 p){
    vec3 v=fract(vec3(p.xyx)*0.1031);
    v+=dot(v,v.yzx+33.33);
    return fract((v.x+v.y)*v.z);
}
float waterNoise(vec2 p){
    vec2 cell=floor(p),f=fract(p);
    f=f*f*(3.0-2.0*f);
    return mix(mix(waterHash(cell),waterHash(cell+vec2(1,0)),f.x),
               mix(waterHash(cell+vec2(0,1)),waterHash(cell+vec2(1,1)),f.x),f.y);
}
// Each wave band is attenuated by its screen footprint to suppress shimmer.
float waterWave(float phase){
    float fade=1.0-smoothstep(0.55,2.1,fwidth(phase));
    return cos(phase)*fade;
}
vec3 waterSky(vec3 direction,float day){
    float altitude=clamp(direction.y,0.0,1.0);
    vec3 horizon=mix(vec3(.052,.086,.15),vec3(.70,.83,.94),day);
    vec3 zenith=mix(vec3(.015,.029,.073),vec3(.24,.48,.74),day);
    return mix(horizon,zenith,sqrt(altitude));
}
vec3 q01WaterNormal(vec2 q,float kind,float t,float day){
    // The creek uses low slanted waves. A separate, faster ripple band
    // avoids the rigid appearance of a single scrolling diffuse texture.
    float a=dot(q,vec2(.065,.036))-t*3.1;
    float b=dot(q,vec2(-.081,.125))-t*4.8;
    float c=dot(q,vec2(.234,-.096))-t*7.2;
    vec3 n=normalize(vec3(.11*waterWave(a)-.062*waterWave(b)+.035*waterWave(c),1.0,
                          .067*waterWave(a)+.10*waterWave(b)-.026*waterWave(c)));
    if(kind<1.5&&p4_weather_surface.y>0.0){
        vec3 circles=p4RainRippleNormal(q,p4_weather_surface.y,p4_weather_surface.z);
        n=normalize(n+mix(0.26,0.77,day)*(circles-vec3(0.0,1.0,0.0)));
    }
    return n;
}
float q01WaterFresnel(vec3 normal,vec3 view){
    return .021+.979*pow(1.0-clamp(dot(normal,view),0.0,1.0),5.0);
}
float q01WaterSurfaceAlpha(float alpha,float fresnel){
    return alpha*mix(.64,.96,fresnel);
}
float q01WaterFoam(vec2 q,float t){
    // Broken trains of surface foam travel along the original channel.
    float current=waterNoise(q*vec2(.13,.038)-vec2(.26,1.18)*t);
    float fragments=waterNoise(q*vec2(.295,.087)-vec2(.72,2.68)*t);
    return smoothstep(.65,.87,current*.74+fragments*.26)
           *(1.0-smoothstep(.7,2.3,length(fwidth(q))*0.13));
}
vec4 q01WaterReceiver(vec4 diffuse){
    float kind=p4_q01_water.x, t=p4_q01_water.y, day=p4_q01_water.z;
    vec3 p=p4_worldPosition;
    vec3 slope=cross(dFdx(p),dFdy(p));
    float area=dot(slope,slope);
    float alpha=materialAlpha(diffuse);
    bool blended=p4_water_reflection_capture==2;
    if(kind>0.5&&kind<2.5&&area>1.0e-8&&slope.y*slope.y>.83*.83*area){
        vec3 normal=q01WaterNormal(p.xz,kind,t,day);
        float fresnel=q01WaterFresnel(normal,normalize(p4_toEye));
        float coverage=q01WaterSurfaceAlpha(alpha,fresnel);
        if(alphaClipped(coverage))return vec4(0.0);
        // Match the clear-water sky term before the original diffuse mix.
        float weight=fresnel*.94*(1.0-q01WaterFoam(p.xz,t)*.65*day)*.905;
        return vec4(normal.xz,weight*(blended?coverage:1.0),gl_FragCoord.z);
    }
    if(p4_weather_surface.w>0.5&&p4_weather_surface.w<1.5&&p4_weather_surface.x>.001&&
       area>1.0e-8&&!alphaClipped(alpha)){
        vec3 normal=slope*(slope.y>=0.0?inversesqrt(area):-inversesqrt(area));
        vec3 skyTint=p4_realtime_spectrum[2]*vec3(0.63,0.74,0.82);
        vec4 surface=p4RainGroundReceiver(p,normal,p4_toEye,skyTint,
            p4_weather_surface.x,p4_weather_surface.y,p4_weather_surface.z);
        return vec4(surface.xz,-surface.w*(blended?alpha:1.0),gl_FragCoord.z);
    }
    return vec4(0.0);
}

float waterfallNoise(vec2 domain,float unresolved){
    // Read each octave only while its own projected shape is resolvable.
    // Fine bubble threads disappear smoothly, not as flickering stripes.
    float footprint=max(length(dFdx(domain)),length(dFdy(domain)));
    return mix(unresolved,waterNoise(domain),1.0-smoothstep(.54,1.64,footprint));
}

float fallingPacket(vec2 p,vec2 cell,float footprint,float lane,bool fine){
    float chance=waterHash(cell+vec2(19.7,43.1));
    if(chance<mix(.42,.18,lane))return 0.0;
    vec2 variation=vec2(waterHash(cell+vec2(9.3,14.6)),waterHash(cell+vec2(38.2,47.3)));
    vec2 delta=p-cell-mix(vec2(.19),vec2(.81),variation);
    float lengthSeed=waterHash(cell+vec2(14.9,95.6));
    vec2 width=fine?mix(vec2(.085,.080),vec2(.235,.255),vec2(chance,lengthSeed)):
                    mix(vec2(.17,.11),vec2(.42,.34),vec2(chance,lengthSeed));
    delta.x+=delta.y*(variation.x-.50)*.45;
    // A wider leading bead and drawn-out trailing tip make a falling
    // packet, never a whole vertical strip.
    width.x*=mix(1.12,.70,smoothstep(-width.y,width.y,delta.y));
    float shape=length(delta/width);
    float aa=clamp(footprint*.52/min(width.x,width.y),.045,.72);
    return 1.0-smoothstep(1.0-aa,1.0+aa,shape);
}

float fallingPackets(vec2 p,float footprint,float lane,bool fine){
    float unresolved=smoothstep(.48,1.22,footprint);
    float spray=(fine?.067:.144)*mix(.66,1.30,lane);
    if(unresolved>=1.0)return spray;
    vec2 cell=floor(p);
    vec2 neighbor=step(vec2(.5),fract(p))*2.0-1.0;
    float coverage=fallingPacket(p,cell,footprint,lane,fine);
    coverage=max(coverage,fallingPacket(p,cell+vec2(neighbor.x,0),footprint,lane,fine));
    coverage=max(coverage,fallingPacket(p,cell+vec2(0,neighbor.y),footprint,lane,fine));
    coverage=max(coverage,fallingPacket(p,cell+neighbor,footprint,lane,fine));
    return mix(coverage,spray,unresolved);
}

float q01DownstreamWaterLip(vec3 p){
    if(p.x>1400.0)return -244.5;
    if(p.x> -350.0&&p.z>1300.0)return -279.9;
    if(p.x< -3000.0)return -195.9;
    return -199.5;
}

vec4 shadeQ01Falls(vec4 base,vec4 diffuse,vec3 p,vec3 n,vec3 view,vec3 sun,float t,float day){
    if(dot(n,view)<0.0)n=-n;
    vec2 along=vec2(n.z,-n.x);
    along=length(along)>.05?normalize(along):vec2(1,0);
    if(along.x<0.0||(along.x==0.0&&along.y<0.0))along=-along;
    // Main BSP z1–z3 and its upper DFF sheets share the same crest.
    // The other authored falls restart from their respective valley lips.
    bool mainFalls=p.x>-2110.0&&p.x< -900.0&&p.z< -1470.0&&p.y> -465.0;
    float lip=mainFalls?2074.0:q01DownstreamWaterLip(p);
    float across=mainFalls?p.x:dot(p.xz,along);
    float drop=max(0.0,lip-p.y);
    const float entrySpeed=112.0,gravity=376.0;
    // Invert d=v0*t+g*t²/2 to make the advected pattern accelerate and
    // lengthen on the way down, independently of the atlas's authored UV.
    float transit=2.0*drop/(entrySpeed+sqrt(entrySpeed*entrySpeed+2.0*gravity*drop));
    float age=t-transit;
    float sheet=dot(p.xz,n.xz)*.00147+abs(n.x)*.53;
    float weave=waterfallNoise(vec2(across*.009,age*.69+8.27),.5)-.5;
    float courses=waterfallNoise(vec2(across*.0058+weave*.14,age*.53+3.71),.5);
    float ribbons=waterfallNoise(vec2(across*.019+weave*.35+sheet*.11,age*.88),.5);
    float threads=waterfallNoise(vec2(across*.071+weave*.94-sheet*.42,age*2.95),.49);
    float fragments=waterfallNoise(vec2(across*.167+weave*.57+sheet*.68,age*6.6),.48);
    float channels=smoothstep(.34,.72,.52*courses+.30*ribbons+.18*threads);
    float bubbles=smoothstep(.49,.89,threads*.64+fragments*.36);
    float impact=mainFalls?1.0-smoothstep(-402.0,-79.0,p.y):0.0;
    float crest=1.0-smoothstep(45.0,280.0,drop);
    float breakup=mainFalls?smoothstep(58.0,430.0,drop):smoothstep(31.0,233.0,drop);

    float authored=dot(diffuse.rgb,vec3(.21,.72,.07));
    float thickness=clamp(.24+.44*channels+.22*bubbles+.11*impact,0.0,1.0);
    float foam=smoothstep(.34,.81,.075+.21*authored+.35*channels+
                                   .36*bubbles+.13*impact+.12*crest);
    vec3 clear=mix(vec3(.048,.080,.126),vec3(.19,.30,.30),day);
    vec3 aerated=mix(vec3(.13,.19,.28),vec3(.83,.89,.86),day);
    vec3 body=mix(clear,clear*1.38,.21+.58*thickness);
    float facing=clamp(dot(view,n),0.0,1.0);
    float fresnel=.021+.979*pow(1.0-facing,5.0);
    vec3 reflected=waterSky(reflect(-view,n),day);
    body=mix(body,reflected,fresnel*(.20+.23*(1.0-foam)));
    vec3 normal=normalize(n+vec3(along.x,0.0,along.y)*(.28*(threads-.5)));
    vec3 halfWay=sun+view;
    halfWay*=inversesqrt(max(dot(halfWay,halfWay),1.0e-8));
    float shine=pow(max(dot(normal,halfWay),0.0),mix(17.0,49.0,1.0-foam));
    vec3 rgb=mix(body,aerated,foam*.86)+vec3(.12,.14,.15)*shine*day*(1.0-.76*foam);
    float coverage=base.a*min(.99,.49+.42*thickness+.10*fresnel+.075*foam);

    // Some original z2/z3 texels are green rock, not falling water. Leave
    // that authored mask, shade, and alpha unchanged.
    float low=min(diffuse.r,min(diffuse.g,diffuse.b));
    float hi=max(diffuse.r,max(diffuse.g,diffuse.b));
    float waterMask=smoothstep(.26,.64,low)*(1.0-smoothstep(.13,.36,hi-low));
    // Small physical packets are embedded in a drifting cloud of finer
    // droplets. Vary the flow field, not just the contents of uniform cells.
    vec2 packetDomain=vec2(across*.188+1.52*weave+.61*(ribbons-.5),age*53.0+.83*(threads-.5));
    vec2 sprayDomain=vec2(across*.454+2.36*weave+sheet*.61,age*109.0+2.15*(ribbons-.5)+7.9);
    vec2 gapDomain=vec2(across*.078+weave*.70,age*31.0+4.3);
    float packetFootprint=max(length(dFdx(packetDomain)),length(dFdy(packetDomain)));
    float sprayFootprint=max(length(dFdx(sprayDomain)),length(dFdy(sprayDomain)));
    float gapFootprint=max(length(dFdx(gapDomain)),length(dFdy(gapDomain)));
    float pockets=waterfallNoise(vec2(across*.025+weave*.29,age*5.3),.52);
    float turbulence=waterfallNoise(vec2(across*.084+weave*2.1,age*18.0+1.9*ribbons),.5);
    if(breakup>0.0&&waterMask>.48){
        // Resolve droplets as radiance variance inside the aerated mass; a
        // resolved dot should not stencil the underlying cliff into every
        // pixel of the cascade.
        float packet=fallingPackets(packetDomain,packetFootprint,channels,false);
        float spray=fallingPackets(sprayDomain,sprayFootprint,channels,true);
        float mass=.57*channels+.43*pockets;
        float separated=breakup*smoothstep(.48,.91,waterMask);
        // Broad low-flow lanes change the light, not the silhouette. Only
        // small, resolved pinches in the very thinnest water can open.
        float resolveGap=1.0-smoothstep(.13,.31,gapFootprint);
        float thin=1.0-smoothstep(.18,.36,mass);
        float openLimit=thin*resolveGap*separated*(1.0-.65*impact)*
                        smoothstep(.86,.98,waterMask);
        float opening=0.0;
        if(openLimit>.015){
            float gap=fallingPackets(gapDomain,gapFootprint,.27,true);
            opening=gap*openLimit;
            if(opening>.70)discard;
        }
        float aerationFloor=.265*separated*(1.0-.43*impact);
        float cloud=smoothstep(aerationFloor-.06,.78,mass);
        float fineScatter=.031*packet+.019*spray;
        float scatter=.21+.47*cloud+.10*impact+.28*turbulence+fineScatter;
        vec3 mistBody=mix(aerated*vec3(.68,.76,.84),aerated,.40+.60*turbulence);
        rgb=mix(rgb,mistBody,separated*min(.94,scatter));
        rgb=mix(rgb,body,.19*opening);
        coverage*=mix(1.0,.64+.31*cloud+.05*impact,separated)*(1.0-.11*opening);
    }
    vec4 bank=vec4(base.rgb*p4_realtime_spectrum[2],base.a);
    return mix(bank,vec4(rgb,coverage),waterMask);
}

vec4 shadeQ01FallsMist(vec4 base,vec2 uv,vec3 p,float t,float day){
    // Stay on the original spray volumes. World-space advection makes the
    // overlapping cards drift coherently rather than alternating as tiles.
    vec2 world=p.xz*vec2(.0054,.0069)+vec2(.025,-.048)*t;
    float cloud=waterfallNoise(world+vec2(p.y*.0024,-p.y*.0029),.5);
    float droplets=waterfallNoise(world*2.43+uv*.74+vec2(.044,.057)*t,.5);
    float plume=smoothstep(.22,.79,.71*cloud+.29*droplets);
    float impact=(1.0-smoothstep(210.0,680.0,length(p.xz-vec2(-1500.0,-1501.0))))*
                 (1.0-smoothstep(65.0,355.0,abs(p.y+430.0)));
    vec3 inner=mix(vec3(.097,.14,.215),vec3(.66,.73,.75),day);
    vec3 silver=mix(vec3(.18,.26,.38),vec3(.88,.92,.90),day);
    return vec4(mix(inner,silver,plume*(.49+.36*impact)),
                base.a*(.13+.45*plume+.17*impact*plume));
}

vec4 shadeQ01Water(vec4 base,vec4 diffuse,vec2 uv){
    float kind=p4_q01_water.x, t=p4_q01_water.y, day=p4_q01_water.z;
    vec3 view=normalize(p4_toEye);
    vec3 sun=p4_realtime_dir.xyz;
    vec3 p=p4_worldPosition;
    vec3 surface=cross(dFdx(p),dFdy(p));
    float area=length(surface);
    vec3 geometryNormal=area>1.0e-5?surface/area:vec3(0,0,1);
    if(kind<1.5 || (kind<2.5 && abs(geometryNormal.y)>.83)){
        vec2 q=p.xz;
        vec3 n=q01WaterNormal(q,kind,t,day);
        float fresnel=q01WaterFresnel(n,view);
        vec3 reflected=waterSky(reflect(-view,n),day);
        vec3 halfVector=normalize(view+sun+vec3(0,0.0001,0));
        float sparkle=pow(max(dot(n,halfVector),0.0),105.0)*day;
        float shadow=1.0;
        if(p4_shadow_sampling.w>0.0)
            shadow=directionalVisibility(p4_shadow_clip*vec4(p,1),dot(n,sun));
        float flow=waterNoise(q*vec2(.027,.049)-vec2(.38,.72)*t);
        float originalDetail=dot(diffuse.rgb,vec3(.21,.72,.07));
        vec3 body=mix(vec3(.035,.081,.11),vec3(.105,.295,.32),day);
        body*=.80+.30*flow+.14*originalDetail;
        float foam=q01WaterFoam(q,t);
        vec3 water=mix(body,reflected,fresnel*.94)+vec3(1.0,.88,.66)*sparkle*shadow*.59;
        water=mix(water,vec3(.77,.88,.86),foam*.65*day);
        vec3 rgb=mix(water,base.rgb*p4_realtime_spectrum[2],.095);
        // Vertices and texture still own edge coverage. The angular alpha
        // curve lets shallow camera angles read as reflection across a pool.
        return vec4(rgb,q01WaterSurfaceAlpha(base.a,fresnel));
    }
    if(kind<2.5)return shadeQ01Falls(base,diffuse,p,geometryNormal,view,sun,t,day);
    return shadeQ01FallsMist(base,uv,p,t,day);
}
#endif
)"
