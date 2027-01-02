#include "vulkan_texture_process.h"
#include "vulkan_render_texture.h"
#include "core/effects/render_device.h"

#include <array>
#include <stdexcept>

namespace pal4::vulkan {
namespace {
constexpr std::uint32_t shaderCode[]{
#include "shadow_texture_spirv.inc"
};

void Check(VkResult result,const char* operation) {
    if(result!=VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + ": VkResult " + std::to_string(result));
}

VulkanRenderTexture& Validate(portable::RenderDevice& device,portable::RenderTexture& texture) {
    auto* value=dynamic_cast<VulkanRenderTexture*>(&texture);
    if(!value || &value->owner()!=&device)
        throw std::invalid_argument("shadow texture belongs to another device");
    const auto& options=value->options();
    if(options.width<=0 || options.height!=options.width)
        throw std::invalid_argument("shadow texture must be square");
    return *value;
}

void Barrier(VkCommandBuffer command,VkImage image,VkImageLayout oldLayout,VkImageLayout newLayout,
             VkAccessFlags sourceAccess,VkAccessFlags destinationAccess,
             VkPipelineStageFlags sourceStage,VkPipelineStageFlags destinationStage) {
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcAccessMask=sourceAccess;
    barrier.dstAccessMask=destinationAccess;
    barrier.oldLayout=oldLayout;
    barrier.newLayout=newLayout;
    barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.image=image;
    barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    vkCmdPipelineBarrier(command,sourceStage,destinationStage,0,0,nullptr,0,nullptr,1,&barrier);
}
}

struct ShadowTextureProcess::Impl {
    struct Parameters {float offset;std::uint32_t opaque;};
    struct Batch {
        VkCommandBuffer command{};
        VkFence fence{};
        std::array<VkDescriptorSet,2> descriptors{};
    };
    Host& host;
    VkSampler sampler{};
    VkDescriptorSetLayout descriptorLayout{};
    VkDescriptorPool descriptorPool{};
    VkPipelineLayout pipelineLayout{};
    VkPipeline pipeline{};
    VkCommandPool commandPool{};
    static constexpr unsigned batchCount=8;
    std::array<Batch,batchCount> batches{};
    unsigned nextBatch{};

    explicit Impl(Host& owner):host(owner) {}
    ~Impl() {
        for(const auto& batch:batches)
            if(batch.fence)vkDestroyFence(host.device(),batch.fence,nullptr);
        if(commandPool)vkDestroyCommandPool(host.device(),commandPool,nullptr);
        if(pipeline)vkDestroyPipeline(host.device(),pipeline,nullptr);
        if(pipelineLayout)vkDestroyPipelineLayout(host.device(),pipelineLayout,nullptr);
        if(descriptorPool)vkDestroyDescriptorPool(host.device(),descriptorPool,nullptr);
        if(descriptorLayout)vkDestroyDescriptorSetLayout(host.device(),descriptorLayout,nullptr);
        if(sampler)vkDestroySampler(host.device(),sampler,nullptr);
    }

