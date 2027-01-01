// SPDX-License-Identifier: MIT
// Secondary-motion kernel adapted from 北风7P / Pal4Plus Dance Stage
// realtime/springs.cpp and contacts.inc. Local data only, no host DLL.
// The profile owns the skeleton mapping; this code sees no game actor IDs.
#pragma once
#include "core/characters/local_pose_scope.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::mods::secondary {
using Joint=portable::LocalJoint;
struct V {
    float x=0,y=0,z=0;
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(float s)const{return {x*s,y*s,z*s};}
    float dot(V b)const{return x*b.x+y*b.y+z*b.z;}
    V cross(V b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    float len()const{return std::sqrt(dot(*this));}
    V unit()const{return *this*(1/std::max(.00001f,len()));}
    V limit(float r)const{return *this*(r/std::max(r,len()));}
};
struct Q {
    V v; float w=1;
    Q inverse()const{return {v*(-1),w};}
    Q norm() const {
        float s=1/std::sqrt(std::max(1e-9f,w*w+v.dot(v)));
        return {v*s,w*s};
    }
    Q operator*(Q b)const{return {b.v*w+v*b.w+v.cross(b.v),w*b.w-v.dot(b.v)};}
    V apply(V a)const{return a+v.cross(v.cross(a)+a*w)*2;}
};
inline V offset(const Joint& b){return {b.t[0],b.t[1],b.t[2]};}
inline Q rotation(const Joint& b){return Q{{b.q[0],b.q[1],b.q[2]},b.q[3]}.norm();}
inline void store(Joint& b,Q q){b.q[0]=q.v.x;b.q[1]=q.v.y;b.q[2]=q.v.z;b.q[3]=q.w;}

enum class Kind {hair,cuff,tassel,sleeve,silk,hem};
struct Chain {int root,end;Kind kind;};

struct Rig {
    std::vector<int> ids,parents;
    std::vector<Chain> chains;
    std::array<int,2> trunk{};
    std::array<std::array<int,2>,8> links{};
    std::array<float,8> radius{};
};
// Soft point/capsule contacts for the free tips. Never translate the root or sew panels.
struct Limbs {
    struct Capsule { V a,ab; float inv,r0,dr; };
    Capsule limbs[8]{};
    int count=0;
    void build(const Rig& rig,const V* p){
        auto link=[&](int from,int to,float r,float end){

            if(from<0 || to<0)return;
            V start=p[from],delta=p[to]-start;
            if(delta.len()<.1f)return;
            limbs[count++]={start,delta,1.f/delta.dot(delta),r,end-r};
        };
        for(int side:{0,4}){
            const float* r=rig.radius.data()+side;
            const auto* e=rig.links.data()+side;
            link(e[0][0],e[0][1],r[0],(r[0]+r[1])*.5f);
            link(e[1][0],e[1][1],r[1],r[1]*.77f);
            link(e[2][0],e[2][1],r[2],r[3]);
            link(e[3][0],e[3][1],r[3],r[3]*.72f);
        }
    }
    V guardKnee(const V* p,int hip,V anchor,V goal,V point)const{
        if(count!=8 || hip<0 || hip>253)return point;
        V knee=p[hip+1], upper=(knee-p[hip]).unit(),lower=(p[hip+2]-knee).unit();
        V radial=anchor-p[hip];
        radial=(radial-upper*radial.dot(upper)).unit();
        const int side=(p[hip]-limbs[0].a).len()<.01f?0:4;
        const float fold=std::clamp(1.f-upper.dot(lower),0.f,1.f);
        V normal=(radial+(upper-lower)*(.38f*fold)).unit();
        const float dist=limbs[side].r0+fold*.46f;
        float push=std::clamp(dist-(point-knee).dot(normal),0.f,1.14f);
        return point+normal*push+(goal-point)*(.04f*fold);
    }
    V clear(V x,V ref)const{
        V correction;
        for(int j=0;j<count;++j){
            const auto& c=limbs[j];
            float t=std::clamp((x-c.a).dot(c.ab)*c.inv,0.f,1.f);
            V center=c.a+c.ab*t;
            V d=x-center;
            float overlap=c.r0+c.dr*t-d.len();
            if(overlap<=0)continue;
            V normal=(d.len()<.05f?ref-center:d).unit();
            correction=correction+normal*overlap;
        }
        return x+correction.limit(.8f);
    }
};
struct Particle {V velocity,point;};
struct Attachment {V anchor;Q frame;};
inline float armFreedom(float u){
    return .10f+.90f*u*u*(3.f-2.f*u);
}
struct Motion {

    bool active{};
    float time{};
    std::string clip;
    Particle tip[256]{};
    Attachment previous[256]{};
    V pelvis,chest;
    int frames=0;
    V repel(V point,float radius) const {
        const V axis=chest-pelvis;
        const float t=std::clamp((point-pelvis).dot(axis)/std::max(.01f,axis.dot(axis)),0.f,1.f);
        V v=point-(pelvis+axis*t);
        return point+v.unit()*std::max(0.f,radius-v.len());
    }

