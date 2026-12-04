#include "pal4_pipeline.h"
#include "rw.h"
#include "core/base/frame_profile.h"
#include "core/effects/render_profile_detail.h"
#include "render/librw/scene_material_lighting.h"
#include "render/librw/scene_normal_maps.h"
#include "rain_surface_response.h"
#include "texture_resource.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <stdexcept>

#ifndef PAL4_LIBRW_UNIFORM_CACHE
#define PAL4_LIBRW_UNIFORM_CACHE 1
#endif

namespace pal4::graphics {
namespace profile=portable::profile;
namespace {
constexpr bool cacheUniforms=PAL4_LIBRW_UNIFORM_CACHE!=0;
// Primary source: Games/Decompressed/MatFX/Shader/ltMap.fx, RtkLtMapPS.
// librw supplies camera/object uniforms, vertex layout and all draw submission.
constexpr const char* weather_vertex_source =
#include "render/librw/q01_foliage_wind_vertex.inc"
R"(
#ifndef GL2
uniform vec4 p4_weather_wind; // amount, seconds, anchor V, signed inverse V span
vec3 p4WindOffset(vec3 position,vec2 uv){
    // Native UV V increases down the atlas: branches attach at the bottom
    // of the card; the hanging vine stays attached at its top.
    float vine=step(0.0,p4_weather_wind.w);
    float attachment=(uv.y-p4_weather_wind.z)*p4_weather_wind.w;
    float movable=p4FoliageMovability(attachment);
    return movable*p4_weather_wind.x*p4FoliageWindField(position,p4_weather_wind.y,vine);
}
#endif
)";
constexpr const char* q01_cross_vertex_source = R"(
#if !defined(GL2) && (!defined(GL_ES) || __VERSION__ >= 300)
uniform vec4 p4_q01_cross_pivot_scale;
uniform vec4 p4_q01_cross_axis_angle;
vec3 p4Q01CrossRotate(vec3 value){
    vec3 axis=p4_q01_cross_axis_angle.xyz;
    float angle=p4_q01_cross_axis_angle.w;
    float s=sin(angle),c=cos(angle);
    return value*c+cross(axis,value)*s+axis*dot(axis,value)*(1.0-c);
}
vec3 p4Q01CrossOffset(vec3 position){
    vec3 relative=position-p4_q01_cross_pivot_scale.xyz;
    return p4Q01CrossRotate(relative)*p4_q01_cross_pivot_scale.w-relative;
}
#endif
)";
constexpr const char* vertex_source = R"(
VSIN(ATTRIB_POS) vec3 in_pos;
uniform mat3 p4_uv0;
uniform mat3 p4_uv1;
uniform float p4_sky;
uniform vec4 p4_realtime_dir;
VSOUT vec2 p4_diffuseUV;
VSOUT vec2 p4_lightUV;
VSOUT vec4 p4_prelight;
VSOUT vec3 p4_worldNormal;
#if !defined(GL2) && !defined(GL_ES)
// librw binds texture-coordinate attributes consecutively starting at 5.
VSIN(7) vec2 in_tex2;
VSIN(8) vec2 in_tex3;
VSIN(9) vec2 in_tex4;
uniform bool p4_q01_bark_rest;
VSOUT vec3 p4_barkRestPosition;
VSOUT vec3 p4_barkRestNormal;
#endif
#if !defined(GL_ES) || __VERSION__ >= 300
VSOUT vec3 p4_worldPosition;
VSOUT vec3 p4_toEye;
#endif
void main() {
    gl_Position = u_proj * u_view * u_world * vec4(in_pos,1.0);
#if !defined(GL_ES) || __VERSION__ >= 300
    p4_worldPosition=(u_world * vec4(in_pos,1.0)).xyz;
#ifndef GL2
    if(p4_q01_cross_pivot_scale.w>0.0){
        vec3 offset=p4Q01CrossOffset(p4_worldPosition);
        p4_worldPosition+=offset;
        gl_Position+=u_proj*u_view*vec4(offset,0.0);
    }
    if(p4_weather_wind.x>0.0){
        vec3 offset=p4WindOffset(p4_worldPosition,in_tex0);
        p4_worldPosition+=offset;
        gl_Position+=u_proj*u_view*vec4(offset,0.0);
    }
#endif
    // A rigid camera's inverse rotation takes the view ray back to world space.
    p4_toEye=(-(u_view*vec4(p4_worldPosition,1.0)).xyz)*mat3(u_view);
#endif
    if(p4_sky > 0.5) gl_Position.z = gl_Position.w * 0.99999;
    p4_diffuseUV = (p4_uv0 * vec3(in_tex0,1.0)).xy;
    p4_lightUV = (p4_uv1 * vec3(in_tex1,1.0)).xy;
    p4_prelight = in_color;
    p4_worldNormal = vec3(0.0);
    if(p4_realtime_dir.w > 1.5 && p4_realtime_dir.w != 4.0) {
        // Cofactors give an inverse-transpose direction even with nonuniform
        // scaling. The determinant sign also handles reflected transforms.
        vec3 x=u_world[0].xyz,y=u_world[1].xyz,z=u_world[2].xyz;
        vec3 c0=cross(y,z),c1=cross(z,x),c2=cross(x,y);
        float det=dot(x,c0);
        if(abs(det)>1.0e-12) p4_worldNormal=mat3(c0,c1,c2)*in_normal*sign(det);
#if !defined(GL2) && (!defined(GL_ES) || __VERSION__ >= 300)
        if(p4_q01_cross_pivot_scale.w>0.0)p4_worldNormal=p4Q01CrossRotate(p4_worldNormal);
#endif
    }
#if !defined(GL2) && !defined(GL_ES)
    if(p4_q01_bark_rest){
        p4_barkRestPosition=vec3(in_tex2,in_tex3.x);
        p4_barkRestNormal=vec3(in_tex3.y,in_tex4);
    }
#endif
})";
constexpr const char* alpha_source = R"(
uniform sampler2D tex0;
uniform vec4 p4_color;
uniform float p4_cutoff;
FSIN vec2 p4_diffuseUV;
FSIN vec4 p4_prelight;
vec2 diffuseCoordinates(){return vec2(p4_diffuseUV.x,1.0-p4_diffuseUV.y);}
float materialAlpha(vec4 diffuse){return (p4_color.a*diffuse.a)*p4_prelight.a;}
bool alphaClipped(float alpha){return alpha<=0.0||alpha<p4_cutoff;}
)";
constexpr const char* fragment_source = R"(
uniform sampler2D tex1;
uniform vec4 p4_light;
uniform vec4 p4_realtime_dir;
uniform vec3 p4_realtime_spectrum[3]; // ambient, key, unlit
uniform float p4_q01_foliage;
uniform float p4_daylight_transport;
FSIN vec2 p4_lightUV;
FSIN vec3 p4_worldNormal;
#if !defined(GL2) && !defined(GL_ES)
uniform bool p4_q01_bark_rest;
FSIN vec3 p4_barkRestPosition;
FSIN vec3 p4_barkRestNormal;
#endif
#if !defined(GL_ES) || __VERSION__ >= 300
FSIN vec3 p4_worldPosition;
FSIN vec3 p4_toEye;
uniform float p4_sky; // 0 scene, 1 stock sky, 2 backdrop for geometric mountains
uniform sampler2D tex2;
uniform vec2 p4_normal_map; // strength, green channel sign
#ifndef GL2
uniform float p4_q01_rock_projection;
uniform vec4 p4_weather_surface; // wetness, rain, seconds, Q01RainSurfaceKind
uniform vec4 p4_campfire; // world position, warm light intensity
#endif

#ifndef GL2
vec3 filterLeafColor(vec2 uv,vec4 center){
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    vec2 size=vec2(textureSize(tex0,0));
    float footprint=max(length(dx*size),length(dy*size));
    float amount=smoothstep(1.0,3.0,footprint)*p4_daylight_transport;
    if(amount<=0.0)return center.rgb;

    // Resolve a rotated four-point subpixel pattern over the projected pixel.
    // Keep center alpha for coverage while giving the more opaque samples
    // precedence in color, since clear texels can contain bright matte RGB.
    vec2 diagonalA=0.375*dx+0.125*dy;
    vec2 diagonalB=0.125*dx-0.375*dy;
    vec4 a=textureGrad(tex0,uv+diagonalA,dx,dy);
    vec4 b=textureGrad(tex0,uv-diagonalA,dx,dy);
    vec4 c=textureGrad(tex0,uv+diagonalB,dx,dy);
    vec4 d=textureGrad(tex0,uv-diagonalB,dx,dy);
    vec4 weights=vec4(a.a,b.a,c.a,d.a);
    weights*=weights;
    float centerWeight=center.a*center.a;
    float totalWeight=dot(weights,vec4(1.0))+centerWeight;
    if(totalWeight<=1.0e-6)return center.rgb;
    vec3 color=(a.rgb*weights.x+b.rgb*weights.y+c.rgb*weights.z+d.rgb*weights.w
                +center.rgb*centerWeight)/totalWeight;
    return mix(center.rgb,color,amount);
}
#endif

