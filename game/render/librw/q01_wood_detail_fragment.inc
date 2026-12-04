R"(
#if !defined(GL2) && (!defined(GL_ES) || __VERSION__ >= 300)
uniform float p4_q01_wood_detail; // 0 stock, 1 cabin, 2 bark, 3 trim, 4 matched bark, 5 cabin UV

struct Q01WoodDetail {
    vec3 normal;
    float roughness,weight;
};

vec2 woodNormalSlope(vec2 encoded){
    // Packed linear RGB: RG are OpenGL tangent X/Y; blue is NOT normal Z.
    vec2 xy=2.0*encoded-1.0;
    float normalZ=sqrt(max(1.0-dot(xy,xy),0.14));
    return xy/normalZ;
}

float woodMinification(vec2 uv,vec2 pixelSize){
    float footprint=max(length(dFdx(uv)*pixelSize),length(dFdy(uv)*pixelSize));
    return 1.0-smoothstep(1.8,8.0,footprint);
}

float q01WoodInterval(float p,float lo,float hi,float feather){
    return smoothstep(lo-feather,lo,p)*(1.0-smoothstep(hi,hi+feather,p));
}

Q01WoodDetail q01CabinDetail(vec3 normal,bool trim){
    const vec2 facadeNormal=vec2(-0.17237,0.98503);
    const vec2 facadeAcross=vec2(0.98503,0.17237);
    float front=dot(p4_worldPosition.xz,facadeNormal);
    float across=dot(p4_worldPosition.xz,facadeAcross);
    float height=p4_worldPosition.y;
    vec3 face=cross(dFdx(p4_worldPosition),dFdy(p4_worldPosition));
    float faceSquared=dot(face,face);
    face=faceSquared>1.0e-12?face*inversesqrt(faceSquared):normal;
    if(dot(face,normal)<0.0)face=-face;

    // Use the audited world slab plus real triangle orientation, not the
    // entire atlas: the rear wall, roof and unrelated wood stay original.
    float weight=q01WoodInterval(front,-512.0,-495.0,1.6)
                *q01WoodInterval(across,-754.0,-406.0,1.8)
                *q01WoodInterval(height,59.0,178.5,1.4)
                *smoothstep(0.70,0.80,dot(face.xz,facadeNormal))
                *(1.0-smoothstep(0.28,0.35,abs(face.y)));
    if(trim)weight*=1.0-smoothstep(142.5,145.0,height);

    // Packed grain follows U: use world Y on the facade boards and a true
    // horizontal wall tangent on the separate crossbeam material. This does
    // not sample or transform the original diffuse UV or plank seams.
    vec2 size=vec2(textureSize(tex2,0));
    vec2 scale=max(size.x,size.y)/(196.0*max(size,vec2(1.0)));
    vec2 uv=(trim?vec2(across,height):vec2(height,across))*scale;
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    float minification=woodMinification(uv,size);
    if(weight<=0.0)return Q01WoodDetail(normal,0.70,0.0);
    vec3 surface=textureGrad(tex2,uv,dx,dy).rgb;
    vec2 slope=woodNormalSlope(surface.rg)*minification;
    vec3 up=vec3(0.0,1.0,0.0),right=vec3(facadeAcross.x,0.0,facadeAcross.y);
    vec3 bump=trim?(right*slope.x+up*slope.y):(up*slope.x+right*slope.y);
    bump-=normal*dot(bump,normal);
    // The single-board crop has much shallower relief than bark. Calibrate
    // these two surfaces independently without touching their base colors.
    vec3 n=normalize(normal+bump*(2.8*p4_normal_map.x*weight));
    return Q01WoodDetail(n,clamp(surface.b,0.43,0.97),weight);
}