    float advance(std::span<Joint> joints,const Rig& rig,float seconds,std::string_view name,int percent){
        if(joints.size()!=rig.ids.size() || joints.size()<2 || joints.size()>256 ||
           !std::isfinite(seconds) || percent<0 || percent>140)
            throw std::runtime_error("Invalid spring pose");
        for(std::size_t i=0;i<joints.size();++i){
            const auto& v=joints[i];
            if(v.id!=rig.ids[i] || v.parent!=rig.parents[i])
                throw std::runtime_error("Spring profile and submitted HAnim differ");
            if(!(offset(v).len()<100000.f))throw std::runtime_error("Invalid joint translation");
            for(auto value:v.q)if(!std::isfinite(value))throw std::runtime_error("Invalid joint rotation");
        }
        const float strength=float(percent)*.01f;
        const float dt=seconds-time;
        const bool reset=!active || clip!=name || dt<0 || dt>.12f;
        active=true;time=seconds;clip=name;
        if(reset)frames=0;
        if(reset || dt>0)++frames;
        auto* b=joints.data();
        V p[256]; Q q[256];
        for(std::size_t i=0;i<joints.size();++i){
            const int parent=b[i].parent;
            q[i]=rotation(b[i]);p[i]=offset(b[i]);
            if(parent>=0){
                p[i]=p[parent]+q[parent].apply(p[i]);
                q[i]=(q[parent]*q[i]).norm();
            }
        }
        pelvis=p[rig.trunk[0]];
        chest=p[rig.trunk[1]];
        float largest=0;
        Limbs limbs;
        limbs.build(rig,p);
        // Each panel uses the actual interpolated local pose as the torsion reference.
        // Reproject to fixed segment length after integration. Never write translations.
        for(const auto& chain:rig.chains) {
            const auto kind=chain.kind;
            const bool silk=kind==Kind::silk,sleeve=kind==Kind::sleeve,hem=kind==Kind::hem;
            const bool cloth=silk||sleeve;
            const bool onArm=cloth||kind==Kind::cuff;
            float total=0,along=0;
            if(onArm)for(int j=chain.root+1;j<chain.end;++j)total+=offset(b[j]).len();
            for(int i=chain.root;i<chain.end;++i){
                const float u=float(i-chain.root)/std::max(1,chain.end-chain.root-1);
                // Transport the proximal cuff in the rotating arm frame. Blend
                // toward world-space inertia with distance, not bone count.
                if(onArm && i>chain.root){
                    along+=offset(b[i]).len();
                    q[i]=(q[b[i].parent]*rotation(b[i])).norm();
                }
                const float freedom=onArm?armFreedom(std::min(1.f,along/std::max(.001f,total))):1.f;
                const float speed=(silk?13.f:sleeve?16.f:hem?31.f-15.f*u:kind==Kind::hair?28.f:22.f)+19.f*(1.f-freedom);
                const float cone=silk?.83f:sleeve?.65f:hem?.135f+.18f*u:kind==Kind::hair?.32f:.42f;
                auto& s=tip[i];
                V arm=q[i].apply(offset(b[i+1]));
                const float length=arm.len();
                if(length<.01f)continue;
                V anchor=p[i],goal=anchor+arm;
                if(onArm){
                    auto& prev=previous[i];
                    if(!reset && dt>0 && strength>0){
                        const Q swing=(q[i]*prev.frame.inverse()).norm();
                        const float follow=1.f-freedom;
                        s.point=s.point+(anchor+swing.apply(s.point-prev.anchor)-s.point)*follow;
                        s.velocity=s.velocity+(swing.apply(s.velocity)-s.velocity)*follow;
                    }
                    prev={anchor,q[i]};
                }
                if(reset || strength==0 || (goal-s.point).len()>length*4+10) s={{},goal};
                if(!reset && dt>0 && strength>0) {
                    // Damped spring with semi-implicit Euler integration and bounded substeps.
                    const int steps=std::max(1,int(std::ceil(dt*120)));
                    const float step=dt/steps;
                    V v=s.velocity;
                    for(int j=0;j<steps;j++){
                        V accel=(goal-s.point)*(speed*speed);
                        if(cloth)accel.y-=130*freedom;
                        v=(v+accel*step)*std::exp(-(hem?1.19f:1.42f)*speed*step);
                        V next=s.point+v*step;
                        if(cloth)next=repel(next,silk?6.2f:5.2f);
                        if(onArm || hem)next=limbs.clear(next,goal);
                        if(hem && i==chain.root && std::size_t(b[i].parent+2)<joints.size())next=limbs.guardKnee(p,b[i].parent,anchor,goal,next);
                        next.y=std::max(next.y,.45f);
                        V direction=(next-anchor).unit();
                        direction=(arm.unit()+(direction-arm.unit()).limit(cone*strength*freedom)).unit();
                        s.point=anchor+direction*length;
                        v=v-direction*v.dot(direction);
                    }
                    s.velocity=v.limit(200);
                }
                if(reset || strength==0 || !std::isfinite(s.point.dot(s.point))){s={{},goal};continue;}
                const V a=arm.unit(), d=(s.point-anchor).unit();
                if(a.dot(d)<.1f)continue;
                const Q swing=Q{a.cross(d),1+a.dot(d)}.norm();
                q[i]=(swing*q[i]).norm();
                store(b[i],(q[b[i].parent].inverse()*q[i]).norm());
                p[i+1]=anchor+d*length;
                largest=std::max(largest,(p[i+1]-goal).len());
            }
        }
        return largest;
    }
};
} // namespace pal4::mods::secondary