bool detailTangentFrame(vec3 normal,vec2 ux,vec2 uy,out vec3 t,out vec3 b){
    // Use derivatives of the model position and actual sampled UV, not
    // reconstructed depth. Preserve both the V inversion and mirrored islands.
    vec3 dx=dFdx(p4_worldPosition),dy=dFdy(p4_worldPosition);
    float determinant=ux.x*uy.y-ux.y*uy.x;
    t=(dx*uy.y-dy*ux.y)*sign(determinant);
    b=(dy*ux.x-dx*uy.x)*sign(determinant);
    t-=normal*dot(normal,t);
    float t2=dot(t,t),b2=dot(b,b);
    if(abs(determinant)<1.0e-12||t2<1.0e-12||b2<1.0e-12)return false;
    t*=inversesqrt(t2);
    vec3 crossAxis=cross(normal,t);
    b=crossAxis*(dot(crossAxis,b)<0.0?-1.0:1.0);
    return true;
}
vec3 detailNormal(vec3 normal,vec2 uv){
    vec3 t,b;
    if(!detailTangentFrame(normal,dFdx(uv),dFdy(uv),t,b))return normal;
    vec3 map=texture(tex2,uv).xyz*2.0-1.0;
    map.y*=p4_normal_map.y;
    map.z=max(map.z,0.0);
    vec3 tangent=mix(vec3(0.0,0.0,1.0),map,p4_normal_map.x);
    return normalize(t*tangent.x+b*tangent.y+normal*max(tangent.z,0.001));
}
#ifndef GL2
struct RockProjection{
    vec2 x,y,z;
    vec3 weights;
    float blend;
};
RockProjection rockProjection(vec2 uv){
    RockProjection projected;
    // A fixed world-space scale avoids changes as the camera moves.
    vec2 pixels=vec2(textureSize(tex0,0));
    float period=clamp(1.02*max(pixels.x,pixels.y),200.0,385.0);
    projected.x=p4_worldPosition.zy/period;
    projected.y=p4_worldPosition.xz/period;
    projected.z=p4_worldPosition.xy/period;
    projected.weights=vec3(0.0);
    projected.blend=0.0;
    vec3 wx=dFdx(p4_worldPosition),wy=dFdy(p4_worldPosition);
    vec2 ux=dFdx(uv),uy=dFdy(uv);
    vec3 face=cross(wx,wy);
    float area=length(face);
    if(area<1.0e-9)return projected;
    face/=area;
    float steep=1.0-smoothstep(0.66,0.92,abs(face.y));
    if(steep<=0.0)return projected;

    // Screen-independent stretch measure: world-space UV gradient energy
    // divided by its area. It is half the sum of the principal scale ratio
    // and its reciprocal, so uniform authored mappings score one.
    vec3 gradU=cross(wy*ux.x-wx*uy.x,face)/area;
    vec3 gradV=cross(wy*ux.y-wx*uy.y,face)/area;
    gradU*=pixels.x;gradV*=pixels.y;
    float jacobian=length(cross(gradU,gradV));
    float energy=dot(gradU,gradU)+dot(gradV,gradV);
    float stretch=energy/max(2.0*jacobian,1.0e-8);
    projected.blend=p4_q01_rock_projection*steep*mix(.42,1.0,smoothstep(1.08,1.83,stretch));
    // Original smoothed normals keep the crossfade continuous at triangle edges.
    vec3 authored=dot(p4_worldNormal,p4_worldNormal)>1.0e-8?normalize(p4_worldNormal):face;
    vec3 axes=abs(authored);
    projected.weights=axes*axes*axes*axes;
    projected.weights/=dot(projected.weights,vec3(1.0));
    // Keep rectangular source textures isotropic in pixels per world unit.
    vec2 aspect=max(pixels.x,pixels.y)/max(pixels,vec2(1.0));
    projected.x*=aspect;projected.y*=aspect;projected.z*=aspect;
    return projected;
}
vec3 projectRockColor(RockProjection p){
    return texture(tex0,p.x).rgb*p.weights.x+
           texture(tex0,p.y).rgb*p.weights.y+
           texture(tex0,p.z).rgb*p.weights.z;
}
vec2 rockBump(vec2 uv){
    vec3 sampleNormal=texture(tex2,uv).xyz*2.0-1.0;
    return sampleNormal.xy*vec2(1.0,p4_normal_map.y)/max(sampleNormal.z,0.2);
}
vec3 projectRockNormal(vec3 normal,RockProjection p){
    vec2 x=rockBump(p.x),y=rockBump(p.y),z=rockBump(p.z);
    vec3 perturb=vec3(0.0,x.y,x.x)*p.weights.x+
                 vec3(y.x,0.0,y.y)*p.weights.y+
                 vec3(z.x,z.y,0.0)*p.weights.z;
    perturb-=normal*dot(perturb,normal);
    return normalize(normal+perturb*p4_normal_map.x);
}
#endif
#endif
)"
#include "q01_wood_detail_fragment.inc"
#include "q01_bark_axis_fragment.inc"
#include "q01_leaf_fragment.inc"
#include "render/librw/q01_ground_flora_color.inc"
#include "q01_short_turf_fragment.inc"
R"(
uniform bool p4_q01_ground_flora_hd;
uniform bool p4_q01_foliage_detail_masked;
#ifndef GL2
uniform mat4 p4_shadow_clip;
uniform mat4 p4_sky_clip;
uniform vec3 p4_sky_sampling; // texel size x/y and occlusion strength
#ifdef GL_ES
uniform highp sampler2DShadow p4_sky_depth;
#else
uniform sampler2DShadow p4_sky_depth;
#endif
float skyTap(vec3 position, vec2 direction, float radius, float height){
    const float depthSpan=3490.0;
    return texture(p4_sky_depth,vec3(position.xy+direction*radius*p4_sky_sampling.xy,
                                    position.z-height/depthSpan));
}
float skyVisibility(vec3 normal){
    vec4 clip=p4_sky_clip*vec4(p4_worldPosition,1.0);
    if(clip.w<=0.0)return 1.0;
    vec3 position=clip.xyz/clip.w*0.5+0.5;
    if(any(lessThan(position,vec3(0.0)))||any(greaterThan(position,vec3(1.0))))return 1.0;
    vec2 edge=min(position.xy,1.0-position.xy)/p4_sky_sampling.xy;
    float edgeFade=smoothstep(56.0,104.0,min(edge.x,edge.y));
    if(edgeFade<=0.0)return 1.0;

    // Higher margins at wider radii avoid treating adjacent ground, short
    // steps and the receiver's own sloped surface as overhead cover.
    float visible=skyTap(position,vec2(0.707,0.707),11.0,16.0)
                 +skyTap(position,vec2(-0.707,-0.707),11.0,16.0)
                 +skyTap(position,vec2(1.0,0.0),27.0,39.0)
                 +skyTap(position,vec2(-0.5,0.866),27.0,39.0)
                 +skyTap(position,vec2(-0.5,-0.866),27.0,39.0)
                 +skyTap(position,vec2(0.0,1.0),54.0,75.0)
                 +skyTap(position,vec2(-0.866,-0.5),54.0,75.0)
                 +skyTap(position,vec2(0.866,-0.5),54.0,75.0);
    float upperSurface=mix(1.0,0.65,smoothstep(0.55,1.0,normal.y));
    return 1.0-(1.0-visible/8.0)*p4_sky_sampling.z*edgeFade*upperSurface;
}
#endif
)"
#include "q01_water_fragment.inc"
#include "q01_mountain_fragment.inc"
R"(
#ifndef GL2
uniform float p4_q01_mountain;
uniform sampler2D p4_particle_scene_depth;
uniform vec4 p4_particle_look; // enabled, daylight, near and far
float particleLinearDepth(float d){
    return p4_particle_look.z/(1.0-d*(1.0-p4_particle_look.z/p4_particle_look.w));
}
#endif
void main() {
    vec2 diffuseUV=diffuseCoordinates();
    vec4 diffuse = texture(tex0,diffuseUV);
#ifndef GL2
    if(p4_water_reflection_capture!=0){
        vec4 receiver=q01WaterReceiver(diffuse);
        if(receiver.z==0.0)discard;
        FRAGCOLOR(receiver);
        return;
    }
#endif
#if !defined(GL_ES) || __VERSION__ >= 300
    if(p4_sky>1.5){
        // Underlay the depth-writing mountains without duplicating the
        // silhouettes from the painted yj01 band. The yun sky stays intact.
        float height=clamp(-normalize(p4_toEye).y,0.0,1.0);
        float gradient=smoothstep(0.0,0.55,pow(height,0.62));
        diffuse.rgb=mix(vec3(0.94,0.97,0.99),vec3(0.14,0.36,0.77),gradient);
    }
#ifndef GL2
    if(p4_q01_foliage>0.5&&p4_daylight_transport>0.0)
        diffuse.rgb=filterLeafColor(diffuseUV,diffuse);
#endif
#endif
    if(p4_q01_ground_flora_hd)diffuse.rgb=q01GroundFloraColor(diffuse.rgb);
    vec4 lit;
    if(p4_realtime_dir.w > 0.5) {
        // The experiment uses albedo and authored opacity. Baked lightmap
        // and vertex RGB belong only to the legacy material path below.
#ifndef GL2
#if !defined(GL_ES) || __VERSION__ >= 300
        Q01BarkProjection bark;
        bark.weight=0.0;
        vec3 barkPosition=p4_worldPosition,barkNormal=p4_worldNormal;
#ifndef GL_ES
        if(p4_q01_bark_rest){
            // Projection samples the same material points on both meshes;
            // only the displaced position and lighting normal affect depth/shading.
            barkPosition=p4_barkRestPosition;
            barkNormal=p4_barkRestNormal;
        }
#endif
        float barkNormal2=dot(barkNormal,barkNormal);
        if(p4_q01_bark_axis&&barkNormal2>1.0e-12){
            barkNormal*=inversesqrt(barkNormal2);
            bark=q01BarkProjection(barkPosition,barkNormal);
            if(bark.weight>0.0){
                if(p4_q01_bark_height){
                    vec3 view=p4_toEye*inversesqrt(max(dot(p4_toEye,p4_toEye),1.0e-8));
                    q01BarkApplyHeight(bark,barkNormal,view);
                }
                diffuse.rgb=q01BarkAlbedo(diffuse.rgb,bark);
            }
        }
#endif
        RockProjection rock;
        rock.blend=0.0;
        if(p4_q01_rock_projection>0.0){
            rock=rockProjection(diffuseUV);
            diffuse.rgb=mix(diffuse.rgb,projectRockColor(rock),rock.blend);
        }
        if(p4_q01_mountain>0.0 && dot(p4_worldNormal,p4_worldNormal)>1.0e-8)
            diffuse.rgb=mix(diffuse.rgb,q01MountainAlbedo(diffuse.rgb,normalize(p4_worldNormal)),p4_q01_mountain);
#ifndef GL2
        vec2 turfLean=vec2(0.0);
        if(p4_q01_short_turf>0.0){
            Q01TurfSurface turf=q01ShortTurf(diffuse.rgb,p4_worldPosition,p4_worldNormal,p4_q01_short_turf);
            diffuse.rgb=turf.albedo;
            turfLean=turf.lean;
        }
#endif
#endif
        lit = p4_color * diffuse;
        lit.a = materialAlpha(diffuse);
        float foliageDistance = 0.0;
        if(p4_q01_foliage > 0.5) {
            // For the perspective camera, reciprocal fragment W is view depth
            // in original scene units. Orthographic views keep the near grade.
            foliageDistance = smoothstep(400.0, 1900.0, 1.0 / gl_FragCoord.w);
            float green = smoothstep(0.025, 0.24, lit.g - max(lit.r, lit.b));
            float luma = dot(lit.rgb, vec3(0.2126, 0.7152, 0.0722));
            float desaturation = mix(0.03, 0.23, green) + 0.17 * foliageDistance;
            lit.rgb = mix(lit.rgb, vec3(luma), desaturation);
            lit.rgb *= 1.0 - 0.13 * green - 0.06 * foliageDistance;
#ifndef GL2
            if(p4_q01_mountain<0.0)
                lit.rgb=mix(lit.rgb,q01CanopyColor(lit.rgb,length(p4_toEye)),-p4_q01_mountain);
#endif
#if !defined(GL_ES) || __VERSION__ >= 300
            // Suppress the low-opacity fringe of blended leaf cards without
            // turning the original painted outline into a binary cutout.
            float fringeWidth = clamp(0.5 * fwidth(lit.a), 0.035, 0.14);
            lit.a *= smoothstep(0.015, 0.015 + fringeWidth, lit.a);
#endif
        }
        if(p4_realtime_dir.w != 4.0) {
            float response=0.0, transmission=0.0, reflection=0.0, n2=dot(p4_worldNormal,p4_worldNormal);
            vec3 ambient=p4_realtime_spectrum[0];
            vec3 keyColor=vec3(1.0,0.95,0.85);
)"
R"(
#if (!defined(GL_ES) || __VERSION__ >= 300) && !defined(GL2)
            float rockDarkening=0.0;
            vec3 rockSkySheen=vec3(0.0);
            vec3 leafTransmission=vec3(0.0);
#endif
            if(n2>1.0e-12) {
                vec3 normal=p4_worldNormal*inversesqrt(n2);
#ifndef GL2
                if(p4_sky_sampling.z>0.0)ambient*=skyVisibility(normal);
#endif
                if(p4_daylight_transport>0.0) {
                    // Use the mesh normal for broad fill so detail maps do not
                    // imprint their fine structure onto the indirect light.
                    bool foliage=p4_realtime_dir.w==3.0;
                    vec3 visibleNormal=foliage&&!gl_FrontFacing?-normal:normal;
                    vec3 skyFill=vec3(1.02,1.06,1.13);
                    vec3 groundFill=vec3(0.90,0.82,0.73);
                    vec3 hemisphere=mix(groundFill,skyFill,0.5+0.5*visibleNormal.y);
                    // Vertical surfaces also receive diffuse bounce from the sunlit clearing.
                    hemisphere+=vec3(0.12,0.12,0.09)*(1.0-abs(visibleNormal.y));
                    ambient*=mix(vec3(1.0),hemisphere,p4_daylight_transport);
                    if(foliage){
                        // Foliage cards already use two-sided diffuse. Add a
                        // smaller, warmer transmitted component on the dark side.
                        float backlight=max(-dot(visibleNormal,p4_realtime_dir.xyz),0.0);
                        transmission=0.27*backlight*backlight*p4_daylight_transport;
                    }
                }
#ifndef GL2
                float geometricIncident=dot(normal,p4_realtime_dir.xyz);
                if(p4_realtime_dir.w==3.0)geometricIncident=abs(geometricIncident);
#if !defined(GL_ES) || __VERSION__ >= 300
                if(p4_q01_short_turf>0.0){
                    vec3 lean=vec3(turfLean.x,0.0,turfLean.y);
                    normal=normalize(normal+lean-normal*dot(lean,normal));
                }
#endif
#endif
#if !defined(GL_ES) || __VERSION__ >= 300
#ifndef GL2
                float woodRoughness=0.0,woodWeight=0.0;
#endif
                if(p4_normal_map.x>0.0){
#ifndef GL2
                    if(p4_q01_wood_detail>0.0){
                        bool trim=p4_q01_wood_detail>2.5 && p4_q01_wood_detail<3.5;
                        bool matchedBark=p4_q01_wood_detail>3.5 && p4_q01_wood_detail<4.5;
                        Q01WoodDetail detail;
                        if(p4_q01_wood_detail>8.5)
                            detail=q01PackedPropDetail(normal,diffuseUV);
                        else if(p4_q01_wood_detail>7.5)
                            detail=q01PackedFoliageDetail(normal,diffuseUV,diffuse.a,p4_q01_foliage_detail_masked);
                        else if(p4_q01_wood_detail>6.5){
                            detail=q01StoneUvDetail(normal,diffuseUV);
                            if(p4_q01_rock_projection>0.0 && rock.blend>0.0){
                                Q01WoodDetail projected=q01ProjectedStoneDetail(normal,rock);
                                detail.normal=normalize(mix(detail.normal,projected.normal,rock.blend));
                                detail.roughness=mix(detail.roughness,projected.roughness,rock.blend);
                                detail.weight=mix(detail.weight,projected.weight,rock.blend);
                            }
                        }else if(p4_q01_wood_detail>5.5)
                            detail=q01TerrainUvDetail(normal,diffuseUV);
                        else if(p4_q01_wood_detail>4.5)
                            detail=q01CabinUvDetail(normal,diffuseUV);
                        else if(p4_q01_wood_detail<1.5||trim)
                            detail=q01CabinDetail(normal,trim);
                        else
                            detail=q01BarkDetail(normal,diffuseUV,matchedBark);
                        if(matchedBark&&bark.weight>0.0)
                            detail=q01BarkRelief(detail,normal,bark);
                        normal=detail.normal;
                        woodRoughness=detail.roughness;
                        woodWeight=detail.weight;
                    }else
#endif
                    {
#ifndef GL2
                        vec3 baseNormal=normal;
#endif
                        normal=detailNormal(normal,diffuseUV);
#ifndef GL2
                        if(p4_q01_rock_projection>0.0)
                            normal=normalize(mix(normal,projectRockNormal(baseNormal,rock),rock.blend));
#endif
                    }
                }
#endif
#ifndef GL2
                if(p4_q01_mountain>0.0)
                    normal=normalize(mix(normal,q01MountainNormal(normal),p4_q01_mountain));
#endif
                float incident=dot(normal,p4_realtime_dir.xyz);
                response=max(incident,0.0);
                if(p4_realtime_dir.w==3.0) {
                    response = p4_q01_foliage > 0.5
                        ? 0.15 + mix(0.57, 0.40, foliageDistance) * abs(incident)
                        : 0.28 + 0.65 * abs(incident);
                }
#if (!defined(GL_ES) || __VERSION__ >= 300) && !defined(GL2)
                if(p4_q01_leaf.x>0.5){
                    vec3 view=p4_toEye*inversesqrt(max(dot(p4_toEye,p4_toEye),1.0e-8));
                    Q01LeafOptics leaf=q01LeafOptics(diffuse,diffuseUV,normal,p4_realtime_dir.xyz,view);
                    ambient*=leaf.ambientScale;
                    response=leaf.diffuse;
                    reflection=leaf.reflection;
                    transmission=0.0;
                    leafTransmission=leaf.transmission;
                }
#endif
                if(p4_realtime_dir.w==5.0)response=max(0.14+0.86*incident,0.0);
                if(p4_realtime_dir.w==6.0)keyColor=vec3(1.0,0.98,0.94);
                if(p4_realtime_dir.w==7.0){
                    response=max(0.18+0.76*incident,0.0);
                    keyColor=mix(vec3(1.0,0.91,0.78),vec3(1.0,1.01,1.07),p4_daylight_transport);
                }
#if !defined(GL_ES) || __VERSION__ >= 300
                if(p4_daylight_transport>0.0 && p4_realtime_dir.w>=6.0 && incident>0.0){
                    // Rough, uncoated stone and wood return a broad, near-neutral sun reflection.
                    vec3 halfway=normalize(p4_toEye)+p4_realtime_dir.xyz;
                    halfway*=inversesqrt(max(dot(halfway,halfway),1.0e-8));
                    float lobe=pow(max(dot(normal,halfway),0.0),p4_realtime_dir.w==7.0?6.0:11.0);
                    reflection=0.090*lobe*incident*p4_daylight_transport;
                }
#ifndef GL2
                if(woodWeight>0.0&&p4_daylight_transport>0.0&&incident>0.0){
                    float detailReflection;
                    if(p4_q01_wood_detail>8.5)
                        detailReflection=q01TerrainReflection(normal,normalize(p4_toEye),
                            p4_realtime_dir.xyz,incident,woodRoughness)*p4_daylight_transport;
                    else if(p4_q01_wood_detail>7.5)
                        detailReflection=q01PackedFoliageReflection(normal,normalize(p4_toEye),
                            p4_realtime_dir.xyz,incident,woodRoughness)*p4_daylight_transport;
                    else if(p4_q01_wood_detail>5.5)
                        detailReflection=q01TerrainReflection(normal,normalize(p4_toEye),
                            p4_realtime_dir.xyz,incident,woodRoughness)*p4_daylight_transport;
                    else {
                        detailReflection=q01WoodReflection(normal,normalize(p4_toEye),
                            p4_realtime_dir.xyz,incident,woodRoughness)*p4_daylight_transport;
                        if(p4_q01_wood_detail>3.5&&p4_q01_wood_detail<4.5)
                            detailReflection=q01BarkSheen(detailReflection,normal,normalize(p4_toEye),
                                p4_realtime_dir.xyz,incident,woodRoughness,p4_daylight_transport);
                    }
                    reflection=mix(reflection,detailReflection,woodWeight);
                }
#endif
#endif
#ifndef GL2
#if !defined(GL_ES) || __VERSION__ >= 300
                if(p4_weather_surface.w>1.5 && p4_weather_surface.w<3.5 && p4_weather_surface.x>.001){
                    vec3 meshNormal=p4_worldNormal*inversesqrt(n2);
                    vec2 film=p4RainStoneFilm(p4_worldPosition,meshNormal,
                        p4_weather_surface.x,p4_weather_surface.y,p4_weather_surface.w);
                    if(film.x>.001){
                        vec3 view=p4_toEye*inversesqrt(max(dot(p4_toEye,p4_toEye),1.0e-8));
                        vec3 filmNormal=normalize(mix(normal,meshNormal,.20*film.y));
                        float facing=clamp(abs(dot(filmNormal,view)),0.0,1.0);
                        float fresnel=.04+.28*pow(1.0-facing,5.0);
                        rockDarkening=.37*film.x;
                        // The sky contribution follows the existing local
                        // ambient occlusion, so shaded stone does not glow.
                        rockSkySheen=ambient*vec3(.72,.83,.97)*fresnel*film.y;
                        if(incident>0.0){
                            float dampLobe=p4RainStoneSpecular(filmNormal,view,p4_realtime_dir.xyz,
                                film.y,incident);
                            reflection=mix(reflection,dampLobe,film.x);
                        }
                    }
                }
                if(p4_weather_surface.w>3.5 && p4_weather_surface.x>.001){
                    vec3 meshNormal=p4_worldNormal*inversesqrt(n2);
                    vec2 film=p4RainCabinFilm(p4_worldPosition,meshNormal,
                        p4_weather_surface.x,p4_weather_surface.y,p4_weather_surface.w);
                    if(film.x>.001){
                        vec3 view=p4_toEye*inversesqrt(max(dot(p4_toEye,p4_toEye),1.0e-8));
                        vec3 filmNormal=normalize(mix(normal,meshNormal,.25*film.y));
                        float facing=max(dot(filmNormal,view),0.0);
                        float fresnel=.035+.16*pow(1.0-facing,4.0);
                        float skyRay=smoothstep(-.25,.75,reflect(-view,filmNormal).y);
                        rockDarkening=film.x*(p4_weather_surface.w<4.5?.34:.42);
                        rockSkySheen=ambient*vec3(.53,.68,.88)*fresnel*film.y*mix(.22,1.0,skyRay);
                        if(incident>0.0){
                            float cabinLobe=p4RainStoneSpecular(filmNormal,view,p4_realtime_dir.xyz,
                                .67*film.y,incident);
                            reflection=mix(reflection,.78*cabinLobe,film.y);
                        }
                    }
                }
#endif
                bool directResponse=response>0.0||transmission>0.0;
#if !defined(GL_ES) || __VERSION__ >= 300
                directResponse=directResponse||(p4_q01_leaf.x>0.5&&
                    (reflection>0.0||any(greaterThan(leafTransmission,vec3(0.0)))));
#endif
                if(directResponse&&p4_shadow_sampling.w>0.0){
                    float visibility=directionalVisibility(p4_shadow_clip*vec4(p4_worldPosition,1.0),geometricIncident);
                    response*=visibility;
                    transmission*=visibility;
                    reflection*=visibility;
#if !defined(GL_ES) || __VERSION__ >= 300
                    leafTransmission*=visibility;
#endif
                }
#endif
            }
            lit.rgb *= vec3(0.96,1.0,1.06)*ambient
                     + keyColor*p4_realtime_spectrum[1]*response;
#if (!defined(GL_ES) || __VERSION__ >= 300) && !defined(GL2)
            if(rockDarkening>0.0)lit.rgb=lit.rgb*(1.0-rockDarkening)+rockSkySheen;
            if(p4_campfire.w>.001 && n2>1.0e-8){
                vec3 toLight=p4_campfire.xyz-p4_worldPosition;
                float distance2=dot(toLight,toLight);
                const float radius=175.0;
                if(distance2<radius*radius){
                    vec3 surfaceNormal=p4_worldNormal*inversesqrt(n2);
                    float incident=dot(surfaceNormal,toLight)*inversesqrt(max(distance2,1.0));
                    if(p4_realtime_dir.w==3.0)incident=abs(incident);
                    float edge=1.0-smoothstep(.36,1.0,distance2/(radius*radius));
                    float intensity=p4_campfire.w*edge*(1800.0/(750.0+distance2));
                    lit.rgb+=p4_color.rgb*diffuse.rgb*vec3(1.62,.66,.21)*intensity*max(incident,0.0);
                }
            }
            if(p4_q01_leaf.x>0.5){
                lit.rgb+=p4_color.rgb*diffuse.rgb*p4_realtime_spectrum[1]*leafTransmission;
                lit.rgb=q01LeafNaturalGreen(lit.rgb,diffuse);
            }
#endif
            if(reflection>0.0)lit.rgb+=reflection*p4_realtime_spectrum[1];
            if(transmission>0.0)
                lit.rgb += p4_color.rgb*diffuse.rgb*p4_realtime_spectrum[1]
                           *vec3(1.0,0.87,0.38)*transmission;
        } else {
#ifndef GL2
            if(p4_q01_water.x>0.0)lit=shadeQ01Water(lit,diffuse,diffuseUV);
            else
#endif
            lit.rgb *= p4_realtime_spectrum[2];
        }
    } else {
        vec4 base = p4_prelight * p4_color * diffuse;
        lit = base * texture(tex1,vec2(p4_lightUV.x,1.0-p4_lightUV.y)) * (1.0 + p4_light.a);
        lit.rgb *= p4_light.rgb;
    }
