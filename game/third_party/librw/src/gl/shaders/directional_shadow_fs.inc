R"(
#ifndef GL2
#ifdef GL_ES
uniform highp sampler2DShadow tex3;
#else
uniform sampler2DShadow tex3;
#endif
uniform vec4 p4_shadow_sampling; // texel size x/y, radius, strength
uniform vec2 p4_shadow_bias; // constant and slope in depth-buffer units
float directionalVisibility(vec4 clip,float geometricIncident){
    if(p4_shadow_sampling.w<=0.0||clip.w<=0.0)return 1.0;
    vec3 position=clip.xyz/clip.w*0.5+0.5;
    if(any(lessThan(position,vec3(0.0)))||any(greaterThan(position,vec3(1.0))))return 1.0;
    float bias=p4_shadow_bias.x+p4_shadow_bias.y*(1.0-clamp(geometricIncident,0.0,1.0));
    vec2 stepSize=p4_shadow_sampling.xy*p4_shadow_sampling.z;
    float visible=0.0;
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
        vec2 uv=position.xy+vec2(float(x),float(y))*stepSize;
        visible+=texture(tex3,vec3(uv,position.z-bias));
    }
    vec2 edge=min(position.xy,1.0-position.xy);
    vec2 margin=max(2.0*stepSize,p4_shadow_sampling.xy);
    float coverage=smoothstep(0.0,1.0,min(edge.x/margin.x,edge.y/margin.y));
    return mix(1.0,visible/9.0,p4_shadow_sampling.w*coverage);
}
#endif
)"