Q01WoodDetail q01BarkDetail(vec3 normal,vec2 uv,bool aligned){
    // Use the matched bark UV (including mirrored islands). Compute the
    // chart's metric in world units so a stretched UV axis doesn't produce
    // a correspondingly stretched normal slope.
    vec3 dx=dFdx(p4_worldPosition),dy=dFdy(p4_worldPosition);
    vec2 ux=dFdx(uv),uy=dFdy(uv);
    float determinant=ux.x*uy.y-ux.y*uy.x;
    if(abs(determinant)<1.0e-12)return Q01WoodDetail(normal,0.80,0.0);
    vec3 t=(dx*uy.y-dy*ux.y)/determinant;
    vec3 b=(dy*ux.x-dx*uy.x)/determinant;
    t-=normal*dot(normal,t);
    b-=normal*dot(normal,b);
    float tLength=length(t),bLength=length(b);
    if(min(tLength,bLength)<1.0e-6)return Q01WoodDetail(normal,0.80,0.0);
    t/=tLength;
    vec3 bitangent=cross(normal,t);
    bitangent*=dot(bitangent,b)<0.0?-1.0:1.0;
    bLength=abs(dot(bitangent,b)); // Remove UV shear from the V metric.
    vec2 size=vec2(textureSize(tex2,0));
    vec2 spacing=vec2(tLength,bLength)/max(size,vec2(1.0));
    float ratio=sqrt(clamp(spacing.y/max(spacing.x,1.0e-6),0.40,2.5));
    // Three detail repeats per authored UV tile preserve wrapping and grain
    // orientation while avoiding bark grooves as wide as entire branches.
    vec2 detailUV=(aligned?1.0:3.0)*uv;
    vec3 surface=texture(tex2,detailUV).rgb;
    vec2 slope=woodNormalSlope(surface.rg)*vec2(ratio,1.0/ratio);
    slope*=p4_normal_map.x*woodMinification(detailUV,size);
    vec3 n=normalize(normal+t*slope.x+bitangent*slope.y);
    return Q01WoodDetail(n,clamp(surface.b,0.54,0.98),1.0);
}

Q01WoodDetail q01CabinUvDetail(vec3 normal,vec2 uv){
    // The new diffuse and packed detail replace one original atlas together.
    // Normal and roughness must follow its UV transforms and wrapping, not
    // the facade projection used by the independent single-board study.
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    vec3 t,b;
    if(!detailTangentFrame(normal,dx,dy,t,b))return Q01WoodDetail(normal,0.78,0.0);
    vec3 surface=textureGrad(tex2,uv,dx,dy).rgb;
    vec2 size=vec2(textureSize(tex2,0));
    float footprint=max(length(dx*size),length(dy*size));
    float stable=1.0-smoothstep(4.0,24.0,footprint);
    vec2 slope=woodNormalSlope(surface.rg)*(1.95*p4_normal_map.x*stable);
    vec3 n=normalize(normal+t*slope.x+b*slope.y);
    float roughness=mix(0.78,clamp(surface.b,0.52,0.98),stable);
    return Q01WoodDetail(n,roughness,1.0);
}

// Same UV and derivative frame as the replacement albedo, including mirrored
// charts and authored transforms. Terrain is deliberately restrained and matte.
Q01WoodDetail q01TerrainUvDetail(vec3 normal,vec2 uv){
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    vec3 t,b;
    if(!detailTangentFrame(normal,dx,dy,t,b))return Q01WoodDetail(normal,0.90,0.0);
    vec3 surface=textureGrad(tex2,uv,dx,dy).rgb;
    vec2 size=vec2(textureSize(tex2,0));
    float footprint=max(length(dx*size),length(dy*size));
    float stable=1.0-smoothstep(6.0,32.0,footprint);
    // Soil is matte, but its shallow grain must still catch low-angle light.
    vec2 slope=woodNormalSlope(surface.rg)*(2.35*p4_normal_map.x*stable);
    return Q01WoodDetail(normalize(normal+t*slope.x+b*slope.y),mix(0.90,clamp(surface.b,0.70,1.0),stable),1.0);
}

// Audited stone replacement in the original texture chart. The optional
// projected contribution below follows the same coordinates as the color.
Q01WoodDetail q01StoneUvDetail(vec3 normal,vec2 uv){
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    vec3 t,b;
    if(!detailTangentFrame(normal,dx,dy,t,b))return Q01WoodDetail(normal,0.85,0.0);
    vec3 surface=textureGrad(tex2,uv,dx,dy).rgb;
    vec2 size=vec2(textureSize(tex2,0));
    float footprint=max(length(dx*size),length(dy*size));
    float stable=1.0-smoothstep(4.0,24.0,footprint);
    vec2 slope=woodNormalSlope(surface.rg)*(p4_normal_map.x*stable);
    return Q01WoodDetail(normalize(normal+t*slope.x+b*slope.y),mix(0.85,clamp(surface.b,0.55,1.0),stable),1.0);
}

Q01WoodDetail q01ProjectedStoneDetail(vec3 normal,RockProjection p){
    vec3 sx=texture(tex2,p.x).rgb,sy=texture(tex2,p.y).rgb,sz=texture(tex2,p.z).rgb;
    vec2 x=woodNormalSlope(sx.rg),y=woodNormalSlope(sy.rg),z=woodNormalSlope(sz.rg);
    // Match projectRockNormal's axis orientation and weights exactly. Blue is
    // linear roughness, never the Z component of the packed normal.
    vec3 perturb=vec3(0.0,x.y,x.x)*p.weights.x+
                 vec3(y.x,0.0,y.y)*p.weights.y+
                 vec3(z.x,z.y,0.0)*p.weights.z;
    perturb-=normal*dot(perturb,normal);
    float roughness=dot(vec3(sx.b,sy.b,sz.b),p.weights);
    return Q01WoodDetail(normalize(normal+perturb*p4_normal_map.x),clamp(roughness,0.55,1.0),1.0);
}

