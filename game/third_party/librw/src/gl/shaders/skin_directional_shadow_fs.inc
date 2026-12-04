R"(
uniform sampler2D tex0;
uniform vec3 p4_actor_wet; // wetness, skin-atlas weight, ambient intensity
uniform vec3 p4_actor_eye, p4_actor_wet_direction, p4_actor_wet_color;
FSIN vec4 v_color;
FSIN vec2 v_tex0;
FSIN float v_fog;
FSIN vec4 v_shadowClip;
FSIN vec3 v_shadowKey;
FSIN float v_shadowIncident;
FSIN vec3 v_wetWorld;
FSIN vec3 v_wetNormal;

vec3 wetSurface(vec3 albedo,vec3 light,float visibility){
    float wetness=p4_actor_wet.x;
    float skin=p4_actor_wet.y;
    float luma=dot(albedo,vec3(.2126,.7152,.0722));
    float fibre=mix(.68,1.0,smoothstep(.045,.45,luma));
    float absorb=wetness*mix(.29*fibre,.035,skin);
    vec3 straightColor=mix(vec3(luma),albedo,1.0+.13*wetness*(1.0-skin));
    vec3 base=max(straightColor,vec3(0.0))*light*(1.0-absorb);

    vec3 n=v_wetNormal*inversesqrt(max(dot(v_wetNormal,v_wetNormal),1.0e-8));
    vec3 v=p4_actor_eye-v_wetWorld;
    v*=inversesqrt(max(dot(v,v),1.0e-8));
    if(!gl_FrontFacing)n=-n;
    vec3 k=normalize(p4_actor_wet_direction);
    vec3 h=v+k;
    h*=inversesqrt(max(dot(h,h),1.0e-8));
    float ndl=max(dot(n,k),0.0),ndv=max(dot(n,v),0.0);
    float coatWet=wetness*mix(1.0,.07,skin);
    float fresnel=.028+.178*pow(1.0-ndv,4.0);
    float sky=smoothstep(-.13,.81,reflect(-v,n).y);
    float coat=coatWet*fresnel*mix(.19,.67,sky)*min(p4_actor_wet.z,1.15);
    // Thin water makes a restrained glint; its direct light is shadowed
    // by the same map as the rest of the actor. The overcast sky lobe is broad.
    float width=mix(14.0,24.0,1.0-fibre);
    float direct=coatWet*pow(max(dot(n,h),0.0),width)*ndl*visibility*.18;
    vec3 skyReflection=vec3(.58,.69,.83)*coat*mix(.68,1.0,visibility);
    return base+skyReflection+p4_actor_wet_color*direct;
}

void main(){
    vec4 diffuse=texture(tex0,vec2(v_tex0.x,1.0-v_tex0.y));
    float alpha=v_color.a*diffuse.a;
    DoAlphaTest(alpha);
    vec3 light=v_color.rgb;
    float visibility=1.0;
    if(any(greaterThan(v_shadowKey,vec3(0.0)))){
        visibility=directionalVisibility(v_shadowClip,v_shadowIncident);
        light-=v_shadowKey*(1.0-visibility);
    }
    vec3 surface=light*diffuse.rgb;
    if(p4_actor_wet.x>.001)surface=wetSurface(diffuse.rgb,light,visibility);
    FRAGCOLOR(vec4(ApplyFragmentFog(surface,v_fog),alpha));
}
)"