#ifndef GL2
    if(p4_weather_surface.w>0.5 && p4_weather_surface.w<1.5 && p4_weather_surface.x>.001){
        vec3 slope=cross(dFdx(p4_worldPosition),dFdy(p4_worldPosition));
        float area=dot(slope,slope);
        if(area>1.0e-8){
            vec3 normal=slope*(slope.y>=0.0?inversesqrt(area):-inversesqrt(area));
            vec3 skyTint=p4_realtime_spectrum[2]*vec3(0.63,0.74,0.82);
            lit.rgb=p4RainGround(lit.rgb,p4_worldPosition,normal,p4_toEye,skyTint,
                                  p4_weather_surface.x,p4_weather_surface.y,p4_weather_surface.z);
        }
    }
    if(p4_particle_look.x>0.0){
        float day=p4_particle_look.y;
        // Retain the source atlas and per-particle color. Its grayscale spray
        // picks up sky light by day and dim blue fill under the night preset.
        lit.rgb*=mix(vec3(.23,.36,.55),vec3(.95,.99,1.0),day);
        lit.a*=mix(.56,.79,day);
        if(p4_particle_look.z>0.0 && p4_particle_look.w>p4_particle_look.z){
            float solid=texelFetch(p4_particle_scene_depth,ivec2(gl_FragCoord.xy),0).r;
            float gap=particleLinearDepth(solid)-particleLinearDepth(gl_FragCoord.z);
            lit.a*=mix(.26,1.0,smoothstep(0.0,27.0,gap));
        }
    }