// Generic foliage uses the stock coverage and two-sided vegetation response.
// Only covered interiors receive this RG tangent tilt; B is linear roughness.
Q01WoodDetail q01PackedFoliageDetail(vec3 normal,vec2 uv,float coverage,bool masked){
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    vec3 t,b;
    if(!detailTangentFrame(normal,dx,dy,t,b))return Q01WoodDetail(normal,0.85,0.0);
    vec4 sampleValue=textureGrad(tex2,uv,dx,dy);
    vec2 size=vec2(textureSize(tex2,0));
    float footprint=max(length(dx*size),length(dy*size));
    float stable=(1.0-smoothstep(masked?6.0:4.0,masked?32.0:24.0,footprint))
                *smoothstep(0.15,0.85,coverage);
    vec2 encoded=sampleValue.rg;
    if(masked){
        // This atlas has an independent authored cutout; A is only a
        // relief/roughness mask. Keep its zero-weight borders unlit by detail.
        stable*=sampleValue.a;
        encoded+=vec2(0.5-128.0/255.0);
    }
    // Here the atlas already contains a restrained CHORD normal. Restore
    // useful near-field relief without changing the solid/interior mask.
    vec2 slope=woodNormalSlope(encoded)*((masked?3.2:0.7)*p4_normal_map.x*stable);
    float roughness=clamp(sampleValue.b,0.6,1.0);
    return Q01WoodDetail(normalize(normal+t*slope.x+b*slope.y),
                         masked?roughness:mix(0.85,roughness,stable),stable);
}
float q01PackedFoliageReflection(vec3 normal,vec3 view,vec3 light,float incident,float roughness){
    vec3 halfway=view+light;
    halfway*=inversesqrt(max(dot(halfway,halfway),1.0e-8));
    float exponent=mix(20.0,3.0,roughness);
    return 0.012*pow(abs(dot(normal,halfway)),exponent)*abs(incident);
}

// Mixed prop atlas: one neutral dielectric model in its original chart.
// Offline packed maps should use neutral XY and high B on non-PBR regions.
Q01WoodDetail q01PackedPropDetail(vec3 normal,vec2 uv){
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    vec3 t,b;
    if(!detailTangentFrame(normal,dx,dy,t,b))return Q01WoodDetail(normal,0.88,0.0);
    vec3 surface=textureGrad(tex2,uv,dx,dy).rgb;
    vec2 size=vec2(textureSize(tex2,0));
    float footprint=max(length(dx*size),length(dy*size));
    float stable=1.0-smoothstep(4.0,24.0,footprint);
    vec2 slope=woodNormalSlope(surface.rg)*(p4_normal_map.x*stable);
    return Q01WoodDetail(normalize(normal+t*slope.x+b*slope.y),mix(0.88,clamp(surface.b,0.55,1.0),stable),1.0);
}

// Low dielectric soil response; roughness controls a broad, subdued lobe.
// This is deliberately independent of the wood and bark response.
float q01TerrainReflection(vec3 normal,vec3 view,vec3 light,float incident,float roughness){
    vec3 halfVector=view+light;
    halfVector*=inversesqrt(max(dot(halfVector,halfVector),1.0e-8));
    float exponent=mix(24.0,3.0,clamp(roughness,0.0,1.0));
    return 0.018*pow(max(dot(normal,halfVector),0.0),exponent)*incident;
}

float q01WoodReflection(vec3 normal,vec3 view,vec3 light,float incident,float roughness){
    float facing=max(dot(normal,view),0.0);
    if(facing<=0.0||incident<=0.0)return 0.0;
    vec3 halfway=view+light;
    halfway*=inversesqrt(max(dot(halfway,halfway),1.0e-8));
    float nh=clamp(dot(normal,halfway),0.0,1.0);
    float vh=clamp(dot(view,halfway),0.0,1.0);
    float a=roughness*roughness,a2=a*a;
    float denominator=1.0+(a2-1.0)*nh*nh;
    float lobe=a2/denominator;
    lobe*=lobe; // GGX distribution normalized to a bounded peak.
    float masking=2.0*facing/(facing+sqrt(a2+(1.0-a2)*facing*facing));
    float fresnel=0.04+0.12*pow(1.0-vh,5.0);
    return min(0.077,(0.035+0.62*fresnel)*masking*lobe*incident);
}
#endif
)"
