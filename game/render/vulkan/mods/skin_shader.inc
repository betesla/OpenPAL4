constexpr char materialVertex[]=R"glsl(#version 450
layout(location=0) in vec3 position;
layout(location=1) in vec2 texcoord;
layout(location=2) in vec4 tint;
layout(location=3) in vec2 lens;
layout(location=4) in vec4 normal;
layout(push_constant) uniform Transform {mat4 mvp;} pc;
layout(location=0) out vec3 world;
layout(location=1) out vec2 uv;
layout(location=2) out vec4 color;
layout(location=3) out vec2 lensUV;
layout(location=4) out vec3 worldNormal;
void main(){
    gl_Position=pc.mvp*vec4(position,1.0);
    world=position;uv=texcoord;color=tint;lensUV=lens;worldNormal=normal.xyz;
}
)glsl";
constexpr char materialFragment[]=R"glsl(#version 450
layout(location=0) in vec3 world;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 color;
layout(location=3) in vec2 lensUV;
layout(location=4) in vec3 worldNormal;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D diffuse;
layout(set=1,binding=0) uniform sampler2D field;
layout(set=2,binding=0) uniform sampler2D zones;
layout(set=3,binding=0) uniform sampler2D detail;
layout(push_constant) uniform Material {
    layout(offset=64) vec3 eye;
    uint flags;
    uvec4 param;
    uvec4 optics;
    vec4 fog;
} pc;
const float pi=3.14159265;
bool has(uint flag){return (pc.flags&flag)!=0u;}
vec3 unitOr(vec3 v,vec3 fallback){
    float d=dot(v,v);return d>1.e-16?v*inversesqrt(d):fallback;
}
float sat(float f){return clamp(f,0.0,1.0);}
vec3 decodeColor(vec3 c){
    return mix(c/12.92,pow((c+0.055)/1.055,vec3(2.4)),greaterThan(c,vec3(.04045)));
}
vec3 encodeColor(vec3 c){
    c=max(c,vec3(0));
    return mix(c*12.92,1.055*pow(c,vec3(1.0/2.4))-.055,greaterThan(c,vec3(.0031308)));
}
float visibility(){
    uint mode=pc.flags>>8u;
    float z=mode>=8u?1.0/gl_FragCoord.w:gl_FragCoord.z;
    mode&=7u;
    if(mode==1u)return sat(pc.fog.z);
    if(mode==2u)return sat(exp(-pc.fog.y*z));
    if(mode==3u){float f=pc.fog.y*z;return sat(exp(-f*f));}
    if(mode==4u && pc.fog.y!=pc.fog.z)return sat((pc.fog.z-z)/(pc.fog.z-pc.fog.y));
    return 1.0;
}
// Cotangent frame from the deformed positions, including mirrored islands.
mat3 frame(vec3 n,vec2 coord){
    vec3 dx=dFdx(world),dy=dFdy(world);
    vec2 du=dFdx(coord),dv=dFdy(coord);
    vec3 a=cross(dy,n),b=cross(n,dx);
    if(dot(dx,a)<0.0){a=-a;b=-b;}
    vec3 fallback=unitOr(cross(abs(n.y)<.98?vec3(0,1,0):vec3(1,0,0),n),vec3(1,0,0));
    vec3 t=unitOr(a*du.x+b*dv.x,fallback);
    vec3 v=cross(n,t);
    return mat3(t,dot(a*du.y+b*dv.y,v)<0.0?-v:v,n);
}
vec3 ggx(vec3 n,vec3 l,vec3 v,float rough,vec3 f0){
    vec3 h=unitOr(l+v,n);
    float nv=max(dot(n,v),.001),nl=sat(dot(n,l)),nh=sat(dot(n,h));
    float aa=max(.002,rough*rough);aa*=aa;
    float k=nh*nh*(aa-1.0)+1.0;
    float D=aa/max(pi*k*k,1.e-9);
    float G=.5/max(.001,nl*sqrt(nv*nv*(1.0-aa)+aa)+nv*sqrt(nl*nl*(1.0-aa)+aa));
    vec3 F=mix(f0,vec3(1),pow(1.0-sat(dot(v,h)),5.0));
    return min(vec3(3),nl*D*G*F);
}
// Anisotropic GGX for woven material; bitangent follows the UV warp.
vec3 threadLight(vec3 n,vec3 l,vec3 v,vec3 bitangent,float rough,vec3 f0){
    vec3 h=unitOr(v+l,n);
    vec3 t=unitOr(cross(bitangent,n),vec3(1,0,0)),b=cross(n,t);
    float ax=max(.055,rough*rough*1.7),ay=max(.024,rough*rough*.52);
    vec3 stretch=vec3(dot(h,t)/ax,dot(h,b)/ay,dot(h,n));
    float a=dot(stretch,stretch);
    float D=1.0/max(pi*ax*ay*a*a,1.e-6);
    float nv=max(.001,dot(n,v)),nl=sat(dot(n,l));
    float lv=length(vec3(ax*dot(t,v),ay*dot(b,v),nv));
    float ll=length(vec3(ax*dot(t,l),ay*dot(b,l),nl));
    float G=.5/max(nl*lv+nv*ll,.001);
    return min(vec3(3),D*G*nl*mix(f0,vec3(1),pow(1.0-sat(dot(v,h)),5.0)));
}
void main(){
    uint kind=pc.flags&3u;
    vec4 p=unpackUnorm4x8(pc.param.x); // mix, roughness, metal, sheen
    vec4 q=unpackUnorm4x8(pc.param.y); // normal/4, knit/2, density/8, nacre/2
    vec4 r=unpackUnorm4x8(pc.param.z); // gilt/2, studio/4, coat/2, scatter
    vec4 s=unpackUnorm4x8(pc.param.w); // ior, depth, wetness, occlusion
    q.yw*=2.0;r.xz*=2.0;
    vec4 base=texture(diffuse,uv)*color*unpackUnorm4x8(pc.optics.z);
    vec3 albedo=decodeColor(max(base.rgb,vec3(0)));
    vec3 v=unitOr(has(16u)?pc.eye-world:-pc.eye,vec3(0,0,1));
    vec3 face=unitOr(cross(dFdx(world),dFdy(world)),v);
    vec3 n=unitOr(worldNormal,face);
    if(dot(n,v)<0.0)n=-n;
    mat3 tbn=frame(n,kind==2u?lensUV:uv);
    // A camera-relative studio key, independent of the optional, additional
    // world sunlight and point-light passes.
    vec3 right=unitOr(cross(vec3(0,1,0),v),vec3(1,0,0));
    vec3 l=unitOr(v+.64*cross(v,right)-.45*right,v);
    vec3 h=unitOr(l+v,v);
    vec3 value;
    if(kind==2u){
        vec2 center=unpackUnorm2x16(pc.optics.x);
        vec2 aperture=unpackUnorm2x16(pc.optics.y);
        float ior=1.0+s.x*1.5;
        vec3 refracted=refract(-v,n,1.0/ior);
        vec2 offset=lensUV-center+vec2(dot(refracted,tbn[0]),dot(refracted,tbn[1]))*s.y;
        float d=length(offset);
        vec2 coord=clamp(.5+.5*offset/max(.001,aperture.x),.001,.999);
        vec3 pigment=decodeColor(texture(field,coord).rgb);
        pigment*=mix(.025,1.0,smoothstep(aperture.y,aperture.y+.015,d));
        vec3 internal=mix(pigment,albedo, smoothstep(aperture.x,aperture.x+.016,d));
        float lid=has(8u)?texture(detail,clamp(lensUV,.001,.999)).r:smoothstep(.04,.52,lensUV.y);
        float f=(ior-1.0)/(ior+1.0);
        value=internal*(1.0-s.w*(1.0-lid))+s.z*ggx(n,l,v,.13,vec3(f*f));
    }else{
        vec4 m=texture(field,uv);
        vec3 z=has(4u)?texture(zones,uv).rgb:vec3(0);
        vec2 xy=m.rg*2.0-1.0;
        float rough=clamp(m.b+(p.y-.5)*.6,.07,1.0);
        float metallic=clamp(p.z+(kind==3u?0.0:m.a)+r.x*z.g,0.0,1.0);
        if(kind!=3u){
            vec3 bump=vec3(xy*(4.0*q.x),sqrt(max(.001,1.0-dot(xy,xy))));
            n=unitOr(tbn*bump,n);
        }
        float nl=sat(dot(n,l)),nv=sat(dot(n,v));
        float rim=pow(1.0-nv,3.0);
        vec3 f0=mix(vec3(.035),albedo,metallic);
        vec3 spec=ggx(n,l,v,rough,f0);
        float grain=has(8u)?texture(detail,uv).r:.5;
        float key=r.y*4.0;
        if(kind==0u){
            // Local wrapped diffuse and chromatic grazing scatter. Not a
            // screen-space diffusion buffer or optical thickness estimate.
            float wrap=r.w*.65;
            float skinLight=sat((dot(n,l)+wrap)/(1.0+wrap));
            value=albedo*(.46+key*skinLight*.62)*(1.0+(grain-.5)*.28);
            value+=albedo*vec3(.23,.07,.045)*(skinLight-nl+rim*.4)*r.w;
            value+=spec*key*(.5+.5*s.z);
        }else if(kind==3u){
            vec3 fiber=unitOr(tbn*vec3(xy,(m.a-.5)*.52),tbn[0]);
            float th=dot(fiber,h);
            float streak=pow(sqrt(sat(1.0-th*th)),mix(92.0,8.0,rough));
            value=albedo*(.48+.55*nl)+key*p.w*streak*(.12+.65*grain)*(.16+albedo);
        }else{
            float metalBand=sat(r.x*z.g), pearl=q.w*z.r;
            vec3 dye=mix(albedo,albedo*vec3(1.16,.95,.67),metalBand);
            if(q.y>0.0){
                float path=q.z*8.0/max(.22,nv);
                float coverage=1.0-exp(-.8*path);
                spec=mix(spec,threadLight(n,l,v,tbn[1],rough,f0)*coverage*q.y,sat(q.y));
                dye*=mix(vec3(1),pow(max(dye,vec3(.002)),vec3(.22*path)),sat(q.y));
            }
            value=dye*((.46+.58*nl)*(1.0-.58*metallic)*(1.0+.3*(grain-.5)));
            value+=key*(spec+p.w*rim*(.08+dye)*(1.0+z.b));
            value+=pearl*rim*(.22+.14*cos(10.0*nv+vec3(0,2,4)));
            value+=ggx(n,l,v,.18,vec3(.04))*key*max(r.z,z.b*.5);
        }
    }
    if(pc.fog.x>=0.0 && (base.a<=0.0 || ((base.a<pc.fog.x)!=has(64u))))discard;
    vec3 result=mix(base.rgb,has(32u)?value:encodeColor(value),p.x);
    outColor=vec4(mix(unpackUnorm4x8(pc.optics.w).rgb,result,visibility()),base.a);
}
)glsl";
