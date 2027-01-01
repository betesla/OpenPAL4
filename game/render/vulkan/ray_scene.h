#pragma once
#include "render/vulkan/vulkan_host.h"
#include "render/vulkan/ray_query_device.h"
#include "render/vulkan/ray_geometry.h"
#include "render/vulkan/ray_materials.h"
#include <memory>
#include <cstdio>

namespace pal4::vulkan {
struct RaySurfaces {VkDescriptorBufferInfo world{},objects{};};
#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure) && !defined(__SWITCH__) && !defined(PAL4_R36S)
namespace ray {
class GpuScene;
class DynamicScene;
struct CastList;
void note(const char* result,std::uint64_t triangles,std::uint64_t bytes)noexcept;
struct StaticWorld {
    Host* host{};
    Geometry triangles;
    std::vector<HitRecord> materials;
    std::shared_ptr<GpuScene> scene;
    bool rejected{};
};
}
// One pin per submission, including for read-only reuse. No global current map.
class RayFrame {
    std::shared_ptr<ray::GpuScene> pinned;
    bool visible{},builder{};
    ray::DynamicScene* motion{}; // borrowed from pinned until fence retirement
public:
    void bind(ray::StaticWorld*) noexcept;
    VkAccelerationStructureKHR handle()const noexcept;
    VkCommandBuffer prelude()const noexcept;
    ray::CastList* casters()noexcept;
    RaySurfaces surfaces()const noexcept;
    VkCommandBuffer motionPrelude()noexcept;
    std::uint32_t actorPrefix()const noexcept;
    void accepted()noexcept;
    void retire()noexcept;
};
inline VkAccelerationStructureKHR CurrentRayScene(Host& host)noexcept{
    auto* frame=host.rayFrame();
    return frame?frame->handle():VK_NULL_HANDLE;
}
class StaticRaySource {
    std::unique_ptr<ray::StaticWorld> world;
public:
    template<class Scene,class Alpha,class Reader>
    void capture(Host* host,const Scene& scene,const Alpha& alpha,Reader reader) noexcept{
        if(!host || !scene.bsp_source || scene.dff_source)return;
        auto* support=host->rayQueryDevice();
        if(!support)return;
        try{
            auto pending=std::make_unique<ray::StaticWorld>();
            pending->host=host;
            pending->triangles.capture(scene,alpha,support->maxPrimitives);
            if(host->wantsBounce()){
                try{reader(pending->materials,pending->triangles);}
                catch(...){ray::note("materials-rejected",0,0);}
            }
            world=std::move(pending);
        }catch(...){ray::note("source-incompatible",0,0);}
    }
    template<class Appearances>
    void select(Host* host,const Appearances& a)const noexcept{
        if(!host)return;
        if(auto* frame=host->rayFrame()){
            const bool valid=world && world->host==host && !world->rejected && world->triangles.compatible(a);
            frame->bind(valid?world.get():nullptr);
        }
    }
};
#else
class StaticRaySource {
public:
    template<class... Args> void capture(const Args&...)noexcept{}
    template<class... Args> void select(const Args&...)const noexcept{}
};
class RayFrame {
public:
    RaySurfaces surfaces()const noexcept{return {};}
    VkCommandBuffer prelude()const noexcept{return VK_NULL_HANDLE;}
    VkCommandBuffer motionPrelude()noexcept{return VK_NULL_HANDLE;}
    std::uint32_t actorPrefix()const noexcept{return 0;}
    void accepted()noexcept{}
    void retire()noexcept{}
};
#endif
}
