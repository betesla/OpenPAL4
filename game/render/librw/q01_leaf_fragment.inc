R"(
#if !defined(GL2) && (!defined(GL_ES) || __VERSION__ >= 300)
uniform vec4 p4_q01_leaf; // specialized shading, canopy exposure, orientation atlas, opaque cutout
uniform sampler2D p4_q01_leaf_detail;
uniform bool p4_q01_leaf_detail_enabled;

struct Q01LeafOptics {
    float diffuse,reflection;
    vec3 transmission,ambientScale;
};

float leafGreenExcess(vec3 albedo){
    return albedo.g-max(albedo.r,albedo.b);
}

float leafLuma(vec3 albedo){
    return dot(albedo,vec3(0.2126,0.7152,0.0722));
}

float leafTissue(vec3 albedo){
    return smoothstep(0.075,0.29,leafGreenExcess(albedo)/max(leafLuma(albedo),0.11));
}

vec3 q01LeafNaturalGreen(vec3 shaded,vec4 albedo){
    // The original foliage leans greener than the new atlas. Move some of
    // the yellow component into green at constant luma, after light transport
    // and before neutral reflection. Do not tint stems or transparent fringes.
    float blade=leafTissue(albedo.rgb)*smoothstep(0.24,0.84,albedo.a);
    float redShift=0.35*max(shaded.r-shaded.b,0.0)*blade;
    float blueShift=min(shaded.b,0.16*redShift);
    float greenShift=(0.2126*redShift+0.0722*blueShift)/0.7152;
    return shaded+vec3(-redShift,greenShift,-blueShift);
}

bool leafTangentAxes(vec3 normal,vec2 du,vec2 dv,vec3 wx,vec3 wy,out vec3 t,out vec3 b){
    float determinant=du.x*dv.y-du.y*dv.x;
    t=(wx*dv.y-wy*du.y)*sign(determinant);
    b=(wy*du.x-wx*dv.x)*sign(determinant);
    t-=normal*dot(t,normal);
    float t2=dot(t,t);
    if(t2<1.0e-12||abs(determinant)<1.0e-12)return false;
    t*=inversesqrt(t2);
    vec3 crossT=cross(normal,t);
    b=crossT*(dot(crossT,b)<0.0?-1.0:1.0);
    return true;
}

vec3 leafAtlasNormal(vec3 normal,vec2 uv,float albedoCoverage){
    vec2 size=vec2(textureSize(tex2,0));
    vec2 du=dFdx(uv),dv=dFdy(uv);
    vec3 wx=dFdx(p4_worldPosition),wy=dFdy(p4_worldPosition);
    float footprint=max(length(du*size),length(dv*size));
    float stable=1.0-smoothstep(7.0,22.0,footprint);
    if(stable<=0.0||albedoCoverage<=0.14)return normal;
    vec4 atlasSample=textureGrad(tex2,uv,du,dv);
    float amount=smoothstep(0.12,0.82,atlasSample.a)*smoothstep(0.14,0.80,albedoCoverage)*stable;
    if(amount<=0.0)return normal;
    vec3 t,b;
    if(!leafTangentAxes(normal,du,dv,wx,wy,t,b))return normal;

    // Both sides of the original duplicated quad share UV axes. Build one
    // canonical tilted surface, then align its sign to the original side;
    // simply flipping N alone would apply a different tilt on the reverse.
    vec3 canonical=cross(t,b);
    float sheetSide=dot(canonical,normal)<0.0?-1.0:1.0;
    vec3 local=atlasSample.rgb*2.0-1.0;
    // Give each fitted blade enough tilt to show both a lit rib and a
    // shaded flank. The mask and footprint still remove fringe and mip noise.
    local.xy*=1.95;
    local.z=max(local.z,0.22);
    vec3 authored=normalize(t*local.x+b*local.y+canonical*local.z)*sheetSide;
    return normalize(mix(normal,authored,amount));
}

vec3 leafInteriorNormal(vec3 normal,vec2 uv,vec4 albedo,float tissue){
    // A small albedo-gradient proxy on fully covered pixels, not a normal
    // map. Ignore silhouettes and minified texturing instead of embossing
    // alpha edges or creating unstable gaps around the cards.
    vec2 size=vec2(textureSize(tex0,0));
    vec2 du=dFdx(uv),dv=dFdy(uv);
    vec3 wx=dFdx(p4_worldPosition),wy=dFdy(p4_worldPosition);
    float footprint=max(length(du*size),length(dv*size));
    float stable=1.0-smoothstep(2.0,5.5,footprint);
    if(albedo.a<0.83||stable<=0.0||tissue<0.20)return normal;
    vec2 stepSize=1.45/max(size,vec2(1.0));
    vec4 left=textureGrad(tex0,uv-vec2(stepSize.x,0.0),du,dv);
    vec4 right=textureGrad(tex0,uv+vec2(stepSize.x,0.0),du,dv);
    vec4 down=textureGrad(tex0,uv-vec2(0.0,stepSize.y),du,dv);
    vec4 up=textureGrad(tex0,uv+vec2(0.0,stepSize.y),du,dv);
    float coverage=min(albedo.a,min(min(left.a,right.a),min(down.a,up.a)));
    float interior=smoothstep(0.83,0.98,coverage);
    if(interior<=0.0)return normal;
    vec2 slope=vec2(leafLuma(left.rgb)-leafLuma(right.rgb),leafLuma(down.rgb)-leafLuma(up.rgb));
    slope=clamp(slope*1.55,vec2(-0.11),vec2(0.11))*interior*stable*tissue;

    vec3 t,b;
    if(!leafTangentAxes(normal,du,dv,wx,wy,t,b))return normal;
    return normalize(normal+t*slope.x+b*slope.y);
}

