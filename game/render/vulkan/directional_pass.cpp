#include "render/vulkan/query_audit.h"
#include "render/vulkan/directional_pass.h"
#include "render/vulkan/local_frame.h"
#include "render/vulkan/dynamic_receiver.h"
#include "render/vulkan/skin_surface.h"
#include "render/vulkan/atomic_mesh.h"
#include "render/vulkan/ray_scene.h"
#include "render/vulkan/mods/directional_shader.h"
#include <array>
#include <cstring>
#include <cstdio>
#include <map>
#include <tuple>
#include <stdexcept>
#include <utility>
#ifdef __ANDROID__
#include <android/log.h>
#endif
namespace pal4::vulkan {
namespace {
using Light=portable::DirectionalLight;
#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure)
using SunTlas=VkAccelerationStructureKHR;
constexpr auto sunAs=VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
#else
using SunTlas=VkBuffer; // unused: raster layout has only binding 0
constexpr auto sunAs=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
SunTlas CurrentRayScene(Host&){return VK_NULL_HANDLE;}
#endif
void check(VkResult r){if(r!=VK_SUCCESS)throw std::runtime_error("directional resource rejected");}
void trace(const char* line)noexcept{
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO,"PAL4","directional %s",line);
#else
    std::fprintf(stderr,"directional %s\n",line);
#endif
}
struct Data {
    std::array<float,4> direction,color,bias;
    std::uint32_t fragments{},rays{},hits{},dynamicHits{},actorHits{},padding[3]{};
    std::array<float,4> eye{},bounce{},sky{};
    std::uint32_t reflectionQueries{},reflectionHits{},indirectQueries{},indirectHits{};
    std::uint32_t visibilityQueries{},obstructions{},litReflections{},litIndirect{};
    std::array<std::array<float,4>,4> posRadius{},rgbPower{},penumbra{};
    std::uint32_t pointRays{},pointHits{},pointMovingHits{},pointPartial{};
    std::uint32_t skinSamples{},objectSamples{},softHits{},hullCount{};
    std::array<receivers::Proxy,8> proxies{};
    std::array<std::uint32_t,4> exactInfo{};
    std::array<std::array<std::uint32_t,4>,8> exactRanges{};
    std::array<std::array<float,4>,384> exactVertices{};
    std::array<std::uint32_t,8> exactPerHull{};
};
static_assert(sizeof(Data)==6960 && offsetof(Data,exactInfo)==640 && offsetof(Data,exactRanges)==656 && offsetof(Data,exactVertices)==784 && offsetof(Data,exactPerHull)==6928 && offsetof(Data,skinSamples)==368 && offsetof(Data,proxies)==384 && offsetof(Data,posRadius)==160 && offsetof(Data,pointRays)==352 && offsetof(Data,eye)==80 && offsetof(Data,reflectionQueries)==128 && offsetof(Data,hits)==56 && offsetof(Data,actorHits)==64);
struct Variant {
    VkDevice dev{};
    VkRenderPass renderPass{};
    VkDescriptorSetLayout descriptor{};
    VkPipelineLayout layout{};
    VkShaderModule vertex{},fragment{};
    std::array<VkPipeline,3> pipeline{};
    bool query{},audit{},bounce{},points{};
    ~Variant(){
        for(auto p:pipeline)if(p)vkDestroyPipeline(dev,p,nullptr);
        if(vertex)vkDestroyShaderModule(dev,vertex,nullptr);
        if(fragment)vkDestroyShaderModule(dev,fragment,nullptr);
        if(layout)vkDestroyPipelineLayout(dev,layout,nullptr);
        if(descriptor)vkDestroyDescriptorSetLayout(dev,descriptor,nullptr);
    }
    void init(Host& h,VkDescriptorSetLayout texture,VkRenderPass pass,VkSampleCountFlagBits samples,bool ray,bool counters,bool extra,bool lamps,unsigned finish=0){
        dev=h.device();renderPass=pass;query=ray;audit=counters;
        points=lamps;bounce=extra&&!points;
        const auto code=finish?vkmods::CompileSkin():points?vkmods::CompilePoints(ray,counters):vkmods::CompileDirectional(ray,counters,bounce);
        auto make=[&](const auto& words){
            VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            ci.codeSize=words.size()*4;ci.pCode=words.data();
            VkShaderModule handle{};check(vkCreateShaderModule(dev,&ci,nullptr,&handle));return handle;
        };
        vertex=make(code.vertex);fragment=make(code.fragment);
        VkDescriptorSetLayoutBinding bindings[]{
            {0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
            {1,sunAs,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
            {2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
            {3,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
        VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        set.bindingCount=query?(bounce?4:2):1;set.pBindings=bindings;
        if(!finish){VkDescriptorSetLayout ds{};check(vkCreateDescriptorSetLayout(dev,&set,nullptr,&ds));descriptor=ds;}
        // Sets 0 and 1 and the push range match the original layout exactly.
        VkDescriptorSetLayout sets[]{texture,texture,finish?texture:descriptor,texture};
        VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,128};
        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layoutInfo.setLayoutCount=finish?4:3;layoutInfo.pSetLayouts=sets;
        layoutInfo.pushConstantRangeCount=1;layoutInfo.pPushConstantRanges=&push;
        VkPipelineLayout l{};check(vkCreatePipelineLayout(dev,&layoutInfo,nullptr,&l));layout=l;

        VkPipelineShaderStageCreateInfo stages[2]{};
        for(auto& stage:stages){stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;stage.pName="main";}
        stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vertex;
        stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=fragment;
        VkVertexInputBindingDescription input{0,sizeof(AtomicVertex),VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attributes[]{
            {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(AtomicVertex,position)},
            {1,0,VK_FORMAT_R32G32_SFLOAT,offsetof(AtomicVertex,uv)},
            {2,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(AtomicVertex,color)},
            {3,0,VK_FORMAT_R32G32_SFLOAT,offsetof(AtomicVertex,lightUv)},
            {4,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(AtomicVertex,environmentColor)}};
        VkPipelineVertexInputStateCreateInfo vertices{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vertices.vertexBindingDescriptionCount=1;vertices.pVertexBindingDescriptions=&input;
        vertices.vertexAttributeDescriptionCount=finish?5:(bounce||points)?3:1;vertices.pVertexAttributeDescriptions=attributes;
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount=viewport.scissorCount=1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode=VK_POLYGON_MODE_FILL;raster.lineWidth=1.f;raster.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=samples;
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable=VK_TRUE;depth.depthCompareOp=VK_COMPARE_OP_EQUAL;
        VkPipelineColorBlendAttachmentState multiply{};
        multiply.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT;
        multiply.blendEnable=VK_TRUE;multiply.srcColorBlendFactor=VK_BLEND_FACTOR_ZERO;
        multiply.dstColorBlendFactor=VK_BLEND_FACTOR_SRC_COLOR;multiply.colorBlendOp=VK_BLEND_OP_ADD;
        if(bounce){
            multiply.srcColorBlendFactor=VK_BLEND_FACTOR_ONE;
            multiply.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        }
        if(points){
            multiply.srcColorBlendFactor=VK_BLEND_FACTOR_ONE;
            multiply.dstColorBlendFactor=VK_BLEND_FACTOR_ONE;
        }
        if(finish){
            // Same three material passes as AtomicPipelineVariants: opaque,
            // depth-writing alpha and read-only soft edges.
            depth.depthCompareOp=VK_COMPARE_OP_LESS_OR_EQUAL;
            depth.depthWriteEnable=finish!=3;
            multiply.colorWriteMask|=VK_COLOR_COMPONENT_A_BIT;
            multiply.blendEnable=finish!=1;
            multiply.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
            multiply.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            multiply.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
            multiply.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            multiply.alphaBlendOp=VK_BLEND_OP_ADD;
        }
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount=1;blend.pAttachments=&multiply;
        const VkDynamicState dyn[]{VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamic.dynamicStateCount=2;dynamic.pDynamicStates=dyn;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.stageCount=2;info.pStages=stages;info.pVertexInputState=&vertices;info.pInputAssemblyState=&assembly;
        info.pViewportState=&viewport;info.pRasterizationState=&raster;info.pMultisampleState=&ms;
        info.pDepthStencilState=&depth;info.pColorBlendState=&blend;info.pDynamicState=&dynamic;
        info.layout=layout;info.renderPass=pass;
        for(unsigned i=0;i<3;++i){
            raster.cullMode=i==0?VK_CULL_MODE_NONE:i==1?VK_CULL_MODE_BACK_BIT:VK_CULL_MODE_FRONT_BIT;
            check(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&info,nullptr,&pipeline[i]));
        }
    }
};
struct Slot final : DirectionalReadback {
    VkDevice dev{};
    VkDescriptorPool pool{};
    VkDescriptorSet set{};
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    void* mapped{};
    bool coherent{};
    Variant* pipeline{};
    SunTlas bound{};
    std::uint64_t frames{},triangles{},draws{};
    unsigned skinDraws{},objectDraws{},rasterHulls{};
    // Widen only a captured query slot. bufferBytes() remains strictly the
    // size of Data to copy, never the size of the extended histogram.
    bool requested{},prefixValid{},wide{};
    AuditFrameKey auditKey{};
    std::unique_ptr<std::array<receivers::AuditItem,8>> auditedHulls;
    std::size_t bufferBytes()const noexcept{return pipeline && pipeline->audit && !pipeline->query ? sizeof(Data) : offsetof(Data,exactPerHull);}
    ~Slot() override{
        if(pool)vkDestroyDescriptorPool(dev,pool,nullptr);
        if(mapped)vkUnmapMemory(dev,memory);
        if(buffer)vkDestroyBuffer(dev,buffer,nullptr);
        if(memory)vkFreeMemory(dev,memory,nullptr);
    }
    void init(Host& h,Variant& v){
        pipeline=&v;dev=h.device();
        VkDescriptorPoolSize sizes[]{{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,v.query && v.bounce?3u:1u},{sunAs,1}};
        VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pci.maxSets=1;pci.poolSizeCount=v.query?2:1;pci.pPoolSizes=sizes;
        VkDescriptorPool next{};check(vkCreateDescriptorPool(dev,&pci,nullptr,&next));pool=next;
        VkDescriptorSetAllocateInfo aci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        aci.descriptorPool=pool;aci.descriptorSetCount=1;aci.pSetLayouts=&v.descriptor;
        check(vkAllocateDescriptorSets(dev,&aci,&set));
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;ci.size=wide?queryaudit::captureBytes:bufferBytes();ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        VkBuffer b{};check(vkCreateBuffer(dev,&ci,nullptr,&b));buffer=b;
        VkMemoryRequirements r{};vkGetBufferMemoryRequirements(dev,b,&r);
        VkPhysicalDeviceMemoryProperties m{};vkGetPhysicalDeviceMemoryProperties(h.physicalDevice(),&m);
        for(unsigned i=0;i<m.memoryTypeCount;++i){
            auto flags=m.memoryTypes[i].propertyFlags;
            if(!(r.memoryTypeBits&(1u<<i)) || !(flags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) ||
               (flags&VK_MEMORY_PROPERTY_PROTECTED_BIT))continue;
            VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            alloc.allocationSize=r.size;alloc.memoryTypeIndex=i;
            VkDeviceMemory a{};
            if(vkAllocateMemory(dev,&alloc,nullptr,&a)!=VK_SUCCESS)continue;
            memory=a;coherent=(flags&VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)!=0;break;
        }
        if(!memory)throw std::runtime_error("no host-visible directional buffer");
        check(vkBindBufferMemory(dev,b,memory,0));
        void* ptr{};check(vkMapMemory(dev,memory,0,VK_WHOLE_SIZE,0,&ptr));mapped=ptr;
    }
    VkMappedMemoryRange range()const noexcept{
        VkMappedMemoryRange r{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};r.memory=memory;r.size=VK_WHOLE_SIZE;return r;
    }
#include "render/vulkan/query_slot.inc"
    void begin(const Light& light,SunTlas tlas,const portable::RenderCamera* camera,RaySurfaces hits){
        auditKey=pipeline->audit ? auditFrameKey : AuditFrameKey{}; auditedHulls.reset();
        queryMap.reset();queryFailure=nullptr;
        queryCapture=(auditKey.frame && pipeline->query)?&Slot::bindQuery:nullptr;
        skinDraws=objectDraws=rasterHulls=0;
        bound=tlas;draws=triangles=0;prefixValid=true;requested=light.mode==Light::Mode::query;
        Data data{{light.toLight[0],light.toLight[1],light.toLight[2],light.strength},
                  {light.color[0],light.color[1],light.color[2],light.shadow},
                  {light.bias,light.distance,0,0}};
        if(camera){
            const bool perspective=camera->projection==portable::RenderProjection::perspective;
            const auto& c=perspective?camera->eye:camera->at;
            data.eye={c[0],c[1],c[2],perspective?1.f:0.f};
            data.bounce={light.reflection,light.roughness,light.indirect,light.bounceDistance};
            data.sky={light.sky[0],light.sky[1],light.sky[2],hits.objects.buffer?1.f:0.f};
        }
        if(pipeline->points || pipeline->bounce){
            auto* packet=portable::points::live();
            if(pipeline->points && (!packet||!camera))throw std::logic_error("missing local light frame");
            if(packet && camera){
                data.bias[3]=float(packet->count);
                for(unsigned i=0;i<packet->count;++i){
                    const auto& l=packet->lights[i];
                    data.posRadius[i]={l.position[0],l.position[1],l.position[2],l.radius};
                    data.rgbPower[i]={l.color[0],l.color[1],l.color[2],l.power};
                    data.penumbra[i]={l.shadow,l.emitter,float(l.samples),0};
                }
            }
        }
        std::memcpy(mapped,&data,bufferBytes());
        if(!coherent){auto r=range();check(vkFlushMappedMemoryRanges(dev,1,&r));}
        VkDescriptorBufferInfo bi{buffer,0,wide?queryaudit::captureBytes:bufferBytes()};
        VkWriteDescriptorSet writes[4]{};
        for(auto& w:writes){w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w.dstSet=set;w.descriptorCount=1;}
        writes[0].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;writes[0].pBufferInfo=&bi;
#if defined(VK_KHR_ray_query) && defined(VK_KHR_acceleration_structure)
        VkWriteDescriptorSetAccelerationStructureKHR as{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
        as.accelerationStructureCount=1;as.pAccelerationStructures=&bound;
        writes[1].dstBinding=1;writes[1].descriptorType=VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        writes[1].pNext=&as;
#endif
        if(pipeline->query && pipeline->bounce){
            if(!hits.world.buffer)throw std::logic_error("missing world hit data");
            for(unsigned i=2;i<4;++i){
                writes[i].dstBinding=i;writes[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                writes[i].pBufferInfo=(i==3 && hits.objects.buffer)?&hits.objects:&hits.world;
            }
        }
        vkUpdateDescriptorSets(dev,pipeline->query?(pipeline->bounce?4:2):1,writes,0,nullptr);
    }
    // Late fill, not a descriptor update. The frame owns the Slot until
    // retirement. All submitted primitives are known before vkQueueSubmit.
    static void publish(DirectionalReadback& report,const receivers::Hulls& hulls,const std::array<receivers::AuditItem,8>* identities)noexcept{
        auto& slot=static_cast<Slot&>(report);
        if(slot.pipeline->query || !hulls.count)return;
        slot.rasterHulls=hulls.count;
        if(slot.pipeline->audit && slot.auditKey.frame && identities)
            slot.auditedHulls.reset(new(std::nothrow) std::array<receivers::AuditItem,8>(*identities));
        auto* dest=static_cast<char*>(slot.mapped);
        std::memcpy(dest+offsetof(Data,hullCount),&hulls.count,sizeof hulls.count);
        std::memcpy(dest+offsetof(Data,proxies),hulls.values.data(),hulls.count*sizeof(receivers::Proxy));
        std::memcpy(dest+offsetof(Data,exactInfo),&hulls.triangleCount,sizeof hulls.triangleCount);
        std::memcpy(dest+offsetof(Data,exactRanges),hulls.exactRanges.data(),sizeof hulls.exactRanges);
        std::memcpy(dest+offsetof(Data,exactVertices),hulls.exactVertices.data(),hulls.triangleCount*3u*sizeof(hulls.exactVertices[0]));
        if(!slot.coherent){
            auto r=slot.range();
            if(vkFlushMappedMemoryRanges(slot.dev,1,&r)!=VK_SUCCESS)slot.prefixValid=false;
        }
    }
    void actorPrefix(std::uint32_t count)noexcept override{
        // Recorded descriptors remain immutable. Only the current slot's
        // mapped input changes, before the queue sees its first reference.
        if(!pipeline->query || !pipeline->audit || !count)return;
        const float boundary=static_cast<float>(count); // <= 65536, exact
        std::memcpy(static_cast<char*>(mapped)+offsetof(Data,bias)+2*sizeof(float),&boundary,sizeof boundary);
        if(!coherent){auto r=range();prefixValid=vkFlushMappedMemoryRanges(dev,1,&r)==VK_SUCCESS;}
    }
    void complete()noexcept override{
        ++frames;
        if(frames>3 && frames%120!=0 && !auditKey.frame)return;
        auto r=range();
        bool valid=pipeline->audit && prefixValid && (coherent || vkInvalidateMappedMemoryRanges(dev,1,&r)==VK_SUCCESS);
        char detail[600]="gpu=unavailable";
        if(valid){
            Data data{};std::memcpy(&data,mapped,bufferBytes());
            if(pipeline->points)
                std::snprintf(detail,sizeof detail,"pointCount=%.0f pointContributions=%u pointQueries=%u pointHits=%u pointMovingHits=%u pointPenumbra=%u",
                    data.bias[3],data.fragments,data.pointRays,data.pointHits,data.pointMovingHits,data.pointPartial);
            else if(pipeline->bounce)
                std::snprintf(detail,sizeof detail,"reflectionQueries=%u reflectionHits=%u litReflections=%u "
                    "indirectQueries=%u indirectHits=%u litIndirect=%u visibilityQueries=%u obstructions=%u "
                    "bouncePointLights=%.0f bouncePointQueries=%u bouncePointOccluded=%u bouncePointDynamic=%u bouncePointContributions=%u bounceProxyOcclusions=%u exactTriangles=%u exactOcclusions=%u",
                    data.reflectionQueries,data.reflectionHits,data.litReflections,
                    data.indirectQueries,data.indirectHits,data.litIndirect,data.visibilityQueries,data.obstructions,
                    data.bias[3],data.pointRays,data.pointHits,data.pointMovingHits,data.pointPartial,data.softHits,data.exactInfo[0],data.exactInfo[1]);
            else std::snprintf(detail,sizeof detail,"gpuFragments=%u gpuQueries=%u gpuHits=%u gpuDynamicHits=%u gpuActorHits=%u",
                          data.fragments,data.rays,data.hits,data.dynamicHits,data.actorHits);
            if(!pipeline->bounce){
                const auto used=std::strlen(detail);
                std::snprintf(detail+used,sizeof detail-used,
                              " skinLit=%u objectLit=%u softHulls=%u softOcclusions=%u exactTriangles=%u exactOcclusions=%u",
                              data.skinSamples,data.objectSamples,data.hullCount,data.softHits,data.exactInfo[0],data.exactInfo[1]);
            }
        }
        char line[800]{};
        std::snprintf(line,sizeof line,"%srequested=%s shader=%s draws=%llu triangles=%llu skinDraws=%u objectDraws=%u rasterHulls=%u %s",
                      pipeline->points?"points ":pipeline->bounce?"bounce ":"",
                      requested?"query":"raster",pipeline->query?"rayQueryEXT":"raster",
                      static_cast<unsigned long long>(draws),static_cast<unsigned long long>(triangles),skinDraws,objectDraws,rasterHulls,detail);
        trace(line);
        if(auditKey.frame && pipeline->audit && pipeline->query)queryReport(valid);
        if(auditKey.frame && pipeline->audit && !pipeline->query){
            std::snprintf(line,sizeof line,"audit-frame serial=%u frame=%u kind=%s shader=%s objects=%s",
                auditKey.serial,auditKey.frame,pipeline->points?"points":pipeline->bounce?"bounce":"sun","raster",auditedHulls?"hull":"unavailable");
            trace(line);
            if(valid && !pipeline->query && auditedHulls){
                Data data{};std::memcpy(&data,mapped,bufferBytes());
                for(unsigned i=0;i<rasterHulls && i<8;++i){
                    const auto& item=(*auditedHulls)[i];
                    std::snprintf(line,sizeof line,"audit-hull serial=%u frame=%u kind=%s hull=%u asset_fnv64=%016llx atomic=%u triangles=%u exactHits=%u bounds=%.5g,%.5g,%.5g:%.5g,%.5g,%.5g",
                        auditKey.serial,auditKey.frame,pipeline->points?"points":pipeline->bounce?"bounce":"sun",i,static_cast<unsigned long long>(item.asset),item.atomic,
                        data.exactRanges[i][1],data.exactPerHull[i],item.low[0],item.low[1],item.low[2],item.high[0],item.high[1],item.high[2]);
                    trace(line);
                }
            }
        }
        auditedHulls.reset();queryMap.reset();queryCapture=nullptr;auditKey={};
    }
};
struct Entry {
    std::unique_ptr<Variant> pipeline;
    std::vector<std::shared_ptr<Slot>> slots;
    bool failed{};
};
}
struct DirectionalPass::Impl {
    std::map<std::tuple<VkRenderPass,VkSampleCountFlagBits,unsigned>,Entry> surfaces;
    std::uint64_t batches[4]{};
    std::uint32_t seen[4]{};
    std::map<std::tuple<VkRenderPass,bool,bool,bool,bool>,Entry> entries;
    std::shared_ptr<Slot> acquire(Host& h,VkDescriptorSetLayout texture,VkRenderPass pass,VkSampleCountFlagBits samples,
                                  const Light& light,SunTlas tlas,bool audit,const portable::RenderCamera* camera,RaySurfaces hits,bool points){
        auto& entry=entries[{pass,bool(tlas),audit,bool(camera),points}];
        if(entry.failed)return {};
        try{
            if(!entry.pipeline){
                auto next=std::make_unique<Variant>();
                next->init(h,texture,pass,samples,bool(tlas),audit,bool(camera),points);
                entry.slots.resize(h.frameSlotCount());
                entry.pipeline=std::move(next);
            }
            // Optional second bank: one independent descriptor per in-flight
            // capture slot. The normal bank, including noncoherent flush sizes
            // and telemetry cadence, stays unchanged after debug captures.
            if(audit && tlas && auditFrameKey.frame){
                try{
                    const auto frames=h.frameSlotCount();
                    if(entry.slots.size()==frames)entry.slots.resize(2*frames);
                    auto& captureSlot=entry.slots.at(frames+h.frameSlot());
                    if(!captureSlot){
                        auto next=std::make_shared<Slot>();
                        next->wide=true;
                        next->init(h,*entry.pipeline);
                        captureSlot=std::move(next);
                    }
                    captureSlot->begin(light,tlas,camera,hits);
                    return captureSlot;
                }catch(...){
                    // Fall through to the ordinary descriptor. bindQuery refuses
                    // attribution without disabling the lighting pipeline.
                }
            }
            auto& slot=entry.slots.at(h.frameSlot());
            if(!slot){
                auto next=std::make_shared<Slot>();next->init(h,*entry.pipeline);
                slot=std::move(next);
            }
            slot->begin(light,tlas,camera,hits);
            return slot;
        }catch(const std::exception& e){
            entry.failed=true;trace(e.what());return {};
        }
    }
};
DirectionalPass::DirectionalPass()=default;
DirectionalPass::~DirectionalPass()=default;
bool DirectionalPass::drawSurface(Host& h,VkDescriptorSetLayout texture,VkRenderPass pass,
        VkSampleCountFlagBits samples,const VkDescriptorSet* sets,const surface::Block& block,
        unsigned cull,bool opaque,bool fringe,std::uint32_t count,std::uint32_t first)noexcept{
    try{
        if(!impl)impl=std::make_unique<Impl>();
        const auto finish=fringe?3u:opaque?1u:2u;
        auto& entry=impl->surfaces[{pass,samples,finish}];
        if(entry.failed || cull>=3)return false;
        if(!entry.pipeline){
            try{
                auto next=std::make_unique<Variant>();
                next->init(h,texture,pass,samples,false,false,false,false,finish);
                entry.pipeline=std::move(next);
            }catch(const std::exception& e){
                trace("skinPBR pipeline fallback");trace(e.what());entry.failed=true;return false;
            }
        }
        auto& v=*entry.pipeline;
        auto cmd=h.commandBuffer();
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,v.pipeline[cull]);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,v.layout,0,4,sets,0,nullptr);
        vkCmdPushConstants(cmd,v.layout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof block,&block);
        vkCmdDrawIndexed(cmd,count,1,first,0,0);
        const auto kind=block.flags&3u;
        auto& total=impl->batches[kind];
        const bool knit=((block.params[1]>>8u)&255u)!=0u;
        const unsigned combination=((block.flags>>2)&3u)+(finish-1u)*4u+(knit?12u:0u);
        const unsigned bit=1u<<combination;
        ++total;
        if(!(impl->seen[kind]&bit) || total%1200==0){
            impl->seen[kind]|=bit;
            char line[180]{};
            std::snprintf(line,sizeof line,"skinPBR kind=%u zones=%u detail=%u knit=%u pass=%u edge=%.0f batches=%llu triangles=%u",
                kind,(block.flags>>2)&1u,(block.flags>>3)&1u,unsigned(knit),finish,block.reserved,
                static_cast<unsigned long long>(total),count/3);
            trace(line);
        }
        return true;
    }catch(...){return false;}
}
bool DirectionalPass::draw(Host& h,DirectionalFrame& frame,VkDescriptorSetLayout texture,VkRenderPass pass,
                           VkSampleCountFlagBits samples,unsigned cull,std::uint32_t count,std::uint32_t first,const portable::RenderCamera* camera)noexcept{
    try{
        if(!impl)impl=std::make_unique<Impl>();
        const auto& light=frame.light;
        const bool points=local::get(h)==&frame;
        auto tlas=light.mode==Light::Mode::query?CurrentRayScene(h):VK_NULL_HANDLE;
        auto& report=camera&&!points?frame.bounce:frame.report;
        RaySurfaces hits{};
        if(!report){
            if(camera && !points && tlas){
                hits=h.rayFrame()->surfaces();
                if(!hits.world.buffer)tlas=VK_NULL_HANDLE;
            }
            const bool audit=light.audit && h.directionalCounters();
            auto slot=impl->acquire(h,texture,pass,samples,light,tlas,audit,camera,hits,points);
            if(!slot && audit)slot=impl->acquire(h,texture,pass,samples,light,tlas,false,camera,hits,points);
            if(!slot && tlas){
                slot=impl->acquire(h,texture,pass,samples,light,VK_NULL_HANDLE,audit,camera,hits,points);
                if(!slot && audit)slot=impl->acquire(h,texture,pass,samples,light,VK_NULL_HANDLE,false,camera,hits,points);
            }
            if(!slot)return false;
            frame.writes=frame.writes || slot->pipeline->audit;
            report=std::move(slot);
        }
        auto& slot=static_cast<Slot&>(*report);
        auto& v=*slot.pipeline;
        if(v.renderPass!=pass || (v.query && slot.bound!=tlas))return false;
        const auto cmd=h.commandBuffer();
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,v.pipeline[cull]);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,v.layout,2,1,&slot.set,0,nullptr);
        auto& context=receivers::current;
        if(context.host==&h && !v.query && !v.bounce && light.dynamicTriangles)
            (points?context.points:context.sun).publish=&Slot::publish;
        // Byte 84 is sky/fringe in the regular material. Both are forbidden
        // for this pass, hence the exact prior value here is zero.
        constexpr auto both=VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT;
        const bool moving=context.host==&h && context.mask!=0;
        if(moving){
            if(context.kind==1.f)++slot.skinDraws;
            else ++slot.objectDraws;
            vkCmdPushConstants(cmd,v.layout,both,84,4,&context.kind);
        }
        vkCmdDrawIndexed(cmd,count,1,first,0,0);
        if(moving){const float original=0;vkCmdPushConstants(cmd,v.layout,both,84,4,&original);}
        ++slot.draws;slot.triangles+=count/3;
        return true;
    }catch(...){return false;}
}
}