#endif
    // D3D9 alpha testing consumes the final pixel-shader output, including
    // lightmap alpha and Brightness in the original material path.
    if(alphaClipped(lit.a)) discard;
#if !defined(GL2) && (!defined(GL_ES) || __VERSION__ >= 300)
    // A covered HD leaflet writes scene depth. Do not also blend it with
    // the stock sky: the volumetric sky can no longer replace that sky
    // contribution once this sample belongs to the tree.
    if(p4_q01_leaf.w>0.5)lit.a=1.0;
#endif
    // This original material had no fog code; D3D9 applied table fog after
    // ps_1_1. Legacy callers keep the prior material path (factor 1).
    vec3 color = ApplyFragmentFog(lit.rgb,1.0);
    FRAGCOLOR(vec4(color, lit.a));
})";
constexpr const char* depth_vertex_source = R"(
VSIN(ATTRIB_POS) vec3 in_pos;
uniform mat4 p4_shadow_clip;
uniform mat3 p4_uv0;
VSOUT vec2 p4_diffuseUV;
VSOUT vec4 p4_prelight;
void main(){
    gl_Position=p4_shadow_clip*u_world*vec4(in_pos,1.0);
#if (!defined(GL_ES) || __VERSION__ >= 300) && !defined(GL2)
    if(p4_q01_cross_pivot_scale.w>0.0||p4_weather_wind.x>0.0){
        vec3 position=(u_world*vec4(in_pos,1.0)).xyz;
        if(p4_q01_cross_pivot_scale.w>0.0){
            vec3 offset=p4Q01CrossOffset(position);
            position+=offset;
            gl_Position+=p4_shadow_clip*vec4(offset,0.0);
        }
        if(p4_weather_wind.x>0.0)gl_Position+=p4_shadow_clip*vec4(p4WindOffset(position,in_tex0),0.0);
    }
#endif
    p4_diffuseUV=(p4_uv0*vec3(in_tex0,1.0)).xy;
    p4_prelight=in_color;
})";
constexpr const char* depth_fragment_source = R"(
void main(){
    if(alphaClipped(materialAlpha(texture(tex0,diffuseCoordinates()))))discard;
    FRAGCOLOR(vec4(0.0));
})";
bool CanCastSceneShadow(const Pal4MaterialState& state) noexcept {
    if(state.sky || state.normal_response==Pal4NormalResponse::unlit)return false;
    if(!state.blend)return true;
    // A coverage channel on the roof boards, stone or leaves can put an
    // otherwise solid mesh in the alpha queue. Preserve its opaque silhouette.
    const bool coverage=state.normal_response==Pal4NormalResponse::foliage ||
                        state.normal_response==Pal4NormalResponse::wood ||
                        state.normal_response==Pal4NormalResponse::stone;
    return coverage && state.color[3]>=1.f;
}
std::array<float,9> UvMatrix(const portable::UvTransform& uv) {
    return {uv[0],uv[1],0,uv[2],uv[3],0,uv[4],uv[5],1};
}
float WeatherAmount(float value) noexcept {
    return std::isfinite(value)?std::clamp(value,0.f,1.f):0.f;
}
float WeatherSeconds(const SceneMaterialLighting& weather) noexcept {
    return std::isfinite(weather.weather_flow_seconds)?weather.weather_flow_seconds:0.f;
}
std::array<float,4> FoliageWeather(const Pal4MaterialState& state,const SceneMaterialLighting* weather) noexcept {
    if(!weather || state.q01_wind==Q01WindKind::none)return {};
    const float amount=WeatherAmount(weather->weather_wind);
    const auto [lo,hi]=state.q01_wind_v;
    const float span=hi-lo;
    if(amount<=0.f||!std::isfinite(span)||span<.08f)return {};
    const bool vine=state.q01_wind==Q01WindKind::vine;
    return {amount,WeatherSeconds(*weather),vine?lo:hi,(vine?1.f:-1.f)/span};
}
std::uint32_t TextureId(rw::Texture* texture){
    return texture&&texture->raster
        ? PLUGINOFFSET(rw::gl3::Gl3Raster,texture->raster,rw::gl3::nativeRasterOffset)->texid : 0;
}
char Lower(char c)noexcept{return c>='A'&&c<='Z'?char(c-'A'+'a'):c;}
struct NormalMapNameLess {
    using is_transparent=void;
    bool operator()(std::string_view a,std::string_view b)const noexcept{
        const auto count=a.size()<b.size()?a.size():b.size();
        for(std::size_t i=0;i<count;++i)if(Lower(a[i])!=Lower(b[i]))return Lower(a[i])<Lower(b[i]);
        return a.size()<b.size();
    }
};
}

