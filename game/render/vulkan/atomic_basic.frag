#version 450
#ifdef PAL4_VULKAN_MATERIAL_STUDY
#extension GL_GOOGLE_include_directive : require
#endif
layout(location=0) in vec4 color;
layout(location=1) in vec2 uv;
layout(location=2) in vec2 light_uv;
layout(location=3) in vec4 environment_color;
layout(set=0,binding=0) uniform sampler2D tex;
layout(set=1,binding=0) uniform sampler2D light_tex;
layout(location=0) out vec4 out_color;
layout(constant_id=0) const bool shadow_mask_invert=false;
layout(constant_id=3) const bool allow_environment=true;
layout(constant_id=4) const bool test_coverage=true;
// PTank supplies only the diffuse sampler and per-instance RGBA. In
// particular, transparent pixels still follow the configured blend/depth
// state; the mesh alpha test and the doubled-leaf correction do not apply.
layout(constant_id=5) const bool particle_only=false;
// -1: ordinary material. 0/1: perspective linear fog on a rigid
// diffuse/lightmapped surface; 2/3: the same pair without fog.
// Fog colour and range are still per draw.
layout(constant_id=6) const int rigid_surface=-1;
layout(push_constant) uniform FragmentState {
    layout(offset=80) float alpha_cutoff;
    layout(offset=84) float depth_mode; // -1: fringe, 0: normal, 1: sky
    layout(offset=88) float fog_start; layout(offset=92) float fog_end;
    layout(offset=96) float fog_density; layout(offset=100) float fog_factor;
    layout(offset=104) float fog_r; layout(offset=108) float fog_g; layout(offset=112) float fog_b;
    layout(offset=116) int fog_mode;
    layout(offset=120) int has_lightmap;
    layout(offset=124) int environment_mode;
} state;
#ifdef PAL4_VULKAN_MATERIAL_STUDY
#include "material_study.glsl"
#endif
void main() {
#ifdef PAL4_VULKAN_MATERIAL_STUDY
    vec4 diffuse=texture(tex,uv);
    out_color=color*diffuse;
#else
    out_color=color*texture(tex,uv);
#endif
    bool environment=!particle_only && allow_environment && state.environment_mode>0;
    vec3 reflection=environment?environment_color.rgb*texture(light_tex,light_uv).rgb:vec3(0.0);
    int lightmap=rigid_surface<0?state.has_lightmap:(rigid_surface&1);
    if(!particle_only && lightmap!=0)out_color*=texture(light_tex,light_uv);
#ifdef PAL4_VULKAN_MATERIAL_STUDY
    if(state.fog_mode==-1 || state.fog_mode==-2)out_color.rgb=relight(out_color.rgb,diffuse.rgb);
#endif
    if(!particle_only && test_coverage && state.alpha_cutoff>=0.0){
        bool below=out_color.a<state.alpha_cutoff;
        if(out_color.a<=0.0 || below!=(state.depth_mode<0.0))discard;
    }
    // Same depth, winding, UV and alpha test as the displayed material.
    // In an explicit inspection pass the topmost contributing surface wins.
    if(state.fog_mode==-3){
        if(out_color.a<=0.0)discard;
        out_color=vec4(state.fog_r,state.fog_g,state.fog_b,1.0);
        return;
    }
    // PAL4_MOD_LIGHTING
    if(shadow_mask_invert) out_color.rgb=vec3(1.0)-out_color.rgb;
    int mode=rigid_surface<0?state.fog_mode:(rigid_surface<2?12:0);
    if(mode>0){
        float depth=gl_FragCoord.z;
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
    if(environment){
        float factor=state.environment_mode==2?out_color.a:1.0;
        out_color.rgb=out_color.rgb*out_color.a+reflection*factor;
    }
    // A verified two-sided card with culling disabled previously blended
    // the identical colour twice. Classify its original coverage first,
    // then use 1-(1-a)^2 for both source-over RGB and accumulated alpha.
    if(!particle_only && test_coverage && state.environment_mode==-1)out_color.a*=2.0-out_color.a;
}
