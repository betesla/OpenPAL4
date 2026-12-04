R"(
#ifndef GL2
float q01MountainHash(vec3 cell){
    vec3 h=fract(cell*vec3(.1031,.1030,.0973));
    h+=dot(h,h.yxz+33.33);
    return fract((h.x+h.y)*h.z);
}

// Continuous value and analytic gradient of a smooth 3D lattice. The field
// follows world position across triangulation and texture seams.
vec4 q01MountainField(vec3 position){
    vec3 cell=floor(position),f=fract(position);
    vec3 s=f*f*(3.0-2.0*f),ds=6.0*f*(1.0-f);
    float a=q01MountainHash(cell);
    float b=q01MountainHash(cell+vec3(1,0,0));
    float c=q01MountainHash(cell+vec3(0,1,0));
    float d=q01MountainHash(cell+vec3(1,1,0));
    float e=q01MountainHash(cell+vec3(0,0,1));
    float g=q01MountainHash(cell+vec3(1,0,1));
    float h=q01MountainHash(cell+vec3(0,1,1));
    float i=q01MountainHash(cell+vec3(1,1,1));
    float farXY=mix(mix(e,g,s.x),mix(h,i,s.x),s.y);
    float nearXY=mix(mix(a,b,s.x),mix(c,d,s.x),s.y);
    vec3 gradient=vec3(mix(mix(b-a,d-c,s.y),mix(g-e,i-h,s.y),s.z),
                       mix(mix(c-a,d-b,s.x),mix(h-e,i-g,s.x),s.z),
                       farXY-nearXY)*ds;
    return vec4(gradient,mix(nearXY,farXY,s.z));
}

float q01MountainMask(vec3 normal){
    float distance=length(p4_toEye);
    float farFace=smoothstep(500.0,1050.0,distance);
    return farFace*(1.0-smoothstep(.57,.86,abs(normal.y)));
}

// The broad field represents weathered shelves; the finer field breaks up
// perfectly flat lighting within those shelves. Neither adds new geometry.
vec3 q01MountainNormal(vec3 normal){
    vec3 p=p4_worldPosition;
    vec3 broad=vec3(p.x+p.z*.37,p.y*1.42,p.z-p.x*.24)/155.0;
    vec3 fine=(p+vec3(41.0,64.0,97.0))/39.0;
    float footprint=max(length(dFdx(p)),length(dFdy(p)));
    float fineMask=1.0-smoothstep(4.0,19.0,footprint);
    float mask=q01MountainMask(normal);
    if(mask<=0.0)return normal;
    vec3 b=q01MountainField(broad).xyz;
    vec3 macro=vec3(b.x-.24*b.z,1.42*b.y,.37*b.x+b.z);
    vec3 micro=q01MountainField(fine).xyz*fineMask;
    vec3 bend=.68*macro+.22*micro;
    bend-=normal*dot(bend,normal);
    return normalize(normal-bend*mask);
}

vec3 q01MountainAlbedo(vec3 base,vec3 normal){
    float mask=q01MountainMask(normal);
    if(mask<=0.0)return base;
    vec3 p=p4_worldPosition;
    vec3 cells=vec3(p.x+p.z*.37,p.y*1.42,p.z-p.x*.24)/155.0;
    float strata=q01MountainField(cells).w;
    float broad=q01MountainField(p/310.0+vec3(9.2,5.1,13.7)).w;
    float luma=dot(base,vec3(.2126,.7152,.0722));
    // Leave the original detail intact. Shift overly green shadowed areas
    // toward neutral stone, with moderate neighboring moss variation.
    float moss=smoothstep(.21,.76,.63*broad+.37*strata+.16*normal.y);
    float green=smoothstep(.005,.13,base.g-max(base.r,base.b));
    vec3 neutralRock=vec3(luma)*vec3(1.10,1.04,.93);
    vec3 color=mix(base,neutralRock,(.28+.30*green)*(1.0-moss));
    color*=mix(vec3(.81,.87,.95),vec3(1.23,1.17,1.08),strata);
    color*=.93+.23*broad;
    return mix(base,color,mask);
}

vec3 q01CanopyColor(vec3 base,float distance){
    float scale=smoothstep(155.0,720.0,distance);
    vec3 p=p4_worldPosition;
    float canopy=q01MountainField((p+vec3(37.0,80.0,11.0))/104.0).w;
    float green=smoothstep(.01,.15,base.g-min(base.r,base.b));
    // Keep individual leaf veins, but turn the blue-green tint back toward
    // warmer leaf tips where the card belongs to a brighter canopy cluster.
    vec3 warm=base*vec3(1.14,1.02,.87);
    float luma=dot(base,vec3(.2126,.7152,.0722));
    vec3 graded=mix(warm,vec3(luma)*vec3(.88,1.05,.87),.20+.13*scale);
    graded*=mix(.84,1.23,canopy);
    return mix(base,graded,green*(.25+.63*scale));
}
#endif
)"
