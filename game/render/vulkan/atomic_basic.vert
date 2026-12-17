#version 450
layout(location=0) in vec3 in_position;
layout(constant_id=1) const bool particle_instances=false;
layout(location=1) in vec3 in_uv;
layout(location=2) in vec4 in_color;
layout(location=3) in vec3 in_light_uv;
layout(location=4) in vec4 in_environment_color;
layout(location=0) out vec4 color;
layout(location=1) out vec2 uv;
layout(location=2) out vec2 light_uv;
layout(location=3) out vec4 environment_color;
layout(push_constant) uniform Transform { mat4 mvp; vec4 material; layout(offset=84) float sky; } transform;
void main() {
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
    gl_Position = transform.mvp * vec4(in_position, 1.0);
    if(transform.sky>0.5)gl_Position.z=gl_Position.w*0.99999;
    color = in_color * transform.material;
    uv = in_uv.xy;
    light_uv = in_light_uv.xy;
    environment_color = in_environment_color;
}
