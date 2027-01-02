#include "core/characters/monster_scene_registration.h"
#include "core/characters/monster_frame_profile.h"
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pal4::portable {
struct MonsterSceneRegistration::Impl {
    SceneCollision& collision;const ObjectCollisionGeometry& geometry;std::uint32_t manager;
    FillFrames frames;Model model;Eligibility eligibility;bool script_enter,registered{};
    std::vector<Matrix> scratch;
    // Geometry is immutable during registration. Cache only transforms already
    // accepted by SceneCollision, not eligibility (queried live on contact).
    struct PublishedPose {
        Matrix frame,model;
        bool Matches(const Matrix& f,const Matrix& m)const noexcept{
            return std::memcmp(frame.data(),f.data(),sizeof(float)*frame.size())==0 &&
                   std::memcmp(model.data(),m.data(),sizeof(float)*model.size())==0;
        }
    };
    // Consecutive non-empty atomics on one frame share a frozen transform.
    // The builder borrows the stable binding, not the current source pose.
    struct Binding {
        std::uint32_t handle{};
        PublishedPose* pose{};
    };
    std::vector<Binding> shapes;
    std::vector<PublishedPose> published;
    std::vector<ObjectCollisionBounds> local_bounds;
    Impl(SceneCollision& c,const ObjectCollisionGeometry& g,std::uint32_t m,FillFrames f,Model x,Eligibility e,bool s)
        :collision(c),geometry(g),manager(m),frames(std::move(f)),model(std::move(x)),eligibility(std::move(e)),script_enter(s) {
        if(!m || m>std::numeric_limits<std::uint32_t>::max()-0x6d4u || !frames || !model || !eligibility)
            throw std::invalid_argument("monster collision requires live owner and geometry services");
    }
    void Unregister(){
        for(auto& shape:shapes)if(shape.handle){collision.Remove(shape.handle);shape={};}
        shapes.clear();published.clear();local_bounds.clear();registered=false;
    }
};
MonsterSceneRegistration::MonsterSceneRegistration(SceneCollision& c,const ObjectCollisionGeometry& g,
    std::uint32_t m,Frames f,Model x,Eligibility e,bool s)
    :MonsterSceneRegistration(c,g,m,f?FillFrames{[f=std::move(f)](auto& out){out=f();}}:FillFrames{},
                              std::move(x),std::move(e),s){}
MonsterSceneRegistration::MonsterSceneRegistration(SceneCollision& c,const ObjectCollisionGeometry& g,
    std::uint32_t m,FillFrames f,Model x,Eligibility e,bool s):impl_(std::make_unique<Impl>(c,g,m,std::move(f),std::move(x),std::move(e),s)){}
MonsterSceneRegistration::~MonsterSceneRegistration(){if(impl_->registered){try{impl_->Unregister();}catch(...){std::terminate();}}}
bool MonsterSceneRegistration::Registered() const noexcept{return impl_->registered;}
void MonsterSceneRegistration::Register(){
    auto& s=*impl_;if(s.registered)throw std::logic_error("monster collision already registered");
    std::vector<Matrix> frames;s.frames(frames);const auto model=s.model();s.shapes.resize(s.geometry.atomics.size());s.registered=true;
    try{
        s.published.reserve(s.shapes.size()); // includes space for every possible split
        s.local_bounds.resize(s.shapes.size());
        for(std::size_t i=0;i<s.geometry.atomics.size();++i){
            const auto& atomic=s.geometry.atomics[i];if(atomic.triangles.empty())continue;
            CollisionObjectProperties p;p.owner=s.manager;p.mode=1;p.callback=s.script_enter?0:s.manager+0x6d4u;
            auto triangles=TransformObjectCollision(atomic,frames,model);
            s.local_bounds[i]=LocalCollisionBounds(atomic);
            s.shapes[i].handle=s.collision.Add(CollisionGroup::object,triangles,p,[&s,i]{return s.eligibility(i);});
            if(!i || !s.shapes[i-1].handle || atomic.frame!=s.geometry.atomics[i-1].frame)
                s.published.push_back({frames.at(atomic.frame),model});
            s.shapes[i].pose=&s.published.back();
        }
        s.scratch=std::move(frames);
    }catch(...){s.Unregister();throw;}
}
void MonsterSceneRegistration::Sync(){
    auto& s=*impl_;if(!s.registered)throw std::logic_error("monster collision not registered");
    // Keep this invocation's pose private even if a supplier re-enters.
    auto frames=std::move(s.scratch);
    const auto model=[&]{
        detail::MonsterTimer timing(detail::MonsterMetric::pose);
        s.frames(frames);
        return s.model();
    }();
    for(std::size_t i=0;i<s.shapes.size();){
        auto* pose=s.shapes[i].pose;
        if(!pose){++i;continue;}
        const auto& frame=frames.at(s.geometry.atomics[i].frame);
        const auto more=[&]{return i<s.shapes.size() && s.shapes[i].pose==pose;};
        if(pose->Matches(frame,model)){
            do{s.collision.RequireReplaceable(s.shapes[i].handle);++i;}while(more());
            continue;
        }
        const auto first=i;
        try{
            do{
                const auto bounds=[&]{
                    detail::MonsterTimer timing(detail::MonsterMetric::transform);
                    return TransformCollisionBounds(s.local_bounds[i],frame,model);
                }();
                detail::MonsterTimer timing(detail::MonsterMetric::replace);
                auto& binding=s.shapes[i];
                s.collision.ReplaceDeferred(binding.handle,bounds,[atomic=&s.geometry.atomics[i],&binding]{
                    return TransformCollisionPose(*atomic,binding.pose->frame,binding.pose->model);
                });
                ++i;
            }while(more());
        }catch(...){
            // ReplaceDeferred only installs a builder. If one update fails,
            // preserve exactly the prefix already accepted and the old tail.
            // A split consumes a previously unused slot, without allocation.
            if(i!=first){
                s.published.push_back({frame,model});
                for(auto k=first;k<i;++k)s.shapes[k].pose=&s.published.back();
            }
            throw;
        }
        *pose={frame,model};
    }
    s.scratch=std::move(frames);
}
void MonsterSceneRegistration::Unregister(){impl_->Unregister();}
}