struct SceneNormalMaps::Impl {
    struct Destroy {void operator()(rw::Texture* texture)const{if(texture)texture->destroy();}};
    std::map<std::string,std::unique_ptr<rw::Texture,Destroy>,NormalMapNameLess> textures;
};
SceneNormalMaps::SceneNormalMaps():impl_(std::make_unique<Impl>()){}
SceneNormalMaps::~SceneNormalMaps()=default;
void SceneNormalMaps::Add(std::string_view name,const portable::Texture& normal){
    if(name.empty()||impl_->textures.contains(name))throw std::invalid_argument("duplicate or empty scene normal map name");
    std::unique_ptr<rw::Texture,Impl::Destroy> texture(CreateTexture(normal));
    impl_->textures.emplace(std::string(name),std::move(texture));
}
rw::Texture* SceneNormalMaps::Find(std::string_view name)const noexcept{
    const auto found=impl_->textures.find(name);
    return found==impl_->textures.end()?nullptr:found->second.get();
}
std::size_t SceneNormalMaps::Size()const noexcept{return impl_->textures.size();}

struct Pal4Pipeline::Impl {
    rw::gl3::ObjPipeline* pipeline{};
    rw::gl3::Shader* shader{};
    rw::gl3::Shader* depthShader{};
    GLint uv[2]{},color{},light{},cutoff{},sky{},realtimeDir{},realtimeSpectrum{},normalMap{},q01Foliage{},daylightTransport{};
    GLint shadowClip{},shadowSampling{},shadowBias{};
    GLint skyClip{},skySampling{};
    GLint q01RockProjection{},q01WoodDetail{},q01BarkAxis{},q01BarkHeight{},q01BarkRest{},q01Leaf{};
    GLint q01LeafDetailEnabled{};
    GLint q01Water{},waterCapture{};
    GLint q01Mountain{};
    GLint q01GroundFloraHd{},q01FoliageDetailMasked{},q01ShortTurf{};
    GLint particleLook{};
    GLint weatherWind{},weatherSurface{},depthWind{},campfire{};
    GLint depthClip{},depthUv{},depthColor{},depthCutoff{};
    std::array<GLint,2> crossTransform{},depthCrossTransform{};
    std::array<bool,2> uvValid{};
    std::array<std::array<std::uint32_t,9>,2> uvBits{};
    bool colorValid{},lightValid{},cutoffValid{},skyValid{};
    std::array<std::uint32_t,4> colorBits{},lightBits{};
    std::uint32_t cutoffBits{},skyBits{};
    std::optional<std::array<float,4>> lastRealtimeDir;
    std::optional<std::array<float,9>> lastRealtimeSpectrum;
    std::optional<std::array<float,2>> lastNormalMap;
    std::optional<bool> lastQ01Foliage;
    std::optional<bool> lastGroundFloraHd,lastFoliageDetailMasked,lastLeafDetailEnabled;
    std::optional<float> lastShortTurf;
    std::optional<float> lastDaylightTransport;
    std::optional<float> lastRockProjection;
    std::optional<float> lastWoodDetail;
    std::optional<bool> lastBarkAxis,lastBarkHeight,lastBarkRest;
    std::optional<std::array<float,4>> lastLeaf;
    std::optional<float> lastMountain;
    std::optional<std::array<float,3>> lastWater;
    std::optional<int> lastWaterCapture;
    std::optional<std::array<float,4>> lastParticleLook;
    std::optional<std::array<float,4>> lastWeatherWind,lastDepthWind;
    std::optional<std::array<float,8>> lastCross,lastDepthCross;
    std::optional<std::array<float,4>> lastWeatherSurface,lastCampfire;
    std::optional<SceneShadowMatrix> lastShadowClip,lastDepthClip;
    std::optional<SceneShadowMatrix> lastSkyClip;
    std::optional<std::array<float,4>> lastShadowSampling;
    std::optional<std::array<float,2>> lastShadowBias;
    std::optional<std::array<float,3>> lastSkySampling;
    const Pal4MaterialState* state{};
    std::optional<unsigned> mesh;
    static thread_local Impl* active;
    static void Draw(rw::Atomic* atomic,rw::gl3::InstanceDataHeader* header) {
        auto& self = *active;
        const auto& state = *self.state;
        const auto* depth=ScopedSceneShadowDepth::Current();
        const auto* lighting=ScopedSceneMaterialLighting::Current();
        const bool receiverPass=lighting&&lighting->q01_water_reflection_capture;
        {
        profile::RenderDetailScope timing(profile::RenderDetail::vertex);
        rw::gl3::setWorldMatrix(atomic->getFrame()->getLTM());
        rw::gl3::setupVertexInput(header);
        // This material specialization uses white as the unlit/prelight term.
        // The default librw lighting shader uses black for an absent PRELIT
        // attribute; native static environment geometry has no color array.
        if(!(atomic->geometry->flags & rw::Geometry::PRELIT))
            glVertexAttrib4f(rw::gl3::ATTRIB_COLOR,1,1,1,1);
        }
        {profile::RenderDetailScope timing(profile::RenderDetail::uniforms);
         if(depth)self.ApplyDepth(state,*depth);
         else self.Apply(state,(atomic->geometry->flags&rw::Geometry::NORMALS)!=0);}
        const unsigned first=self.mesh.value_or(0),end=self.mesh?first+1:header->numMeshes;
        if(end>header->numMeshes)throw std::runtime_error("PAL4 native mesh outside instance header");
        for (rw::uint32 index=first;index<end;++index){
            if(!receiverPass){
                const auto& inst=header->inst[index];
                const auto draws=rw::GetRenderState(rw::GSALPHATEST) && rw::gl3::getAlphaBlend() &&
                    rw::GetRenderState(rw::ZWRITEENABLE)?2u:1u;
                for(unsigned draw=0;draw<draws;++draw)
                    profile::Draw(inst.numIndex,inst.offset/sizeof(rw::uint16),(depth?self.depthShader:self.shader)->program,
                        TextureId(state.diffuse),depth?0:TextureId(state.lightmap),0);
            }
            {profile::RenderDetailScope timing(profile::RenderDetail::draw);rw::gl3::drawInst(header,&header->inst[index]);}
        }
        rw::gl3::teardownVertexInput(header);
    }
    void ApplyCross(const Pal4MaterialState& state,const std::array<GLint,2>& locations,
                    std::optional<std::array<float,8>>& previous) {
        if(locations[0]<0||locations[1]<0)return;
        std::array<float,8> value{};
        if(state.q01_leaf_cross_pass&&ScopedSceneMaterialLighting::Current()){
            const auto& pivot=state.q01_leaf_cross.pivot_scale;
            const auto& rotation=state.q01_leaf_cross.axis_angle;
            const float length=std::hypot(rotation[0],rotation[1],rotation[2]);
            const auto finite=[](float f){return std::isfinite(f);};
            if(!std::all_of(pivot.begin(),pivot.end(),finite)||!finite(rotation[3])||
               !finite(length)||length<=1.e-6f||pivot[3]<=0.f)
                throw std::invalid_argument("invalid Q01 leaf cross transform");
            std::copy(pivot.begin(),pivot.end(),value.begin());
            value[4]=rotation[0]/length;value[5]=rotation[1]/length;
            value[6]=rotation[2]/length;value[7]=rotation[3];
        }
        if(!cacheUniforms||previous!=value){
            glUniform4fv(locations[0],1,value.data());
            glUniform4fv(locations[1],1,value.data()+4);
            previous=value;
        }
    }
    bool LeafCoverage(const Pal4MaterialState& state)const noexcept {
        return q01Leaf>=0&&state.q01_leaf_cutout&&state.color[3]>=1.f;
    }
    float AlphaCutoff(const Pal4MaterialState& state)const noexcept {
        // The HD atlas alpha is coverage. A near-half cutoff preserves its
        // silhouette at reduced mip sizes and removes fractional slivers.
        return LeafCoverage(state)?std::max(state.alpha_cutoff,.48f):state.alpha_cutoff;
    }
    void ApplyDepth(const Pal4MaterialState& state,const SceneShadowMatrix& worldToClip) {
        depthShader->use();
        ApplyCross(state,depthCrossTransform,lastDepthCross);
        const auto wind=FoliageWeather(state,ScopedSceneMaterialLighting::Current());
        if(depthWind>=0&&(!cacheUniforms||lastDepthWind!=wind)){
            glUniform4fv(depthWind,1,wind.data());lastDepthWind=wind;
        }
        if(!cacheUniforms||lastDepthClip!=worldToClip){
            glUniformMatrix4fv(depthClip,1,GL_FALSE,worldToClip.data());lastDepthClip=worldToClip;
        }
        const auto matrix=UvMatrix(state.uv[0]);
        glUniformMatrix3fv(depthUv,1,GL_FALSE,matrix.data());
        glUniform4fv(depthColor,1,state.color.data());
        const bool solidCutout=state.blend && state.normal_response!=Pal4NormalResponse::foliage;
        const float alphaCutoff=AlphaCutoff(state);
        glUniform1f(depthCutoff,solidCutout?std::max(.5f,alphaCutoff):alphaCutoff);
        rw::gl3::setTexture(0,state.diffuse);
        rw::SetRenderState(rw::VERTEXALPHA,0);
        rw::gl3::setAlphaBlend(0);
    }
    void ApplyDirectionalShadow(const Pal4MaterialState& state,bool hasNormals,const SceneMaterialLighting* realtime) {
        if(shadowSampling<0)return;
        std::array<float,4> sampling{};
        if(realtime&&hasNormals&&CanCastSceneShadow(state)){
            const auto& map=realtime->directional_shadow;
            if(map.texture&&map.strength!=0){
                const auto nonnegative=[](float x){return std::isfinite(x)&&x>=0;};
                if(!nonnegative(map.strength)||map.strength>1||!nonnegative(map.radius)||
                   !nonnegative(map.depth_bias)||!nonnegative(map.slope_bias)||
                   !nonnegative(map.texel_size[0])||map.texel_size[0]==0||
                   !nonnegative(map.texel_size[1])||map.texel_size[1]==0)
                    throw std::invalid_argument("invalid PAL4 scene directional shadow settings");
                sampling={map.texel_size[0],map.texel_size[1],map.radius,map.strength};
                const std::array<float,2> bias{map.depth_bias,map.slope_bias};
                if(!cacheUniforms||lastShadowClip!=map.world_to_clip){
                    glUniformMatrix4fv(shadowClip,1,GL_FALSE,map.world_to_clip.data());lastShadowClip=map.world_to_clip;
                }
                if(!cacheUniforms||lastShadowBias!=bias){glUniform2fv(shadowBias,1,bias.data());lastShadowBias=bias;}
                if(realtime->stats)++realtime->stats->shadow_receivers;
            }
        }
        if(!cacheUniforms||lastShadowSampling!=sampling){
            glUniform4fv(shadowSampling,1,sampling.data());lastShadowSampling=sampling;
        }
    }
    void ApplySkyOcclusion(const Pal4MaterialState& state,bool hasNormals,const SceneMaterialLighting* realtime) {
        if(skySampling<0)return;
        std::array<float,3> sampling{};
        if(realtime&&hasNormals&&!state.sky&&state.normal_response!=Pal4NormalResponse::unlit){
            const auto& map=realtime->sky_occlusion;
            if(map.texture&&map.strength!=0.f){
                if(!std::isfinite(map.strength)||map.strength<0.f||map.strength>1.f||
                   !std::isfinite(map.texel_size[0])||map.texel_size[0]<=0.f||
                   !std::isfinite(map.texel_size[1])||map.texel_size[1]<=0.f)
                    throw std::invalid_argument("invalid PAL4 scene sky occlusion settings");
                sampling={map.texel_size[0],map.texel_size[1],map.strength};
                if(!cacheUniforms||lastSkyClip!=map.world_to_clip){
                    glUniformMatrix4fv(skyClip,1,GL_FALSE,map.world_to_clip.data());
                    lastSkyClip=map.world_to_clip;
                }
            }
        }
        if(!cacheUniforms||lastSkySampling!=sampling){
            glUniform3fv(skySampling,1,sampling.data());
            lastSkySampling=sampling;
        }
    }
    void Apply(const Pal4MaterialState& state,bool hasNormals) {
        shader->use();
        ApplyCross(state,crossTransform,lastCross);
        const auto* realtime=ScopedSceneMaterialLighting::Current();
        const bool capture=waterCapture>=0&&realtime&&realtime->q01_water_reflection_capture;
        const int captureMode=capture?(state.blend?2:1):0;
        if(waterCapture>=0&&(!cacheUniforms||lastWaterCapture!=captureMode)){
            glUniform1i(waterCapture,captureMode);lastWaterCapture=captureMode;
        }
        ApplyRealtime(state,hasNormals,realtime,capture);
        if(capture){
            ApplyDrawInputs(state,true,true);
            rw::SetRenderState(rw::ZTESTENABLE,1);
            rw::SetRenderState(rw::ZWRITEENABLE,1);
            return;
        }
        const auto& look=state.particle_look;
        const std::array<float,4> particle=look.optimized?
            std::array<float,4>{1.f,look.daylight,look.scene_depth?look.near_plane:0.f,look.far_plane}:
            std::array<float,4>{};
        if(particleLook>=0 && (!cacheUniforms || lastParticleLook!=particle)){
            glUniform4fv(particleLook,1,particle.data());lastParticleLook=particle;
        }
        ApplyDirectionalShadow(state,hasNormals,realtime);
        ApplySkyOcclusion(state,hasNormals,realtime);
        const bool hdFlora=realtime&&state.q01_ground_flora_hd;
        if(!cacheUniforms||lastGroundFloraHd!=hdFlora){
            glUniform1i(q01GroundFloraHd,hdFlora);lastGroundFloraHd=hdFlora;
        }
        const bool maskedFoliage=realtime&&state.q01_foliage_detail_masked;
        if(q01FoliageDetailMasked>=0&&(!cacheUniforms||lastFoliageDetailMasked!=maskedFoliage)){
            glUniform1i(q01FoliageDetailMasked,maskedFoliage);lastFoliageDetailMasked=maskedFoliage;
        }
        const float shortTurf=realtime?state.q01_short_turf:0.f;
        if(q01ShortTurf>=0&&(!cacheUniforms||lastShortTurf!=shortTurf)){
            glUniform1f(q01ShortTurf,shortTurf);lastShortTurf=shortTurf;
        }
        const bool shadeLeaf=q01Leaf>=0&&realtime&&hasNormals&&!state.sky&&state.diffuse&&
            state.q01_leaf_sunlight&&state.normal_response==Pal4NormalResponse::foliage;
        const bool orientLeaf=shadeLeaf&&state.normal_map;
        const bool leafDetail=shadeLeaf&&state.q01_leaf_detail;
        if(q01LeafDetailEnabled>=0&&(!cacheUniforms||lastLeafDetailEnabled!=leafDetail)){
            glUniform1i(q01LeafDetailEnabled,leafDetail);lastLeafDetailEnabled=leafDetail;
        }
        if(leafDetail)rw::gl3::setTexture(kQ01LeafDetailTextureUnit,state.q01_leaf_detail);
        const bool leafCoverage=realtime&&LeafCoverage(state);
        std::array<float,4> leaf{0.f,0.f,0.f,leafCoverage?1.f:0.f};
        if(shadeLeaf){
            if(!std::isfinite(state.q01_leaf_cluster)||state.q01_leaf_cluster<0.f||state.q01_leaf_cluster>1.f)
                throw std::invalid_argument("invalid Q01 leaf cluster exposure");
            leaf[0]=1.f;
            leaf[1]=state.q01_leaf_cluster;
            leaf[2]=orientLeaf?1.f:0.f;
        }
        if(q01Leaf>=0&&(!cacheUniforms||lastLeaf!=leaf)){
            glUniform4fv(q01Leaf,1,leaf.data());lastLeaf=leaf;
        }
        std::array<float,2> map{};
        float woodDetail=0.f;
        const bool packedWood=state.q01_wood_detail!=Q01WoodDetailKind::none;
        const bool alignedBark=state.q01_wood_detail==Q01WoodDetailKind::bark_aligned;
        const bool woodPath=packedWood&&q01WoodDetail>=0&&state.normal_response!=Pal4NormalResponse::unlit;
        const bool normalPath=!packedWood&&
            (state.normal_response==Pal4NormalResponse::stone||state.normal_response==Pal4NormalResponse::wood);
        if(orientLeaf){
            // The dedicated leaf response reads the atlas's own weight; never
            // send it through the stone/wood normal strength or green sign.
            rw::gl3::setTexture(2,state.normal_map);
            if(realtime->stats)++realtime->stats->normal_mapped;
        }else if(realtime&&normalMap>=0&&hasNormals&&state.normal_map&&!state.sky&&
           (normalPath||woodPath)){
            const auto strength=realtime->normal_strength,sign=realtime->normal_green_sign;
            if(!std::isfinite(strength)||strength<0||strength>1||(sign!=1&&sign!=-1))
                throw std::invalid_argument("invalid scene normal map settings");
            map={alignedBark&&strength>0.f?1.05f:strength,woodPath?1.f:sign};
            if(strength>0){
                rw::gl3::setTexture(2,state.normal_map);
                const bool trim=state.q01_wood_detail==Q01WoodDetailKind::cabin_trim;
                const bool cabin=state.q01_wood_detail==Q01WoodDetailKind::cabin||trim||
                    state.q01_wood_detail==Q01WoodDetailKind::cabin_uv;
                if(woodPath)woodDetail=float(state.q01_wood_detail);
                if(realtime->stats){
                    ++realtime->stats->normal_mapped;
                    if(woodPath && state.q01_wood_detail!=Q01WoodDetailKind::terrain_uv &&
                       state.q01_wood_detail!=Q01WoodDetailKind::stone_uv &&
                       state.q01_wood_detail!=Q01WoodDetailKind::foliage_uv &&
                       state.q01_wood_detail!=Q01WoodDetailKind::prop_uv && !state.q01_surface_original_uv)
                        ++realtime->stats->q01_wood_detail_draws[cabin?0:1];
                }
            }
        }
        if(!cacheUniforms||lastNormalMap!=map){glUniform2fv(normalMap,1,map.data());lastNormalMap=map;}
        if(q01WoodDetail>=0&&(!cacheUniforms||lastWoodDetail!=woodDetail)){
            glUniform1f(q01WoodDetail,woodDetail);lastWoodDetail=woodDetail;
        }
        const bool barkAxis=realtime&&hasNormals&&!state.sky&&state.diffuse&&state.q01_bark_axis;
        if(q01BarkAxis>=0&&(!cacheUniforms||lastBarkAxis!=barkAxis)){
            glUniform1i(q01BarkAxis,barkAxis);lastBarkAxis=barkAxis;
        }
        const bool barkHeight=barkAxis&&alignedBark&&state.q01_bark_height&&map[0]>0.f;
        if(q01BarkHeight>=0&&(!cacheUniforms||lastBarkHeight!=barkHeight)){
            glUniform1i(q01BarkHeight,barkHeight);lastBarkHeight=barkHeight;
        }
        const bool barkRest=barkAxis&&state.q01_bark_geometry;
        if(q01BarkRest>=0&&(!cacheUniforms||lastBarkRest!=barkRest)){
            glUniform1i(q01BarkRest,barkRest);lastBarkRest=barkRest;
        }
        ApplyDrawInputs(state,realtime!=nullptr,false);
    }
    void ApplyDrawInputs(const Pal4MaterialState& state,bool realtime,bool capture){
        for (int channel=0;channel<2;++channel) {
            const auto matrix=UvMatrix(state.uv[channel]);
            std::array<std::uint32_t,9> bits{};
            for(std::size_t i=0;i<bits.size();++i)bits[i]=std::bit_cast<std::uint32_t>(matrix[i]);
            if(!cacheUniforms||!uvValid[channel]||uvBits[channel]!=bits){
                glUniformMatrix3fv(this->uv[channel],1,GL_FALSE,matrix.data());
                uvBits[channel]=bits;uvValid[channel]=true;
            }
        }
        std::array<std::uint32_t,4> nextColor{};
        for(std::size_t i=0;i<nextColor.size();++i)nextColor[i]=std::bit_cast<std::uint32_t>(state.color[i]);
        if(!cacheUniforms||!colorValid||colorBits!=nextColor){glUniform4fv(color,1,state.color.data());colorBits=nextColor;colorValid=true;}
        const float lighting[]{state.saturation[0],state.saturation[1],state.saturation[2],state.brightness};
        std::array<std::uint32_t,4> nextLight{};
        for(std::size_t i=0;i<nextLight.size();++i)nextLight[i]=std::bit_cast<std::uint32_t>(lighting[i]);
        if(!cacheUniforms||!lightValid||lightBits!=nextLight){glUniform4fv(light,1,lighting);lightBits=nextLight;lightValid=true;}
        const float alphaCutoff=AlphaCutoff(state);
        const auto nextCutoff=std::bit_cast<std::uint32_t>(alphaCutoff);
        if(!cacheUniforms||!cutoffValid||cutoffBits!=nextCutoff){glUniform1f(cutoff,alphaCutoff);cutoffBits=nextCutoff;cutoffValid=true;}
        const float skyValue=state.sky?1.f+static_cast<float>(state.sky_treatment):0.f;
        const auto nextSky=std::bit_cast<std::uint32_t>(skyValue);
        if(!cacheUniforms||!skyValid||skyBits!=nextSky){glUniform1f(sky,skyValue);skyBits=nextSky;skyValid=true;}
        rw::gl3::setTexture(0,state.diffuse);
        rw::gl3::setTexture(1,realtime?nullptr:state.lightmap);
        const bool blend=!capture&&state.blend;
        rw::SetRenderState(rw::VERTEXALPHA,blend);
        // C8888 storage need not imply blending for fully opaque source data.
        rw::gl3::setAlphaBlend(blend);
    }
    void ApplyRealtime(const Pal4MaterialState& state,bool hasNormals,const SceneMaterialLighting* realtime,bool capture) {
        std::array<float,4> direction{};
        std::array<float,9> spectrum{};
        std::array<float,3> water{};
        if(realtime && realtime->q01_water_tuning && state.q01_water!=Q01WaterKind::none){
            const auto kind=static_cast<unsigned>(state.q01_water);
            water={float(kind),realtime->water_seconds,std::clamp(realtime->water_daylight,0.f,1.f)};
            if(!capture&&realtime->stats && kind<=realtime->stats->q01_water_draws.size())
                ++realtime->stats->q01_water_draws[kind-1];
        }
        if(q01Water>=0&&(!cacheUniforms||lastWater!=water)){
            glUniform3fv(q01Water,1,water.data());lastWater=water;
        }
        const auto wind=FoliageWeather(state,realtime);
        if(weatherWind>=0&&(!cacheUniforms||lastWeatherWind!=wind)){
            glUniform4fv(weatherWind,1,wind.data());lastWeatherWind=wind;
        }
        std::array<float,4> wet{};
        if(realtime){
            const auto surface=state.q01_rain_surface;
            const bool wettable=surface!=Q01RainSurfaceKind::none;
            const bool creek=water[0]==float(Q01WaterKind::surface);
            const float rain=wettable||creek?WeatherAmount(realtime->weather_rain):0.f;
            const float wetness=wettable?WeatherAmount(realtime->weather_wetness):0.f;
            if(rain>0.f||wetness>0.f)wet={wetness,rain,WeatherSeconds(*realtime),float(surface)};
        }
        if(weatherSurface>=0&&(!cacheUniforms||lastWeatherSurface!=wet)){
            glUniform4fv(weatherSurface,1,wet.data());lastWeatherSurface=wet;
        }
        if(capture){
            // Puddle reflection uses the exact same sky strength as color.
            std::copy(realtime->unlit_color.begin(),realtime->unlit_color.end(),spectrum.begin()+6);
            if(!cacheUniforms||lastRealtimeSpectrum!=spectrum){
                glUniform3fv(realtimeSpectrum,3,spectrum.data());lastRealtimeSpectrum=spectrum;
            }
            return;
        }
        if(campfire>=0){
            const auto local=realtime&&!state.sky?realtime->campfire:std::array<float,4>{};
            if(!cacheUniforms||lastCampfire!=local){
                glUniform4fv(campfire,1,local.data());lastCampfire=local;
            }
        }
        const bool tuneFoliage = realtime && state.q01_foliage && !state.sky;
        const float transport=realtime?realtime->daylight_transport:0.f;
        const float rockProjection=realtime&&hasNormals&&state.diffuse&&!state.sky&&!state.q01_surface_original_uv&&
            (state.normal_response==Pal4NormalResponse::stone || state.q01_mountain)&&
            state.diffuse->getAddressU()==rw::Texture::WRAP&&state.diffuse->getAddressV()==rw::Texture::WRAP?
            realtime->q01_rock_projection*(state.q01_mountain?.72f:1.f):0.f;
        const float mountain=realtime && hasNormals && !state.sky
            ? realtime->q01_rock_projection*(state.q01_mountain?1.f:state.q01_canopy?-.88f:0.f) : 0.f;
        if(q01Mountain>=0 && (!cacheUniforms || lastMountain!=mountain)){
            glUniform1f(q01Mountain,mountain);lastMountain=mountain;
        }
        if(realtime){
            const auto& d=realtime->direction;
            const auto length=std::hypot(d[0],d[1],d[2]);
            if(!std::isfinite(length)||length<=0 || !std::isfinite(realtime->ambient)||realtime->ambient<0 ||
               !std::isfinite(realtime->key)||realtime->key<0 ||
               !std::isfinite(transport)||transport<0.f||transport>1.f||
               !std::isfinite(rockProjection)||rockProjection<0.f||rockProjection>1.f)
                throw std::invalid_argument("invalid PAL4 scene material lighting");
            for(std::size_t i=0;i<3;++i){
                const auto ambient=realtime->ambient_color[i],key=realtime->key_color[i],unlit=realtime->unlit_color[i];
                if(!std::isfinite(ambient)||ambient<0||!std::isfinite(key)||key<0||!std::isfinite(unlit)||unlit<0)
                    throw std::invalid_argument("invalid PAL4 scene lighting color");
                spectrum[i]=realtime->ambient*ambient;spectrum[3+i]=realtime->key*key;spectrum[6+i]=unlit;
            }
            const bool unlit=state.sky||state.normal_response==Pal4NormalResponse::unlit;
            const auto response=state.normal_response;
            const float mode=unlit?4.f:!hasNormals?1.f:response==Pal4NormalResponse::foliage?3.f:
                response==Pal4NormalResponse::terrain?5.f:response==Pal4NormalResponse::stone?6.f:response==Pal4NormalResponse::wood?7.f:2.f;
            direction={d[0]/length,d[1]/length,d[2]/length,mode};
            if(auto* stats=realtime->stats){
                if(unlit)++stats->unlit;
                else if(!hasNormals)++stats->ambient_only;
                else if(response==Pal4NormalResponse::foliage)++stats->foliage;
                else if(response==Pal4NormalResponse::terrain)++stats->terrain;
                else if(response==Pal4NormalResponse::stone)++stats->stone;
                else if(response==Pal4NormalResponse::wood)++stats->wood;
                else if(state.blend)++stats->alpha;
                else ++stats->opaque;
            }
        }
        if(!cacheUniforms||lastRealtimeDir!=direction){glUniform4fv(realtimeDir,1,direction.data());lastRealtimeDir=direction;}
        if(!cacheUniforms||lastRealtimeSpectrum!=spectrum){glUniform3fv(realtimeSpectrum,3,spectrum.data());lastRealtimeSpectrum=spectrum;}
        if(!cacheUniforms||lastQ01Foliage!=tuneFoliage){
            glUniform1f(q01Foliage,tuneFoliage?1.f:0.f);lastQ01Foliage=tuneFoliage;
        }
        if(!cacheUniforms||lastDaylightTransport!=transport){
            glUniform1f(daylightTransport,transport);lastDaylightTransport=transport;
        }
        if(q01RockProjection>=0&&(!cacheUniforms||lastRockProjection!=rockProjection)){
            glUniform1f(q01RockProjection,rockProjection);lastRockProjection=rockProjection;
        }
    }
    ~Impl() {
        if(pipeline)pipeline->destroy();
        if(depthShader)depthShader->destroy();
        if(shader)shader->destroy();
    }
};
thread_local Pal4Pipeline::Impl* Pal4Pipeline::Impl::active{};

