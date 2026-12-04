R"(
#ifndef GL2
const vec2 p4FoliageAttachment=vec2(0.07,0.94);

float p4FoliageMovability(float attachment){
    return smoothstep(p4FoliageAttachment.x,p4FoliageAttachment.y,attachment);
}

float p4FoliagePhase(vec2 position){
    return dot(position,vec2(0.0059,0.0038));
}

float p4FoliageSurge(float phase,float seconds){
    return sin(1.53*seconds+phase)+0.36*sin(2.77*seconds-0.46*phase);
}

vec3 p4FoliageWindField(vec3 position,float seconds,float vine){
    float phase=p4FoliagePhase(position.xz);
    float gust=p4FoliageSurge(phase,seconds);
    float flutter=sin(6.85*seconds+dot(position,vec3(0.051,0.081,-0.036)));
    vec2 downwind=vec2(0.89,0.46);
    vec2 crosswind=vec2(-downwind.y,downwind.x);
    vec2 bend=downwind*(2.6+mix(6.6,9.3,vine)*gust)
             +crosswind*(1.75*flutter+0.94*sin(1.13*seconds+phase));
    return vec3(bend.x,0.56*flutter*(1.0-vine),bend.y);
}
#endif
)"
