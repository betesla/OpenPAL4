#version 450
layout(location=0) in vec3 in_position;
layout(constant_id=1) const bool particle_instances=false;
layout(location=1) in vec3 in_uv;
layout(location=2) in vec4 in_color;
#ifdef PAL4_VULKAN_PROBE
// The standalone Switch smoke test uses its own two-set pipeline layout.
layout(location=3) in vec3 in_light_uv;
#else
// Integer vertex fetch preserves packed indices even for NaN/subnormal bits.
layout(location=3) in uvec3 light_bits;
layout(std430,set=3,binding=0) readonly buffer SkinPalette { vec4 rows[]; } palette;
vec3 skinPosition(vec4 position,vec4 weights) {
    uvec4 bones=uvec4(light_bits.x & 65535u,light_bits.x >> 16,
                      light_bits.y & 65535u,light_bits.y >> 16);
    vec3 p=vec3(0.0);
    for(int i=0;i<4;++i) {
        if(weights[i]==0.0)continue;
        uint row=3u*bones[i];
        p+=weights[i]*vec3(dot(position,palette.rows[row]),
                           dot(position,palette.rows[row+1u]),
                           dot(position,palette.rows[row+2u]));
    }
    return p;
}
#endif
layout(location=4) in vec4 in_environment_color;
layout(location=0) out vec4 color;
layout(location=1) out vec2 uv;
layout(location=2) out vec2 light_uv;
layout(location=3) out vec4 environment_color;
layout(push_constant) uniform Transform { mat4 mvp; vec4 material; layout(offset=84) float sky; } transform;
void main() {
#ifndef PAL4_VULKAN_PROBE
    vec3 in_light_uv=uintBitsToFloat(light_bits);
#endif
    if(particle_instances) {
        // Four vertices in a strip reproduce PTank's (0,1,2),(2,1,3).
        bool right=(gl_VertexIndex & 1)!=0;
        bool top=(gl_VertexIndex & 2)!=0;
        vec3 p=in_position+(right?in_uv:-in_uv)+(top?in_light_uv:-in_light_uv);
        gl_Position=transform.mvp*vec4(p,1.0);
        uv=vec2(right?in_environment_color.z:in_environment_color.x,
                top?in_environment_color.y:in_environment_color.w);
        color=in_color*transform.material;
        light_uv=vec2(0.0);
        environment_color=vec4(0.0);
        return;
    }
#ifndef PAL4_VULKAN_PROBE
    // Indexed atomics use a single instance. firstInstance=1 selects skinning;
    // instanced particles have already returned above.
    if(gl_InstanceIndex!=0) {
        gl_Position=transform.mvp*vec4(skinPosition(vec4(in_position,1.0),in_environment_color),1.0);
        color=in_color*transform.material;
        uv=in_uv.xy;
        light_uv=vec2(0.0);
        environment_color=vec4(0.0);
        return;
    }
#endif
    gl_Position = transform.mvp * vec4(in_position, 1.0);
    if(transform.sky>0.5)gl_Position.z=gl_Position.w*0.99999;
    color = in_color * transform.material;
    uv = in_uv.xy;
    light_uv = in_light_uv.xy;
    environment_color = in_environment_color;
}
