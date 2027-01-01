// @pal4-forward atomic-v1 open
// @pass forward.opaque - opaque
// @pass forward.transparent opaque transparent
// @pass forward.effects transparent effects
// @pass forward.ui effects display
// @present display
#version 450
// PAL4_MOD_TYPES
layout(location=0) in vec4 color;
layout(location=1) in vec2 uv;
layout(location=2) in vec2 light_uv;
layout(location=3) in vec4 environment_color;
layout(set=0,binding=0) uniform sampler2D tex;
layout(set=1,binding=0) uniform sampler2D light_tex;
layout(location=0) out vec4 out_color;
layout(constant_id=0) const bool shadow_mask_invert=false;
layout(push_constant) uniform FragmentState {
    layout(offset=80) float alpha_cutoff;
    layout(offset=84) float depth_mode;
    layout(offset=88) float fog_start; layout(offset=92) float fog_end;
    layout(offset=96) float fog_density; layout(offset=100) float fog_factor;
    layout(offset=104) float fog_r; layout(offset=108) float fog_g; layout(offset=112) float fog_b;
    layout(offset=116) int fog_mode;
    layout(offset=120) int has_lightmap;
    layout(offset=124) int environment_mode;
} state;

void main() {
    out_color=color*texture(tex,uv);
    vec3 reflection=state.environment_mode!=0?environment_color.rgb*texture(light_tex,light_uv).rgb:vec3(0.0);
    vec3 pal4_base=out_color.rgb;
    vec4 pal4_light=vec4(1.0);
    if((state.has_lightmap & 1)!=0){
        pal4_light=texture(light_tex,light_uv);
        out_color*=pal4_light;
    }
    if(state.alpha_cutoff>=0.0){
        bool below=out_color.a<state.alpha_cutoff;
        if(out_color.a<=0.0 || below!=(state.depth_mode<0.0))discard;
    }
    if(state.fog_mode==-3){
        if(out_color.a<=0.0)discard;
        out_color=vec4(state.fog_r,state.fog_g,state.fog_b,1.0);
        return;
    }
    // PAL4_MOD_LIGHTING
    // Replace the whole program, retaining the public extension points.
    out_color.rgb *= vec3(0.78, 0.66, 0.94);
    if(shadow_mask_invert) out_color.rgb=vec3(1.0)-out_color.rgb;
    if(state.fog_mode>0){
        int mode=state.fog_mode;float depth=gl_FragCoord.z;
        if(mode>=8){mode-=8;depth=1.0/gl_FragCoord.w;}
        float factor=1.0;
        if(mode==1)factor=state.fog_factor;
        else if(mode==2)factor=exp(-state.fog_density*depth);
        else if(mode==3){float d=state.fog_density*depth;factor=exp(-d*d);}
        else if(mode==4)factor=(state.fog_end-depth)/(state.fog_end-state.fog_start);
        factor=clamp(factor,0.0,1.0);
        out_color.rgb=mix(vec3(state.fog_r,state.fog_g,state.fog_b),out_color.rgb,factor);
        reflection*=factor;
    }
    if(state.environment_mode!=0){
        float factor=state.environment_mode==2?out_color.a:1.0;
        out_color.rgb=out_color.rgb*out_color.a+reflection*factor;
    }
}