Q01LeafOptics q01LeafOptics(vec4 albedo,vec2 uv,vec3 normal,vec3 light,vec3 view){
    // Green pigment distinguishes the thin lamina from less saturated ribs
    // and brown petioles. This is an optical proxy, not extra alpha coverage.
    float luma=leafLuma(albedo.rgb);
    float tissue=leafTissue(albedo.rgb);
    float denseTissue=1.0-smoothstep(0.11,0.39,luma);
    float solid=smoothstep(0.24,0.84,albedo.a);
    float exposed=smoothstep(0.14,0.87,p4_q01_leaf.y);
    bool oriented=p4_q01_leaf.z>0.5;
    vec3 detail=oriented?leafAtlasNormal(normal,uv,albedo.a):leafInteriorNormal(normal,uv,albedo,tissue);
    // Preserve the orientation atlas as the transport frame. Matched CHORD
    // microdetail only perturbs the visible surface within its own A weight.
    vec3 transportNormal=oriented?detail:normal;
    float packedRoughness=0.0,packedWeight=0.0;
    if(p4_q01_leaf_detail_enabled){
        vec2 du=dFdx(uv),dv=dFdy(uv);
        vec2 size=vec2(textureSize(p4_q01_leaf_detail,0));
        float footprint=max(length(du*size),length(dv*size));
        vec4 sampleValue=textureGrad(p4_q01_leaf_detail,uv,du,dv);
        packedWeight=sampleValue.a*solid*(1.0-smoothstep(4.0,24.0,footprint));
        vec3 t,b;
        if(packedWeight>0.0 && leafTangentAxes(detail,du,dv,dFdx(p4_worldPosition),dFdy(p4_worldPosition),t,b)){
            vec2 xy=(sampleValue.rg-vec2(128.0/255.0))*2.0;
            float z=sqrt(max(1.0-dot(xy,xy),0.16));
            detail=normalize(detail+(t*xy.x+b*xy.y)*(0.28*packedWeight/z));
            packedRoughness=clamp(sampleValue.b,0.60,1.0);
        }else packedWeight=0.0;
    }
    float eyeSide=dot(transportNormal,view);
    // Blend sides across only the grazing band. A tilted leaf then changes
    // from reflectance to transmission without a hard stripe inside its atlas.
    float frontShare=smoothstep(-0.18,0.18,eyeSide);
    float lightSide=dot(transportNormal,light);
    float frontLight=max(lightSide,0.0),backLight=max(-lightSide,0.0);
    float incident=mix(backLight,frontLight,frontShare);
    float opposite=mix(frontLight,backLight,frontShare);
    float facing=clamp(abs(dot(detail,view)),0.0,1.0);
    float detailLight=dot(detail,light);
    float frontDiffuse=mix(max(-detailLight,0.0),max(detailLight,0.0),frontShare);
    float softTerminator=frontDiffuse*(0.62+0.38*smoothstep(0.04,0.83,frontDiffuse));
    float diffuse=mix(0.77,1.26,exposed)*softTerminator;

    // A broad, bounded dielectric lobe on the visible lit side only.
    vec3 halfway=light+view;
    halfway*=inversesqrt(max(dot(halfway,halfway),1.0e-8));
    float signedHalf=dot(detail,halfway);
    float nh=clamp(mix(max(-signedHalf,0.0),max(signedHalf,0.0),frontShare),0.0,1.0);
    float vh=clamp(dot(view,halfway),0.0,1.0);
    float roughness=mix(mix(0.83,0.64,tissue),packedRoughness,0.45*packedWeight);
    float rough4=roughness*roughness*roughness*roughness;
    float lobe=rough4/(1.0+(rough4-1.0)*nh*nh);
    lobe=mix(lobe*lobe,pow(nh,4.0),0.34);
    float masking=2.0*facing/(facing+sqrt(rough4+(1.0-rough4)*facing*facing));
    float fresnel=0.035+0.12*pow(1.0-vh,5.0);
    float reflection=min(0.048,incident*masking*lobe*fresnel*mix(0.58,1.24,exposed)*solid);

    // A compact Beer-style approximation through a thin plate, not an
    // emissive tint. L and V point toward light and eye respectively.
    float forward=pow(max(dot(-light,view),0.0),3.0);
    float backWrap=sqrt(opposite)*smoothstep(0.012,0.28,opposite);
    float opticalDepth=mix(4.10,0.21+0.58*denseTissue,tissue);
    // Scattered light exits across a broader angle than the direct light.
    // Nothing is added at zero opposite incidence or through the alpha fringe.
    float path=0.44+0.56*sqrt(opposite);
    vec3 absorption=vec3(0.89,0.66,1.56)*opticalDepth/path;
    vec3 transmission=exp(-absorption)*backWrap*(0.67+0.45*forward)
                     *mix(0.61,1.44,exposed)*(0.75+0.25*facing)*solid;

    // The actual sky and geometry visibility are still applied by the shared
    // light path. This accounts only for unmodeled leaflet overlap per card.
    float canopy=mix(0.81,1.18,exposed);
    float skyFacing=0.5+0.5*detail.y*(2.0*frontShare-1.0);
    vec3 leafFill=mix(vec3(0.87,0.93,0.82),vec3(1.11,1.16,1.19),skyFacing);
    vec3 ambientScale=canopy*mix(vec3(0.97),leafFill,tissue);
    return Q01LeafOptics(diffuse,reflection,transmission,ambientScale);
}
#endif
)"
