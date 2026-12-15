float luma(vec3 c){return dot(c,vec3(.299,.587,.114));}
// A display-referred look, not extra exposure or a replacement for lighting.
// Work on gamma-encoded values even when the final attachment is sRGB.
vec3 springGrade(vec3 inputColor){
    vec3 c=f.flags.x>.5?pow(max(inputColor,0.),vec3(1./2.2)):inputColor;
    float y=luma(c);
    float mid=4.*y*(1.-y);
    float greens=smoothstep(.012,.16,c.g-max(c.r*.87,c.b));
    float aqua=smoothstep(.01,.16,min(c.b,c.g)-c.r);
    vec3 shift=mix(vec3(-.005,.017,.033),vec3(.029,.023,-.008),smoothstep(.21,.69,y));
    shift+=greens*vec3(.013,.019,-.009)+aqua*vec3(-.015,.022,.016);
    c=mix(vec3(y),c,1.+.061*mid)+shift*mid;
    c=clamp(c,0.,1.);
    return f.flags.x>.5?pow(c,vec3(2.2)):c;
}

// Reconstruct before tone mapping, not by mixing four already clipped
// highlights. Compress only the weighting of extreme isolated speculars.
vec3 resolveLinear(vec2 uv){
    vec2 inv=1./vec2(textureSize(sceneImage,0));
    vec2 span=min(.25*f.flags.zw,max(vec2(0.),f.flags.zw-inv)*.90);
    vec3 sum=vec3(0.);
    float weights=0.;
    for(int i=0;i<4;i++){
        vec2 offset=vec2((i&1)*2-1,(i&2)-1)*span;
        vec3 c=textureLod(sceneImage,clamp(uv+offset,inv*.5,1.-inv*.5),0.).rgb;
        float w=1./(1.+max(0.,luma(c)-1.2)*.42);
        weights+=w;
        sum+=c*w;
    }
    return sum/weights;
}

vec3 filmic(vec3 c){
    // A soft shoulder, retaining the chroma of midtone foliage.
    c=max(vec3(0.),c);
    vec3 fit=(c*(2.28*c+.115))/(c*(2.21*c+.67)+.168);
    return f.flags.x>.5?clamp(fit,0.,1.):pow(clamp(fit,0.,1.),vec3(1./2.2));
}
