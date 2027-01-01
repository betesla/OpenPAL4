#include "render/vulkan/mods/directional_shader.h"
#include <shaderc/shaderc.hpp>
#include <spirv-tools/libspirv.h>
#include <stdexcept>
#include <string>

namespace pal4::vkmods {
namespace {
#include "render/vulkan/mods/skin_shader.inc"
constexpr char vertex[]=R"glsl(#version 450
layout(location=0) in vec3 in_position;
layout(location=0) out vec3 world;
#if defined(BOUNCE) || defined(POINTS)
layout(location=1) in vec2 in_uv;
layout(location=2) in vec4 in_color;
layout(location=1) out vec2 receiverUv;
layout(location=2) out vec3 receiverTint;
layout(push_constant) uniform Transform {mat4 mvp;vec4 tint;} transform;
#else
layout(push_constant) uniform Transform {mat4 mvp;} transform;
#endif
void main(){
    gl_Position=transform.mvp*vec4(in_position,1.0);
    world=in_position;
#if defined(BOUNCE) || defined(POINTS)
    receiverUv=in_uv;
    receiverTint=in_color.rgb*transform.tint.rgb;
#endif
}
)glsl";
constexpr char fragment[]=R"glsl(#version 460
#ifdef USE_QUERY
#extension GL_EXT_ray_query : require
layout(set=2,binding=1) uniform accelerationStructureEXT scene;
#endif
layout(early_fragment_tests) in;
layout(location=0) in vec3 world;
layout(location=0) out vec4 gain;
layout(push_constant) uniform Fog {
    layout(offset=84) float receiverKind;
    layout(offset=88) float start;
    layout(offset=92) float end;
    layout(offset=96) float density;
    layout(offset=100) float factor;
    layout(offset=116) int mode;
} fog;
layout(set=2,binding=0,std430)
#ifndef AUDIT
readonly
#endif
buffer Sun {
    vec4 vectorStrength;
    vec4 tintShadow;
    vec4 biasRange;
    uint fragments;
    uint queries;
    uint hits;
    uint dynamicHits;
    uint actorHits;
#ifdef POINTS
    layout(offset=80) vec4 eye;
    layout(offset=160) vec4 posRadius[4];
    vec4 rgbPower[4];
    vec4 penumbra[4];
    uint pointRays;
    uint pointHits;
    uint pointMovingHits;
    uint pointPartial;
#endif
#ifdef BOUNCE
    vec4 eye;
    vec4 bounce;
    vec4 sky;
    uint reflectionQueries;
    uint reflectionHits;
    uint indirectQueries;
    uint indirectHits;
    uint visibilityQueries;
    uint obstructions;
    uint litReflections;
    uint litIndirect;
    layout(offset=160) vec4 posRadius[4];
    vec4 rgbPower[4];
    vec4 penumbra[4];
    uint pointRays;
    uint pointHits;
    uint pointMovingHits;
    uint pointPartial;
    layout(offset=368) uint skinSamples;
    uint objectSamples;
    uint softHits;
    uint hullCount;
    layout(offset=384) vec4 hulls[16];
#endif
#ifndef BOUNCE
    layout(offset=368) uint skinSamples;
    uint objectSamples;
    uint softHits;
    uint hullCount;
    layout(offset=384) vec4 hulls[16];
#endif
#ifndef USE_QUERY
    layout(offset=640) uvec4 exactInfo;
    layout(offset=656) uvec4 exactRanges[8];
    layout(offset=784) vec4 exactVertices[384];
#ifdef AUDIT
    layout(offset=6928) uint exactPerHull[8];
#endif
#elif defined(AUDIT)
    layout(offset=784) uint captureEnabled;
    uint captureCount;
    uint captureOverflow;
    layout(offset=800) uint captureRanges[512];
    layout(offset=2848) uint captureBins[];
#endif
} light;

#if defined(USE_QUERY) && defined(AUDIT)
// Query+audit only. Within an explicit capture the host validates the
// continuous motion BLAS partition before upload. Find the first exclusive
// end > primitive index; missing identity still occupies its whole interval.
void auditPrimitive(uint lane, uint instanceId, uint prim) {
    const uint maximum = 512u;
    const uint stride = maximum + 2u;
    uint n = light.captureCount;
    if(n > maximum || lane >= 4u || uint(light.captureBins.length()) < 4u*stride){
        atomicOr(light.captureOverflow,2u);
        return;
    }
    uint bin = instanceId == 0u ? maximum : maximum+1u;
    if(instanceId == 1u){
        uint lo=0u, hi=n;
        while(lo<hi){
            uint mid=(lo+hi)>>1u;
            if((light.captureRanges[mid]>>1u)<=prim)lo=mid+1u;
            else hi=mid;
        }
        if(lo<n && (light.captureRanges[lo]&1u)!=0u)bin=lo;
    }
    if(atomicAdd(light.captureBins[lane*stride+bin],1u)==0xffffffffu)
        atomicOr(light.captureOverflow,1u);
}
#endif

#ifndef BOUNCE
void countReceiver(){
#ifdef AUDIT
    if(fog.receiverKind==1.0)atomicAdd(light.skinSamples,1u);
    if(fog.receiverKind==2.0)atomicAdd(light.objectSamples,1u);
#endif
}
#endif // !BOUNCE: receiver counters
#ifndef USE_QUERY
// Analytic area falloff against posed world-space ellipsoids. No screen
// depth texture, acceleration structure, or simulated ray-query counters.
float proxyShadow(vec3 startAt,vec3 L,float distanceLimit,float angular){
    float occlusion=0.0;
    for(uint i=0u;i<min(light.hullCount,8u);++i){
        vec4 center=light.hulls[2u*i];
        vec4 scale=light.hulls[2u*i+1u];
        vec3 offset=(center.xyz-startAt)*scale.xyz;
        vec3 dir=L*scale.xyz;
        float along=dot(offset,dir)/max(dot(dir,dir),1.e-12);
        // Suppress acne on the receiving body while preserving contact
        // shadows on adjacent ground.
        if(fog.receiverKind>0.0 && dot(offset,offset)<1.8)continue;
        uvec2 span=light.exactRanges[i].xy;
        if(span.y>0u && span.x<=128u && span.y<=128u-span.x){
            // Slab bounds are only a broad phase. A full, opaque posed mesh
            // supplies the narrow phase; never claim its AABB as geometry.
            float lo=light.biasRange.x,hi=distanceLimit;
            for(int axis=0;axis<3;++axis){
                float halfExtent=1.0/scale[axis];
                if(abs(L[axis])<1.e-8){
                    if(abs(startAt[axis]-center[axis])>halfExtent)hi=-1.0;
                }else{
                    float a=(center[axis]-halfExtent-startAt[axis])/L[axis];
                    float b=(center[axis]+halfExtent-startAt[axis])/L[axis];
                    lo=max(lo,min(a,b));hi=min(hi,max(a,b));
                }
            }
            if(hi>=lo){
                bool hit=false;
                for(uint j=0u;j<span.y;++j){
                    uint base=(span.x+j)*3u;
                    vec3 p=light.exactVertices[base].xyz;
                    vec3 e1=light.exactVertices[base+1u].xyz-p;
                    vec3 e2=light.exactVertices[base+2u].xyz-p;
                    vec3 h=cross(L,e2);float det=dot(e1,h);
                    if(abs(det)<1.e-8)continue;
                    float inv=1.0/det;vec3 t=startAt-p;
                    float u=dot(t,h)*inv;if(u<0.0 || u>1.0)continue;
                    vec3 q=cross(t,e1);float v=dot(L,q)*inv;
                    if(v<0.0 || u+v>1.0)continue;
                    float d=dot(e2,q)*inv;
                    if(d>light.biasRange.x && d<distanceLimit){hit=true;break;}
                }
                if(hit){
                    occlusion=1.0;
#ifdef AUDIT
                    atomicAdd(light.exactInfo.y,1u);
                    atomicAdd(light.exactPerHull[i],1u);
#endif
                    break;
                }
            }
            continue;
        }
        if(along<=light.biasRange.x || along>=distanceLimit)continue;
        float reach=length(offset-along*dir);
        float blur=clamp(0.14+angular*along*scale.w,0.14,2.0);
        float weight=1.0-smoothstep(1.0-blur,1.0+blur,reach);
        occlusion=max(occlusion,center.w*weight/max(1.0,blur));
    }
#ifdef AUDIT
    if(occlusion>0.0)atomicAdd(light.softHits,1u);
#endif
    return occlusion;
}
#endif // !USE_QUERY

float fogVisibility(){
    int mode=fog.mode;
    if(mode<=0)return 1.0;
    float z=gl_FragCoord.z;
    if(mode>=8){mode-=8;z=1.0/gl_FragCoord.w;}
    if(mode==1)return clamp(fog.factor,0.0,1.0);
    if(mode==2)return clamp(exp(-fog.density*z),0.0,1.0);
    if(mode==3){float x=fog.density*z;return exp(-x*x);}
    if(mode==4 && fog.end!=fog.start)return clamp((fog.end-z)/(fog.end-fog.start),0.0,1.0);
    return 1.0;
}
)glsl"
#include "render/vulkan/mods/directional_bounce.inc"
#include "render/vulkan/mods/point_shader.inc"
R"glsl(
void main(){
#ifdef POINTS
    pointMain();
#elif defined(BOUNCE)
    bounceMain();
#else
    vec3 n=cross(dFdx(world),dFdy(world));
    float d=dot(n,n);
    if(!(d>1e-18)){gain=vec4(1.0);return;}
    n*=inversesqrt(d);
    vec3 L=normalize(light.vectorStrength.xyz);
    // BSP triangles may use either winding; shade the side facing the sun.
    if(dot(n,L)<0.0)n=-n;
    float cosine=clamp(dot(n,L),0.0,1.0);
    float amount=light.vectorStrength.w*fogVisibility();
    float visible=1.0;
#ifdef AUDIT
    if(amount>0.0)countReceiver();
    atomicAdd(light.fragments,1u);
#endif
#ifdef USE_QUERY
    if(cosine>0.0001 && amount>0.0 && light.tintShadow.w>0.0){
        float bias=light.biasRange.x;
        rayQueryEXT q;
        uint flags=gl_RayFlagsOpaqueEXT;
#ifndef AUDIT
        flags|=gl_RayFlagsTerminateOnFirstHitEXT;
#endif
        rayQueryInitializeEXT(q,scene,flags,0xffu,world+n*bias,bias,L,light.biasRange.y);
        while(rayQueryProceedEXT(q)){}
        bool hit=rayQueryGetIntersectionTypeEXT(q,true)==gl_RayQueryCommittedIntersectionTriangleEXT;
        if(hit)visible=1.0-light.tintShadow.w;
#ifdef AUDIT
        atomicAdd(light.queries,1u);
        if(hit){
            atomicAdd(light.hits,1u);
            uint instanceId=uint(rayQueryGetIntersectionInstanceCustomIndexEXT(q,true));
            uint prim=uint(rayQueryGetIntersectionPrimitiveIndexEXT(q,true));
            if(light.captureEnabled!=0u)auditPrimitive(0u,instanceId,prim);
            if(instanceId==1u){
                atomicAdd(light.dynamicHits,1u);
                if(prim<uint(light.biasRange.z))
                    atomicAdd(light.actorHits,1u);
            }
        }
#endif
    }
#else
    if(light.hullCount>0u && cosine>0.0001 && amount>0.0 && light.tintShadow.w>0.0)
        visible-=light.tintShadow.w*proxyShadow(world,L,light.biasRange.y,0.035);
#endif
    vec3 diffuse=clamp(light.tintShadow.rgb*(cosine*visible),0.0,1.0);
    gain=vec4(mix(vec3(1.0),diffuse,amount),1.0);
#endif
}
)glsl";
}
static DirectionalShaders CompileLight(bool query,bool audit,bool bounce,bool points,bool surface=false){
    shaderc::Compiler compiler;
    if(!compiler.IsValid())throw std::runtime_error("sun shader compiler unavailable");
    auto compile=[&](const char* src,shaderc_shader_kind stage){
        shaderc::CompileOptions opts;
        opts.SetTargetEnvironment(shaderc_target_env_vulkan,shaderc_env_version_vulkan_1_1);
        const bool trace=query && stage==shaderc_fragment_shader;
        if(trace){
            opts.SetTargetSpirv(shaderc_spirv_version_1_4);
            opts.AddMacroDefinition("USE_QUERY");
        }
        if(audit)opts.AddMacroDefinition("AUDIT");
        if(bounce)opts.AddMacroDefinition("BOUNCE");
        if(points)opts.AddMacroDefinition("POINTS");
        auto code=compiler.CompileGlslToSpv(src,stage,"builtin-directional",opts);
        if(code.GetCompilationStatus()!=shaderc_compilation_status_success)
            throw std::runtime_error(code.GetErrorMessage());
        std::vector<std::uint32_t> result(code.cbegin(),code.cend());
        auto context=spvContextCreate(trace?SPV_ENV_VULKAN_1_1_SPIRV_1_4:SPV_ENV_VULKAN_1_1);
        if(!context)throw std::runtime_error("sun validator unavailable");
        spv_diagnostic detail{};
        const auto valid=spvValidateBinary(context,result.data(),result.size(),&detail);
        spvDiagnosticDestroy(detail);spvContextDestroy(context);
        if(valid!=SPV_SUCCESS)throw std::runtime_error("sun SPIR-V invalid");
        return result;
    };
    if(surface)return {compile(materialVertex,shaderc_vertex_shader),compile(materialFragment,shaderc_fragment_shader)};
    return {compile(vertex,shaderc_vertex_shader),compile(fragment,shaderc_fragment_shader)};
}
DirectionalShaders CompileDirectional(bool query,bool audit,bool bounce){return CompileLight(query,audit,bounce,false);}
DirectionalShaders CompilePoints(bool query,bool audit){return CompileLight(query,audit,false,true);}
DirectionalShaders CompileSkin(){return CompileLight(false,false,false,false,true);}
}