Pal4Pipeline::Pal4Pipeline() : impl_(std::make_unique<Impl>()) {
    const char* vs[]{rw::gl3::shaderDecl,rw::gl3::header_vert_src,weather_vertex_source,
                     q01_cross_vertex_source,vertex_source,nullptr};
    const char* fs[]{rw::gl3::shaderDecl,rw::gl3::header_frag_src,rw::gl3::directionalShadowFragment,
                     alpha_source,kRainSurfaceResponse,fragment_source,nullptr};
    impl_->shader=rw::gl3::Shader::create(vs,fs);
    if(!impl_->shader)throw std::runtime_error("PAL4 GL3 material Shader::create failed");
    if(const auto error=glGetError();error!=GL_NO_ERROR)throw std::runtime_error("PAL4 GL3 material Shader::create GL error "+std::to_string(error));
    const auto program=impl_->shader->program;
    impl_->uv[0]=glGetUniformLocation(program,"p4_uv0");
    impl_->uv[1]=glGetUniformLocation(program,"p4_uv1");
    impl_->color=glGetUniformLocation(program,"p4_color");
    impl_->light=glGetUniformLocation(program,"p4_light");
    impl_->cutoff=glGetUniformLocation(program,"p4_cutoff");
    impl_->sky=glGetUniformLocation(program,"p4_sky");
    impl_->realtimeDir=glGetUniformLocation(program,"p4_realtime_dir");
    impl_->realtimeSpectrum=glGetUniformLocation(program,"p4_realtime_spectrum[0]");
    impl_->normalMap=glGetUniformLocation(program,"p4_normal_map");
    impl_->q01Foliage=glGetUniformLocation(program,"p4_q01_foliage");
    impl_->q01RockProjection=glGetUniformLocation(program,"p4_q01_rock_projection");
    impl_->q01WoodDetail=glGetUniformLocation(program,"p4_q01_wood_detail");
    impl_->q01BarkAxis=glGetUniformLocation(program,"p4_q01_bark_axis");
    impl_->q01BarkHeight=glGetUniformLocation(program,"p4_q01_bark_height");
    impl_->q01BarkRest=glGetUniformLocation(program,"p4_q01_bark_rest");
    impl_->q01Leaf=glGetUniformLocation(program,"p4_q01_leaf");
    impl_->q01LeafDetailEnabled=glGetUniformLocation(program,"p4_q01_leaf_detail_enabled");
    if(const auto leafDetail=glGetUniformLocation(program,"p4_q01_leaf_detail");leafDetail>=0){
        impl_->shader->use();glUniform1i(leafDetail,kQ01LeafDetailTextureUnit);
    }
    impl_->q01GroundFloraHd=glGetUniformLocation(program,"p4_q01_ground_flora_hd");
    impl_->q01FoliageDetailMasked=glGetUniformLocation(program,"p4_q01_foliage_detail_masked");
    impl_->q01ShortTurf=glGetUniformLocation(program,"p4_q01_short_turf");
    impl_->q01Water=glGetUniformLocation(program,"p4_q01_water");
    impl_->waterCapture=glGetUniformLocation(program,"p4_water_reflection_capture");
    impl_->q01Mountain=glGetUniformLocation(program,"p4_q01_mountain");
    impl_->particleLook=glGetUniformLocation(program,"p4_particle_look");
    impl_->weatherWind=glGetUniformLocation(program,"p4_weather_wind");
    impl_->weatherSurface=glGetUniformLocation(program,"p4_weather_surface");
    impl_->campfire=glGetUniformLocation(program,"p4_campfire");
    impl_->crossTransform={glGetUniformLocation(program,"p4_q01_cross_pivot_scale"),
                           glGetUniformLocation(program,"p4_q01_cross_axis_angle")};
    if(const auto particleDepth=glGetUniformLocation(program,"p4_particle_scene_depth");particleDepth>=0){
        impl_->shader->use();
        glUniform1i(particleDepth,kEffectParticleDepthTextureUnit);
    }
    impl_->daylightTransport=glGetUniformLocation(program,"p4_daylight_transport");
    impl_->shadowClip=glGetUniformLocation(program,"p4_shadow_clip");
    impl_->shadowSampling=glGetUniformLocation(program,"p4_shadow_sampling");
    impl_->shadowBias=glGetUniformLocation(program,"p4_shadow_bias");
    impl_->skyClip=glGetUniformLocation(program,"p4_sky_clip");
    impl_->skySampling=glGetUniformLocation(program,"p4_sky_sampling");
    if(const auto skyDepth=glGetUniformLocation(program,"p4_sky_depth");skyDepth>=0){
        impl_->shader->use();
        glUniform1i(skyDepth,kSceneSkyShadowTextureUnit);
    }
    const char* depthVs[]{rw::gl3::shaderDecl,rw::gl3::header_vert_src,weather_vertex_source,
                          q01_cross_vertex_source,depth_vertex_source,nullptr};
    const char* depthFs[]{rw::gl3::shaderDecl,rw::gl3::header_frag_src,alpha_source,depth_fragment_source,nullptr};
    impl_->depthShader=rw::gl3::Shader::create(depthVs,depthFs);
    if(!impl_->depthShader)throw std::runtime_error("PAL4 GL3 shadow depth Shader::create failed");
    const auto depthProgram=impl_->depthShader->program;
    impl_->depthClip=glGetUniformLocation(depthProgram,"p4_shadow_clip");
    impl_->depthUv=glGetUniformLocation(depthProgram,"p4_uv0");
    impl_->depthColor=glGetUniformLocation(depthProgram,"p4_color");
    impl_->depthCutoff=glGetUniformLocation(depthProgram,"p4_cutoff");
    impl_->depthWind=glGetUniformLocation(depthProgram,"p4_weather_wind");
    impl_->depthCrossTransform={glGetUniformLocation(depthProgram,"p4_q01_cross_pivot_scale"),
                                glGetUniformLocation(depthProgram,"p4_q01_cross_axis_angle")};
    if(const auto error=glGetError();error!=GL_NO_ERROR)throw std::runtime_error("PAL4 GL3 material uniform lookup GL error "+std::to_string(error));
    impl_->pipeline=rw::gl3::ObjPipeline::create();
    if(!impl_->pipeline)throw std::runtime_error("PAL4 GL3 material ObjPipeline::create failed");
    impl_->pipeline->instanceCB=rw::gl3::defaultInstanceCB;
    impl_->pipeline->uninstanceCB=rw::gl3::defaultUninstanceCB;
    impl_->pipeline->renderCB=Impl::Draw;
}
Pal4Pipeline::~Pal4Pipeline()=default;
void Pal4Pipeline::Render(rw::Atomic& atomic,const Pal4MaterialState& state,std::optional<unsigned> mesh) {
    const bool depth=ScopedSceneShadowDepth::Current()!=nullptr;
    if(const auto* lighting=ScopedSceneMaterialLighting::Current();lighting&&lighting->q01_water_reflection_capture){
        const bool creek=state.q01_water==Q01WaterKind::surface||state.q01_water==Q01WaterKind::waterfall;
        const bool puddle=state.q01_rain_surface==Q01RainSurfaceKind::soil;
        if(depth||impl_->waterCapture<0||state.sky||(!creek&&!puddle))return;
    }
    if(state.q01_leaf_cross_pass){
        const auto& locations=depth?impl_->depthCrossTransform:impl_->crossTransform;
        if(locations[0]<0||locations[1]<0||!ScopedSceneMaterialLighting::Current()||
           !state.diffuse||state.q01_leaf_cross.pivot_scale[3]<=0.f)return;
    }
    if(depth&&!CanCastSceneShadow(state))return;
    profile::RenderDetailScope timing(profile::RenderDetail::pipeline);
    auto* previous=Impl::active;
    auto* previous_pipeline=atomic.pipeline;
    Impl::active=impl_.get();
    impl_->state=&state;
    impl_->mesh=mesh;
    struct Restore {Impl& self;rw::Atomic& atomic;rw::ObjPipeline* pipeline;Impl* active;
        ~Restore(){atomic.pipeline=pipeline;self.state=nullptr;self.mesh.reset();Impl::active=active;}} restore{*impl_,atomic,previous_pipeline,previous};
    struct NormalStageRestore {
        rw::gl3::TextureStageState state{};
        bool active{};
        ~NormalStageRestore(){if(active)rw::gl3::setTextureStageState(2,&state);}
    } normalStage;
    if(!depth&&state.normal_map&&ScopedSceneMaterialLighting::Current())normalStage.active=rw::gl3::getTextureStageState(2,&normalStage.state)!=0;
    struct LeafDetailStageRestore {
        rw::gl3::TextureStageState state{};
        bool active{};
        ~LeafDetailStageRestore(){if(active)rw::gl3::setTextureStageState(kQ01LeafDetailTextureUnit,&state);}
    } leafDetailStage;
    if(!depth&&state.q01_leaf_detail&&ScopedSceneMaterialLighting::Current())
        leafDetailStage.active=rw::gl3::getTextureStageState(kQ01LeafDetailTextureUnit,&leafDetailStage.state)!=0;
    atomic.pipeline=impl_->pipeline;
    atomic.render();
}
void Pal4Pipeline::RenderImmediate(std::span<rw::gl3::Im3DVertex> vertices,rw::Matrix& model,const Pal4MaterialState& state) {
    if(ScopedSceneShadowDepth::Current())return;
    if(const auto* lighting=ScopedSceneMaterialLighting::Current();lighting&&lighting->q01_water_reflection_capture)return;
    struct Restore {rw::gl3::Shader* previous=rw::gl3::im3dOverrideShader;
        ~Restore(){rw::gl3::im3dOverrideShader=previous;}} restore;
    impl_->Apply(state,false);rw::gl3::im3dOverrideShader=impl_->shader;
    rw::im3d::Transform(vertices.data(),static_cast<rw::int32>(vertices.size()),&model,rw::im3d::EVERYTHING);
    profile::Draw(static_cast<std::uint32_t>(vertices.size()),0,impl_->shader->program,
                  TextureId(state.diffuse),TextureId(state.lightmap),1);
    rw::im3d::RenderPrimitive(rw::PRIMTYPETRILIST);rw::im3d::End();
}
} // namespace pal4::graphics
