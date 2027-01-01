#include "render/vulkan/ray_scene.h"
#include "render/vulkan/query_audit.h"
#include "render/vulkan/ray_motion.h"
#include "render/vulkan/directional_frame.h"
#include "render/vulkan/local_frame.h"
#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure) && !defined(__SWITCH__) && !defined(PAL4_R36S)
#include <algorithm>
#include <cstring>
#include <utility>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace pal4::vulkan {
namespace ray {
void note(const char* state,std::uint64_t triangles,std::uint64_t bytes)noexcept{
    constexpr auto fmt="ray-scene %s triangles=%llu allocationBytes=%llu";
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO,"PAL4",fmt,state,
                        static_cast<unsigned long long>(triangles),static_cast<unsigned long long>(bytes));
#else
    std::fprintf(stderr,fmt,state,static_cast<unsigned long long>(triangles),static_cast<unsigned long long>(bytes));
    std::fputc('\n',stderr);
#endif
}
namespace {
void check(VkResult r){if(r!=VK_SUCCESS)throw std::runtime_error("ray allocation or command rejected");}
void require(bool ok){if(!ok)throw std::runtime_error("ray device limit");}
struct Device {
    Host& host;
    VkDevice dev;
    const RayQueryDevice& rt;
    VkPhysicalDeviceMemoryProperties heaps{};
    explicit Device(Host& h):host(h),dev(h.device()),rt(*h.rayQueryDevice()){
        vkGetPhysicalDeviceMemoryProperties(h.physicalDevice(),&heaps);
    }
    bool room(std::uint32_t i,VkDeviceSize bytes)const{
        VkDeviceSize used{},budget{};
#ifdef VK_EXT_memory_budget
        if(rt.memoryQuery){
            VkPhysicalDeviceMemoryBudgetPropertiesEXT b{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
            VkPhysicalDeviceMemoryProperties2 h{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
            h.pNext=&b;rt.memoryQuery(host.physicalDevice(),&h);
            used=b.heapUsage[i];budget=b.heapBudget[i];
            if(!budget)return false;
        }
#endif
        return fits(bytes,rt.sceneBytes,rt.heapBytes[i],heaps.memoryHeaps[i].size,budget,used);
    }
};
struct Buffer {
    Device& d;
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    VkDeviceAddress address{};
    VkDeviceSize bytes{};
    std::uint32_t heap{};
    bool coherent{},mappable{};
    explicit Buffer(Device& device):d(device){}
    Buffer(const Buffer&)=delete;
    ~Buffer(){
        if(buffer)vkDestroyBuffer(d.dev,buffer,nullptr);
        if(memory){
            vkFreeMemory(d.dev,memory,nullptr);
            d.rt.sceneBytes-=bytes;d.rt.heapBytes[heap]-=bytes;
        }
    }
    void init(VkDeviceSize size,VkBufferUsageFlags usage,bool upload=false){
        require(size && size<=deviceLimit);
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size=size;ci.usage=usage|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT_KHR;
        ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        VkBuffer next{};check(vkCreateBuffer(d.dev,&ci,nullptr,&next));buffer=next;
        VkMemoryRequirements r{};vkGetBufferMemoryRequirements(d.dev,buffer,&r);
        const auto required=upload?VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT:VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        auto find=[&](bool prefer)->std::uint32_t{
            for(std::uint32_t i=0;i<d.heaps.memoryTypeCount;++i){
                const auto& mt=d.heaps.memoryTypes[i];
                if(!(r.memoryTypeBits&(1u<<i)) || !(mt.propertyFlags&required))continue;
                if(prefer && !(mt.propertyFlags&VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))continue;
                if(mt.propertyFlags&(VK_MEMORY_PROPERTY_PROTECTED_BIT|VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT))continue;
                if(d.room(mt.heapIndex,r.size))return i;
            }
            return UINT32_MAX;
        };
        auto index=find(upload);if(upload && index==UINT32_MAX)index=find(false);
        require(index!=UINT32_MAX);
        heap=d.heaps.memoryTypes[index].heapIndex;
        coherent=(d.heaps.memoryTypes[index].propertyFlags&VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)!=0;
        mappable=(d.heaps.memoryTypes[index].propertyFlags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)!=0;
        VkMemoryAllocateFlagsInfo flags{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
        flags.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT_KHR;
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        alloc.allocationSize=r.size;alloc.memoryTypeIndex=index;alloc.pNext=&flags;
        VkDeviceMemory handle{};check(vkAllocateMemory(d.dev,&alloc,nullptr,&handle));memory=handle;
        bytes=r.size;d.rt.sceneBytes+=bytes;d.rt.heapBytes[heap]+=bytes;
        check(vkBindBufferMemory(d.dev,buffer,memory,0));
        VkBufferDeviceAddressInfoKHR info{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO_KHR};
        info.buffer=buffer;address=d.rt.bufferAddress(d.dev,&info);require(address!=0);
    }
    void store(const void* src,std::size_t length){
        require(length<=bytes);
        void* data{};check(vkMapMemory(d.dev,memory,0,VK_WHOLE_SIZE,0,&data));
        std::memcpy(data,src,length);
        VkResult result=VK_SUCCESS;
        if(!coherent){
            VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
            range.memory=memory;range.size=VK_WHOLE_SIZE;
            result=vkFlushMappedMemoryRanges(d.dev,1,&range);
        }
        vkUnmapMemory(d.dev,memory);check(result);
    }
};
struct Structure {
    Buffer storage;
    VkAccelerationStructureKHR object{};
    explicit Structure(Device& d):storage(d){}
    ~Structure(){if(object)storage.d.rt.destroy(storage.d.dev,object,nullptr);}
    void init(VkAccelerationStructureTypeKHR kind,VkDeviceSize size){
        storage.init(size,VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR);
        VkAccelerationStructureCreateInfoKHR info{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
        info.type=kind;info.buffer=storage.buffer;info.size=size;
        VkAccelerationStructureKHR handle{};
        check(storage.d.rt.create(storage.d.dev,&info,nullptr,&handle));object=handle;
    }
    VkDeviceAddress address()const{
        VkAccelerationStructureDeviceAddressInfoKHR info{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
        info.accelerationStructure=object;
        auto result=storage.d.rt.address(storage.d.dev,&info);
        require(result && result%256==0);return result;
    }
};
struct Build {
    VkAccelerationStructureGeometryKHR geometry{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    VkAccelerationStructureBuildGeometryInfoKHR info{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
    VkAccelerationStructureBuildRangeInfoKHR range{};
    Build(VkAccelerationStructureTypeKHR type,std::uint32_t count){
        info.type=type;info.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        info.mode=VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        info.geometryCount=1;info.pGeometries=&geometry;range.primitiveCount=count;
    }
    VkDeviceSize allocate(Structure& s){
        VkAccelerationStructureBuildSizesInfoKHR size{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        auto& d=s.storage.d;
        d.rt.sizes(d.dev,VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,&info,&range.primitiveCount,&size);
        s.init(info.type,size.accelerationStructureSize);
        info.dstAccelerationStructure=s.object;
        return size.buildScratchSize;
    }
    void record(Device& d,VkCommandBuffer cmd,VkDeviceAddress scratch){
        info.scratchData.deviceAddress=scratch;
        const auto* ranges=&range;
        d.rt.build(cmd,1,&info,&ranges);
    }
};
struct Temporary {
    Buffer vertices,instance,scratch;
    std::unique_ptr<Buffer> staging;
    VkCommandPool pool{};
    VkCommandBuffer command{};
    explicit Temporary(Device& d):vertices(d),instance(d),scratch(d){}
    ~Temporary(){if(pool)vkDestroyCommandPool(vertices.d.dev,pool,nullptr);}
    void record(Device& d,Build& blas,Build& tlas,VkDeviceAddress alignedScratch,Buffer* records,VkDeviceSize dataSize){
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.flags=VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        poolInfo.queueFamilyIndex=d.host.queueFamily();
        VkCommandPool handle{};check(vkCreateCommandPool(d.dev,&poolInfo,nullptr,&handle));pool=handle;
        VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        alloc.commandPool=pool;alloc.commandBufferCount=1;alloc.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        check(vkAllocateCommandBuffers(d.dev,&alloc,&command));
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(command,&begin));
        if(staging && records){
            VkBufferCopy copy{0,0,dataSize};
            vkCmdCopyBuffer(command,staging->buffer,records->buffer,1,&copy);
            VkMemoryBarrier visible{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            visible.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;visible.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                 0,1,&visible,0,nullptr,0,nullptr);
        }
        // Host writes were flushed before queue submission. This is outside
        // any render pass; the same scratch address serves both builds.
        constexpr auto as=VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        constexpr auto read=VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
        constexpr auto write=VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        blas.record(d,command,alignedScratch);
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask=read|write;barrier.dstAccessMask=read|write;
        vkCmdPipelineBarrier(command,as,as,0,1,&barrier,0,nullptr,0,nullptr);
        tlas.record(d,command,alignedScratch);
        barrier.srcAccessMask=write;barrier.dstAccessMask=read;
        vkCmdPipelineBarrier(command,as,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0,1,&barrier,0,nullptr,0,nullptr);
        check(vkEndCommandBuffer(command));
    }
};
}
#include "render/vulkan/ray_motion_build.inc"
class GpuScene {
    Device device;
    Structure bottom,top;
    std::unique_ptr<Buffer> records;
    std::unique_ptr<Temporary> temp;
    std::array<MotionSlot,4> motionSlots; // same fixed upper bound as SurfaceHost::Impl::slots
    Lifetime life;
    std::uint32_t primitives;
    std::uint64_t bytes()const noexcept{
        return bottom.storage.bytes+top.storage.bytes+(records?records->bytes:0)+
            (temp?temp->vertices.bytes+temp->instance.bytes+temp->scratch.bytes+(temp->staging?temp->staging->bytes:0):0);
    }
public:
    GpuScene(Host& host,const Geometry& source,std::span<const HitRecord> materials):device(host),bottom(device),top(device),
        temp(std::make_unique<Temporary>(device)),primitives(std::uint32_t(source.points.size()/3)){
        require(primitives && primitives<=device.rt.maxPrimitives);
        auto& t=*temp;
        constexpr auto input=VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
        t.vertices.init(source.points.size()*sizeof(Position),input,true);
        require(t.vertices.address%4==0);
        t.vertices.store(source.points.data(),source.points.size()*sizeof(Position));
        Build b(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,primitives);
        b.geometry.geometryType=VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        b.geometry.flags=VK_GEOMETRY_OPAQUE_BIT_KHR;
        auto& tri=b.geometry.geometry.triangles;
        tri={VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR};
        tri.vertexFormat=VK_FORMAT_R32G32B32_SFLOAT;tri.vertexData.deviceAddress=t.vertices.address;
        tri.vertexStride=sizeof(Position);tri.maxVertex=std::uint32_t(source.points.size()-1);
        tri.indexType=VK_INDEX_TYPE_NONE_KHR;
        const auto first=b.allocate(bottom);
        VkAccelerationStructureInstanceKHR instance{};
        instance.transform.matrix[0][0]=instance.transform.matrix[1][1]=instance.transform.matrix[2][2]=1.f;
        instance.mask=0xff;
        instance.flags=VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
        instance.accelerationStructureReference=bottom.address();
        t.instance.init(sizeof(instance),input,true);
        require(t.instance.address%16==0);t.instance.store(&instance,sizeof(instance));
        Build a(VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,1);
        a.geometry.geometryType=VK_GEOMETRY_TYPE_INSTANCES_KHR;
        auto& instances=a.geometry.geometry.instances;
        instances={VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR};
        instances.data.deviceAddress=t.instance.address;
        const auto second=a.allocate(top);
        const auto alignment=device.rt.scratchAlignment;
        auto scratch=std::max<VkDeviceSize>(1,std::max(first,second));
        require(alignment && alignment<=deviceLimit && scratch<=deviceLimit-alignment);
        t.scratch.init(scratch+alignment-1,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        if(materials.size()==primitives){
            try{
                auto table=std::make_unique<Buffer>(device);
                table->init(materials.size_bytes(),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT);
                if(table->mappable)table->store(materials.data(),materials.size_bytes());
                else{
                    auto upload=std::make_unique<Buffer>(device);
                    upload->init(materials.size_bytes(),VK_BUFFER_USAGE_TRANSFER_SRC_BIT,true);
                    upload->store(materials.data(),materials.size_bytes());
                    t.staging=std::move(upload);
                }
                records=std::move(table);
                note("world-materials",primitives,records->bytes);
            }catch(...){note("material-budget-fallback",primitives,0);}
        }
        t.record(device,b,a,aligned(t.scratch.address,alignment),records.get(),materials.size_bytes());
    }
    VkDescriptorBufferInfo surface()const noexcept{
        return records?VkDescriptorBufferInfo{records->buffer,0,primitives*sizeof(HitRecord)}:VkDescriptorBufferInfo{};
    }
    DynamicScene* motion()noexcept{
        auto& host=device.host;
        auto* sun=host.directionalFrame();
        auto slot=host.frameSlot();
        if(slot>=motionSlots.size())return nullptr;
        auto n=sun && sun->light.mode==portable::DirectionalLight::Mode::query?
            sun->light.dynamicTriangles:0u;
        if(local::query(host))n=std::max(n,local::get(host)->light.dynamicTriangles);
        return motionSlots[slot].acquire(device,bottom,n,records && sun && sun->light.bounceEnabled());
    }
    ~GpuScene(){note("release",primitives,bytes());}
    VkAccelerationStructureKHR handle()const noexcept{return top.object;}
    VkCommandBuffer command()const noexcept{return life.includeBuild()?temp->command:VK_NULL_HANDLE;}
    void submitted()noexcept{
        life.accept();note("submitted",primitives,bytes());
    }
    void retire()noexcept{
        if(life.complete()){
            temp.reset();
            note("built",primitives,bytes());
        }
    }
};
}
void RayFrame::bind(ray::StaticWorld* world)noexcept{
    visible=false;
    if(!world || world->rejected)return;
    if(pinned && pinned!=world->scene)return; // never evict a TLAS already referenced in this command
    if(!world->scene){
        try{
            world->scene=std::make_shared<ray::GpuScene>(*world->host,world->triangles,world->materials);
        }catch(...){
            ray::note("build-rejected",world->triangles.points.size()/3,0);
            world->rejected=true;
        }
        std::vector<ray::Position>{}.swap(world->triangles.points);
        std::vector<ray::HitRecord>{}.swap(world->materials);
    }
    if(!pinned){
        pinned=world->scene;
        if(pinned)motion=pinned->motion();
    }
    visible=bool(pinned);
}
VkAccelerationStructureKHR RayFrame::handle()const noexcept{
    if(!visible)return VK_NULL_HANDLE;
    return motion?motion->handle():pinned->handle();
}
RaySurfaces RayFrame::surfaces()const noexcept{
    if(!visible)return {};
    return {pinned->surface(),motion?motion->surface():VkDescriptorBufferInfo{}};
}
ray::CastList* RayFrame::casters()noexcept{return visible && motion?&motion->list:nullptr;}
VkCommandBuffer RayFrame::motionPrelude()noexcept{return motion?motion->finish():VK_NULL_HANDLE;}
std::uint32_t RayFrame::actorPrefix()const noexcept{return motion?motion->list.actorCount:0;}
VkCommandBuffer RayFrame::prelude()const noexcept{return pinned?pinned->command():VK_NULL_HANDLE;}
void RayFrame::accepted()noexcept{
    builder=prelude()!=VK_NULL_HANDLE;
    if(builder)pinned->submitted();
    if(motion)motion->submitted();
}
void RayFrame::retire()noexcept{
    if(builder)pinned->retire();
    motion=nullptr;pinned.reset();builder=visible=false;
}
}
#endif
