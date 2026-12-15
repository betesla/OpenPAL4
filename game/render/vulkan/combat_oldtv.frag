#version 450
layout(location=1) in vec2 uv;
layout(set=0,binding=0) uniform sampler2D source_image;
layout(location=0) out vec4 out_color;
void main(){
    float y=dot(texture(source_image,uv).rgb,vec3(.45,.65,.25));
    out_color=vec4(y*vec3(1.0,.75,.375),1.0);
}