    void Initialize() {
        VkSamplerCreateInfo sample{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sample.magFilter=sample.minFilter=VK_FILTER_NEAREST;
        sample.addressModeU=sample.addressModeV=sample.addressModeW=VK_SAMPLER_ADDRESS_MODE_REPEAT;
        Check(vkCreateSampler(host.device(),&sample,nullptr,&sampler),"create shadow compute sampler");
        const VkDescriptorSetLayoutBinding bindings[]{
            {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
            {1,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
        VkDescriptorSetLayoutCreateInfo descriptors{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        descriptors.bindingCount=2;
        descriptors.pBindings=bindings;
        Check(vkCreateDescriptorSetLayout(host.device(),&descriptors,nullptr,&descriptorLayout),
              "create shadow compute descriptor layout");
        constexpr auto descriptorCount=batchCount*2u;
        const VkDescriptorPoolSize sizes[]{
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,descriptorCount},
            {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,descriptorCount}};
        VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pool.maxSets=descriptorCount;
        pool.poolSizeCount=2;
        pool.pPoolSizes=sizes;
        Check(vkCreateDescriptorPool(host.device(),&pool,nullptr,&descriptorPool),"create shadow compute descriptor pool");
        std::array<VkDescriptorSetLayout,descriptorCount> layouts;
        layouts.fill(descriptorLayout);
        std::array<VkDescriptorSet,descriptorCount> sets{};
        VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocate.descriptorPool=descriptorPool;
        allocate.descriptorSetCount=descriptorCount;
        allocate.pSetLayouts=layouts.data();
        Check(vkAllocateDescriptorSets(host.device(),&allocate,sets.data()),"allocate shadow compute descriptors");
        VkCommandPoolCreateInfo commands{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        commands.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        commands.queueFamilyIndex=host.queueFamily();
        Check(vkCreateCommandPool(host.device(),&commands,nullptr,&commandPool),"create shadow compute command pool");
        VkCommandBufferAllocateInfo buffers{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        buffers.commandPool=commandPool;
        buffers.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        buffers.commandBufferCount=batchCount;
        std::array<VkCommandBuffer,batchCount> handles{};
        Check(vkAllocateCommandBuffers(host.device(),&buffers,handles.data()),"allocate shadow compute command buffers");
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence.flags=VK_FENCE_CREATE_SIGNALED_BIT;
        for(unsigned i=0;i<batchCount;++i){
            auto& batch=batches[i];
            batch.command=handles[i];
            batch.descriptors={sets[i*2u],sets[i*2u+1u]};
            Check(vkCreateFence(host.device(),&fence,nullptr,&batch.fence),"create shadow compute fence");
        }
        const VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Parameters)};
        VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout.setLayoutCount=1;
        layout.pSetLayouts=&descriptorLayout;
        layout.pushConstantRangeCount=1;
        layout.pPushConstantRanges=&push;
        Check(vkCreatePipelineLayout(host.device(),&layout,nullptr,&pipelineLayout),"create shadow compute pipeline layout");
        VkShaderModuleCreateInfo code{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        code.codeSize=sizeof(shaderCode);
        code.pCode=shaderCode;
        VkShaderModule shader{};
        Check(vkCreateShaderModule(host.device(),&code,nullptr,&shader),"create shadow compute shader");
        VkComputePipelineCreateInfo create{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        create.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        create.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
        create.stage.module=shader;
        create.stage.pName="main";
        create.layout=pipelineLayout;
        // [PAL4_OHOS 启用] 复用宿主的持久化管线缓存，避免冷启动时重编 compute 管线。
        const auto result=vkCreateComputePipelines(host.device(),host.pipelineCache(),1,&create,nullptr,&pipeline);
        vkDestroyShaderModule(host.device(),shader,nullptr);
        Check(result,"create shadow compute pipeline");
    }

    Batch& Begin() {
        auto& batch=batches[nextBatch];
        host.FlushDependencyForReuse(batch.fence);
        Check(vkWaitForFences(host.device(),1,&batch.fence,VK_TRUE,UINT64_MAX),
              "wait prior shadow compute slot");
        Check(vkResetCommandBuffer(batch.command,0),"reset shadow compute command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(batch.command,&begin),"begin shadow compute command buffer");
        return batch;
    }

    void Submit(const Batch& batch) {
        Check(vkEndCommandBuffer(batch.command),"end shadow compute command buffer");
        if(host.DeferSceneDependency(batch.command,batch.fence)){
            nextBatch=(nextBatch+1u)%batchCount;
            return;
        }
        Check(vkResetFences(host.device(),1,&batch.fence),"reset shadow compute slot fence");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;
        submit.pCommandBuffers=&batch.command;
        const auto result=vkQueueSubmit(host.queue(),1,&submit,batch.fence);
        if(result!=VK_SUCCESS)failed=true;
        Check(result,"submit shadow compute batch");
        nextBatch=(nextBatch+1u)%batchCount;
    }

    void Configure(VkDescriptorSet descriptor,const VulkanRenderTexture& source,const VulkanRenderTexture& destination) {
        const VkDescriptorImageInfo images[]{
            {sampler,source.sampledView(),VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {VK_NULL_HANDLE,destination.colorView(),VK_IMAGE_LAYOUT_GENERAL}};
        VkWriteDescriptorSet writes[2]{};
        for(unsigned i=0;i<2;++i){
            auto& write=writes[i];
            write.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet=descriptor;
            write.dstBinding=i;
            write.descriptorCount=1;
            write.descriptorType=i?VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo=&images[i];
        }
        vkUpdateDescriptorSets(host.device(),2,writes,0,nullptr);
    }

    void Record(VkCommandBuffer command,VkDescriptorSet descriptor,VulkanRenderTexture& destination,float offset,bool initialized) {
        const auto image=destination.colorImage();
        // The first write starts undefined. Later writes also order earlier
        // sampling of this image before it becomes a storage attachment.
        Barrier(command,image,initialized?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_GENERAL,initialized?VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT:0,
                VK_ACCESS_SHADER_WRITE_BIT,initialized?VK_PIPELINE_STAGE_ALL_COMMANDS_BIT:VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
        vkCmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_COMPUTE,pipelineLayout,0,1,
                                &descriptor,0,nullptr);
        const Parameters parameters{offset,destination.options().format==portable::RenderTextureFormat::rgb8?1u:0u};
        vkCmdPushConstants(command,pipelineLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(parameters),&parameters);
        const auto extent=destination.extent();
        vkCmdDispatch(command,(extent.width+7u)/8u,(extent.height+7u)/8u,1);
        Barrier(command,image,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    }

    // A previously drawn shadow mask ends in shader-read layout. Make the
    // producer visible to this new compute submission as well as graphics.
    void MakeSourceVisible(VkCommandBuffer command,const VulkanRenderTexture& source) {
        Barrier(command,source.colorImage(),VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }
    bool failed{};
};

ShadowTextureProcess::ShadowTextureProcess(Host& host,portable::RenderDevice& device):host_(host),device_(device) {}
ShadowTextureProcess::~ShadowTextureProcess() = default;

bool ShadowTextureProcess::Downsample(portable::RenderTexture& destination,portable::RenderTexture& source,
                                      std::string& error) {
    try {
        if(!device_.resourceChangesAllowed())throw std::logic_error("shadow downsample requires an idle device");
        auto& to=Validate(device_,destination);
        auto& from=Validate(device_,source);
        if(&to==&from)throw std::invalid_argument("shadow textures must differ");
        if(!from.hasColorContents())throw std::logic_error("shadow downsample source is uninitialized");
        if(!impl_){auto next=std::make_unique<Impl>(host_);next->Initialize();impl_=std::move(next);}
        if(impl_->failed)throw std::logic_error("shadow compute submission is unavailable");
        auto& batch=impl_->Begin();
        impl_->Configure(batch.descriptors[0],from,to);
        impl_->MakeSourceVisible(batch.command,from);
        // The original Im2D quads are sampled at D3D9 integer pixel centers.
        // Compute samples at x + 0.5, so subtract half a destination pixel
        // from the original quad UV offset.
        impl_->Record(batch.command,batch.descriptors[0],to,0.f,to.hasColorContents());
        impl_->Submit(batch);
        to.MarkColorWritten();
        error.clear();
        return true;
    } catch(const std::exception& failure) {error=failure.what();return false;}
}

bool ShadowTextureProcess::Filter(portable::RenderTexture& first,portable::RenderTexture& auxiliary,
                                  std::uint32_t iterations,std::string& error) {
    try {
        if(!device_.resourceChangesAllowed())throw std::logic_error("shadow filter requires an idle device");
        auto& a=Validate(device_,first);
        auto& b=Validate(device_,auxiliary);
        if(&a==&b || a.options().width!=b.options().width)
            throw std::invalid_argument("shadow filter requires distinct equal-sized textures");
        if(iterations){
            if(!a.hasColorContents())throw std::logic_error("shadow filter source is uninitialized");
            if(!impl_){auto next=std::make_unique<Impl>(host_);next->Initialize();impl_=std::move(next);}
            if(impl_->failed)throw std::logic_error("shadow compute submission is unavailable");
            auto& batch=impl_->Begin();
            impl_->Configure(batch.descriptors[0],a,b);
            impl_->Configure(batch.descriptors[1],b,a);
            impl_->MakeSourceVisible(batch.command,a);
            for(std::uint32_t i=0;i<iterations;++i){
                // Original passes use +1 and 0 pixels. The sample-center
                // adjustment makes both passes bilinear and cancels drift.
                impl_->Record(batch.command,batch.descriptors[0],b,0.5f,i!=0u || b.hasColorContents());
                impl_->Record(batch.command,batch.descriptors[1],a,-0.5f,true);
            }
            impl_->Submit(batch);
            b.MarkColorWritten();
            a.MarkColorWritten();
        }
        error.clear();
        return true;
    } catch(const std::exception& failure) {error=failure.what();return false;}
}
}
