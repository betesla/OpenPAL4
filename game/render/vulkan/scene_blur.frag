#version 450
layout(location=1) in vec2 uv;
layout(set=0,binding=0) uniform sampler2D source_image;
layout(location=0) out vec4 out_color;

// Original Blur.fx: offsets are normalized UV, not pixel dimensions.
const vec2 offsets[12] = vec2[12](
    vec2(-0.326212,-0.405805), vec2(-0.840144,-0.073580),
    vec2(-0.695914, 0.457137), vec2(-0.203345, 0.620716),
    vec2( 0.962340,-0.194983), vec2( 0.473434,-0.480026),
    vec2( 0.519456, 0.767022), vec2( 0.185461,-0.893124),
    vec2( 0.507431, 0.064425), vec2( 0.896420, 0.412458),
    vec2(-0.321940,-0.932615), vec2(-0.791559,-0.597705));
void main() {
    vec4 sum=texture(source_image,uv);
    for(int i=0;i<12;++i) sum+=texture(source_image,uv+0.0125*offsets[i]);
    out_color=sum/13.0;
}
