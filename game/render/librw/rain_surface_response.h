#pragma once

namespace pal4::graphics {

// Shared by Q01's weather-responsive terrain, stone, and creek. Coordinates
// are PAL4 world units; time, rain, and wetness come from the weather clock.
inline constexpr const char* kRainSurfaceResponse=R"(
#if (!defined(GL_ES) || __VERSION__ >= 300) && !defined(GL2)

vec3 p4RainHash(vec2 p){
    vec3 h=fract(p.xyx*vec3(.1031,.1030,.0973));
    h+=dot(h,h.yxz+33.33);
    return fract((h.xxy+h.yxx)*h.zyx);
}

float p4RainNoise(vec2 p){
    vec2 cell=floor(p);
    vec2 f=fract(p);
    f=f*f*(3.0-2.0*f);
    float a=mix(p4RainHash(cell).x,p4RainHash(cell+vec2(1.0,0.0)).x,f.x);
    float b=mix(p4RainHash(cell+vec2(0.0,1.0)).x,p4RainHash(cell+vec2(1.0,1.0)).x,f.x);
    return mix(a,b,f.y);
}

float p4RainPuddleField(vec2 worldXZ){
    // Drainage low points form long connected shapes, not equally spaced
    // radial cells. Broad bends split and join as the water level changes.
    vec2 axes=vec2(dot(worldXZ,vec2(.8660254,.5)),dot(worldXZ,vec2(-.5,.8660254)));
    float bend=p4RainNoise(axes/vec2(172.0,118.0)+vec2(7.2,31.7))-.5;
    vec2 low=axes+vec2(-19.0,46.0)*bend;
    return .54*p4RainNoise(low/vec2(142.0,39.0)+vec2(2.1,4.7))
         + .29*p4RainNoise(axes/vec2(67.0,34.0)+vec2(-8.3,13.7))
         + .12*p4RainNoise(axes/vec2(27.0,18.0)+vec2(18.1,-5.7))
         + .05*p4RainNoise(axes/vec2(11.0,8.0)+vec2(3.8,44.2));
}

float p4RainFootprint(vec2 worldXZ){
    return max(length(dFdx(worldXZ)),length(dFdy(worldXZ)));
}

vec2 p4RainImpact(vec2 worldXZ,vec2 cell,float rain,float seconds,float footprint){
    const float tile=16.0;
    vec3 id=p4RainHash(cell+vec2(7.93,19.27));
    float clock=seconds*mix(.86,1.47,rain)+id.z*7.39;
    float age=fract(clock);
    vec3 impact=p4RainHash(cell+floor(clock)*vec2(12.17,4.31));
    float enabled=smoothstep(impact.z-.06,impact.z+.06,mix(.10,.96,rain));
    float life=smoothstep(.025,.09,age)*(1.0-smoothstep(.35,.77,age));
    vec2 center=(cell+mix(vec2(.21),vec2(.79),impact.xy))*tile;
    // A small downstream distortion keeps the wake from reading as a drawn
    // circle while the origin remains attached to the world, not the camera.
    const vec2 wind=vec2(.919,.395);
    vec2 delta=worldXZ-center-wind*(.92*age);
    delta+=wind*dot(delta,wind)*.10;
    float distanceToCenter=length(delta);
    float radius=mix(.60,8.20,age);
    float offset=distanceToCenter-radius;
    float envelope=exp(-offset*offset*.36);
    float wave=sin(offset*1.82)*envelope;
    float antialias=1.0-smoothstep(.46,1.68,footprint);
    return delta/max(.30,distanceToCenter)*wave*life*enabled*antialias;
}

vec2 p4RainSlope(vec2 worldXZ,float rain,float seconds,float footprint){
    if(rain<=.001 || footprint>=1.68)return vec2(0.0);
    vec2 positionInTiles=worldXZ/16.0;
    vec2 cell=floor(positionInTiles);
    vec2 closestNeighbor=step(vec2(.5),fract(positionInTiles))*2.0-1.0;
    // Impact centers are inset and the active ripple radius is smaller than
    // half a tile, so only the neighbors across the closest edges matter.
    vec2 sum=p4RainImpact(worldXZ,cell,rain,seconds,footprint);
    sum+=p4RainImpact(worldXZ,cell+vec2(closestNeighbor.x,0.0),rain,seconds,footprint);
    sum+=p4RainImpact(worldXZ,cell+vec2(0.0,closestNeighbor.y),rain,seconds,footprint);
    sum+=p4RainImpact(worldXZ,cell+closestNeighbor,rain,seconds,footprint);
    return sum*mix(.12,.25,rain);
}

// The neutral result is +Y, so callers can add the horizontal perturbation
// on top of the creek's existing current without replacing its old waves.
vec3 p4RainRippleNormal(vec2 worldXZ,float rain,float seconds){
    vec2 ripple=p4RainSlope(worldXZ,rain,seconds,p4RainFootprint(worldXZ));
    return normalize(vec3(ripple.x,1.0,ripple.y));
}

struct P4RainPuddle {
    float absorbed;
    float film;
    float coverage;
    float clear;
    float roughness;
    float waveCoverage;
};

// One drainage query for visible shading and the reflection receiver. The
// coverage is standing water only; the wider film and absorption are soil.
P4RainPuddle p4RainPuddleAt(vec3 worldPosition,vec3 geometricNormal,float wetness,float footprint){
    float fill=smoothstep(.27,.94,wetness);
    float levelness=smoothstep(.955,.992,geometricNormal.y);
    float basin=fill*levelness;
    if(basin<=.001)return P4RainPuddle(0.0,0.0,0.0,0.0,.73,0.0);
    float edge=p4RainPuddleField(worldPosition.xz)-mix(.775,.59,fill);
    float aa=clamp(footprint/87.0,.008,.043);
    // Absorption spreads beyond the standing water, without a separate dark
    // contour. The same drainage field still determines where liquid begins.
    float absorbed=smoothstep(-.178-aa,.078+aa,edge)*basin;
    float film=smoothstep(-.104-aa,.078+aa,edge)*basin;
    if(film<=.001)return P4RainPuddle(absorbed,film,0.0,0.0,.73,0.0);
    float liquid=smoothstep(-aa,aa,edge);
    float clear=smoothstep(-.022-aa,.112+aa,edge);
    float roughness=mix(.73,.14,clear);
    // Ripples start inside the liquid footprint and taper before the thin
    // film; damp soil reflects a diffuse sky gradient, never a ring.
    float coverage=basin*liquid;
    return P4RainPuddle(absorbed,film,coverage,clear,roughness,coverage*smoothstep(.008,.065+aa,edge));
}

vec3 p4RainPuddleNormal(vec2 worldXZ,float rain,float seconds,float footprint,float waveCoverage,float litSky){
    if(waveCoverage<=.001)return vec3(0.0,1.0,0.0);
    vec2 ripple=p4RainSlope(worldXZ,rain,seconds,footprint)*sqrt(waveCoverage);
    // Wave crests carry only reflected light, not a white outline. In a
    // moonlit sky the small change in reflection should be almost imperceptible.
    ripple*=mix(.32,.78,litSky);
    return normalize(vec3(ripple.x,1.0,ripple.y));
}

float p4RainSkyLight(vec3 sky){
    return smoothstep(.025,.27,dot(sky,vec3(.2126,.7152,.0722)));
}

float p4RainPuddleReflectance(vec3 waterNormal,vec3 view,float clear,float litSky){
    float facing=clamp(dot(waterNormal,view),0.0,1.0);
    float fresnel=.04+.96*pow(1.0-facing,5.0);
    float strength=mix(.045+.13*fresnel,mix(.22,.94,fresnel),clear);
    return strength*mix(.70,1.0,litSky);
}

// Linear floating-point receiver: XYZ is the Y-up world normal, W is the
// liquid-only effective reflectance. Do not tag the wider damp soil film.
vec4 p4RainGroundReceiver(vec3 worldPosition,vec3 normal,vec3 toEye,vec3 sky,
                          float wetness,float rain,float seconds){
    float footprint=p4RainFootprint(worldPosition.xz);
    P4RainPuddle puddle=p4RainPuddleAt(worldPosition,normal,wetness,footprint);
    if(puddle.coverage<=.001)return vec4(0.0,1.0,0.0,0.0);
    vec3 view=toEye*inversesqrt(max(dot(toEye,toEye),1.0e-5));
    float litSky=p4RainSkyLight(sky);
    vec3 waterNormal=p4RainPuddleNormal(worldPosition.xz,rain,seconds,footprint,puddle.waveCoverage,litSky);
    float feathered=puddle.coverage*smoothstep(.015,.58,puddle.coverage);
    float reflectionWeight=feathered*p4RainPuddleReflectance(waterNormal,view,puddle.clear,litSky);
    return vec4(waterNormal,reflectionWeight);
}

vec3 p4RainGround(vec3 rgb,vec3 worldPosition,vec3 normal,vec3 toEye,vec3 sky,
                   float wetness,float rain,float seconds){
    float footprint=p4RainFootprint(worldPosition.xz);
    float up=max(0.0,normal.y);
    float dampness=wetness*smoothstep(.57,.94,up);
    vec3 ground=rgb*(1.0-.28*dampness);
    P4RainPuddle puddle=p4RainPuddleAt(worldPosition,normal,wetness,footprint);
    ground*=1.0-.19*puddle.absorbed;
    if(puddle.film<=.001)return ground;

    vec3 view=toEye*inversesqrt(max(dot(toEye,toEye),1.0e-5));
    float litSky=p4RainSkyLight(sky);
    vec3 waterNormal=p4RainPuddleNormal(worldPosition.xz,rain,seconds,footprint,puddle.waveCoverage,litSky);
    float altitude=clamp(reflect(-view,waterNormal).y,0.0,1.0);
    vec3 sharpSky=mix(vec3(.69,.77,.85),vec3(.25,.43,.63),sqrt(altitude));
    vec3 broadSky=mix(vec3(.51,.63,.75),vec3(.39,.52,.66),altitude);
    vec3 reflected=mix(sharpSky,broadSky,puddle.roughness)*sky;
    float reflectionStrength=p4RainPuddleReflectance(waterNormal,view,puddle.clear,litSky);
    vec3 shallow=mix(ground*(1.0-.23*puddle.clear),reflected,reflectionStrength);
    return mix(ground,shallow,puddle.film);
}

// X is absorbed water (darker rock); Y is the exposed film. Steep faces carry
// narrow vertical runnels, never a standing pool or circular impact wakes.
vec2 p4RainStoneFilm(vec3 position,vec3 meshNormal,float wetness,float rain,float kind){
    float up=abs(meshNormal.y);
    float exposedRock=kind>2.5 ? 1.0-smoothstep(.48,.82,up) : 1.0;
    if(exposedRock<=.001)return vec2(0.0);
    float porosity=p4RainNoise((position.xz+vec2(.74,.39)*position.y)/36.0+vec2(56.2,8.4));
    vec2 streakUV=vec2((position.x+.59*position.z)/9.5,position.y/76.0);
    float runnel=smoothstep(.58,.83,p4RainNoise(streakUV+vec2(11.5,41.2)));
    runnel*=rain*(1.0-smoothstep(.22,.93,up));
    float absorbed=wetness*(.70+.28*porosity+.18*runnel);
    float film=wetness*(.47+.30*porosity+.23*runnel);
    return min(vec2(1.0),vec2(absorbed,film)*exposedRock);
}

float p4RainStoneSpecular(vec3 normal,vec3 view,vec3 light,float film,float incident){
    vec3 halfDirection=view+light;
    halfDirection*=inversesqrt(max(dot(halfDirection,halfDirection),1.0e-8));
    float roughness=mix(.44,.23,film);
    float power=2.0/(roughness*roughness)-2.0;
    float lobe=pow(max(dot(normal,halfDirection),0.0),power);
    return (.12+.17*film)*lobe*incident;
}

// Wet-film response is limited first by native Object04rm ownership, then
// by the original cabin's outward faces. The mesh contains interior walls,
// floors and beams that share the same tile and wood atlases.
vec2 p4RainCabinFilm(vec3 position,vec3 meshNormal,float wetness,float rain,float kind){
    const vec2 east=vec2(.98503,.17237),south=vec2(-.17237,.98503);
    float x=dot(position.xz,east),z=dot(position.xz,south),h=position.y;
    float eastNormal=dot(meshNormal.xz,east),southNormal=dot(meshNormal.xz,south);
    float faceX=smoothstep(-782.0,-774.0,x)*(1.0-smoothstep(-385.0,-381.0,x));
    float faceZ=smoothstep(-730.0,-725.0,z)*(1.0-smoothstep(-445.0,-439.0,z));
    float porchSpan=smoothstep(-722.0,-708.0,x)*(1.0-smoothstep(-643.0,-631.0,x));
    float frontZ=mix(-477.0,-452.0,porchSpan);
    float roofSpan=smoothstep(-729.0,-720.0,z)*(1.0-smoothstep(frontZ,frontZ+3.0,z));
    float roofHeight=250.0-.72*abs(z+600.0);
    float roof=smoothstep(.28,.64,meshNormal.y)*roofSpan*faceX*
        smoothstep(max(140.0,roofHeight-12.0),max(144.0,roofHeight-6.0),h);
    if(kind>4.5)roof=0.0;

    float front=smoothstep(-515.0,-504.0,z)*smoothstep(.70,.91,southNormal);
    float back=(1.0-smoothstep(-700.0,-690.0,z))*smoothstep(.70,.91,-southNormal);
    float right=smoothstep(-419.0,-410.0,x)*smoothstep(.70,.91,eastNormal);
    float left=(1.0-smoothstep(-750.0,-741.0,x))*smoothstep(.70,.91,-eastNormal);
    float wall=max(max(front,back),max(left,right))*faceX*faceZ*
        (1.0-smoothstep(.10,.36,abs(meshNormal.y)))*smoothstep(60.0,67.0,h);
    // The wood under the overhang is less directly exposed. At the top of
    // the actual outer wall, runoff accents remain rather than resetting it
    // completely dry. Back/interior-facing boards never receive this film.
    float underEave=mix(.84,.41,smoothstep(123.0,176.0,h));
    float runoffUV=mix(x,z,abs(eastNormal));
    float runnel=p4RainNoise(vec2(runoffUV/8.4,h/62.0)+vec2(6.1,35.4));
    float run=rain*smoothstep(.61,.86,runnel);
    float scatter=p4RainNoise(vec2(x/29.5,z/14.0)+vec2(31.1,7.2));
    float roofFilm=roof*(.73+.23*scatter);
    float wallFilm=wall*underEave*(.33+.24*scatter+.43*run);
    float absorption=roof*(.69+.27*scatter)+wall*underEave*(.65+.23*scatter+.20*run);
    return min(vec2(absorption,max(roofFilm,wallFilm))*wetness,vec2(1.0));
}

#endif
)";

} // namespace pal4::graphics
