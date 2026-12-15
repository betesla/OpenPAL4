#version 450
layout(location=1) in vec2 uv;
layout(set=0,binding=0) uniform sampler2D source_image;
layout(location=0) out vec4 out_color;

void main() {
    out_color=vec4(vec3(1.0)-texture(source_image,uv).rgb,1.0);
}
