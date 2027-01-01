#include "post_gpu.h"
#include "post_graph.h"
#include "../vulkan_host.h"
#include <algorithm>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <utility>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace pal4::vulkan {
namespace {
void check(VkResult result,const char* step){
    if(result!=VK_SUCCESS)throw std::runtime_error(std::string("render.post.")+step+": "+std::to_string(result));
}
void message(const char* text)noexcept{
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO,"PAL4Mods","render.post %s",text);
#else
    std::fprintf(stderr,"render.post %s\n",text);
#endif
}
struct Module {
    VkDevice device;
    VkShaderModule shader{};
    Module(VkDevice d,const std::vector<std::uint32_t>& words):device(d){
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize=words.size()*4;info.pCode=words.data();
        check(vkCreateShaderModule(device,&info,nullptr,&shader),"module");
    }
    ~Module(){vkDestroyShaderModule(device,shader,nullptr);}
};
void transition(VkCommandBuffer cmd,VkImage image,VkImageLayout from,VkImageLayout to,
                VkAccessFlags before,VkAccessFlags after,VkPipelineStageFlags stage)noexcept{
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    b.srcAccessMask=before;b.dstAccessMask=after;b.oldLayout=from;b.newLayout=to;
    b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,stage,0,0,nullptr,0,nullptr,1,&b);
}
}

struct PostDevice::State {
    struct Image {
        VkDeviceMemory memory{};
        VkImage image{};
        VkImageView view{};
        VkFormat format{};
    };
    struct Draw {
        VkPipeline pipeline{};
        VkRenderPass pass{};
        VkFramebuffer frame{};
        VkDescriptorSet descriptor{};
        std::size_t output{};
        std::array<float,8> push{};
    };
    VkDevice device{};
    VkExtent2D size{};
    VkSampler sampler{};
    VkDescriptorSetLayout bindings{};
    VkDescriptorPool pool{};
    VkPipelineLayout layout{};
    std::vector<Image> images;
    std::vector<Draw> draws;
    std::map<VkImageView,VkFramebuffer> targets;
    VkDeviceSize bytes{};
    ~State(){
        for(const auto& [_,frame]:targets)if(frame)vkDestroyFramebuffer(device,frame,nullptr);
        for(const auto& d:draws){
            if(d.pipeline)vkDestroyPipeline(device,d.pipeline,nullptr);
            if(d.frame)vkDestroyFramebuffer(device,d.frame,nullptr);
            if(d.pass)vkDestroyRenderPass(device,d.pass,nullptr);
        }
        if(layout)vkDestroyPipelineLayout(device,layout,nullptr);
        if(pool)vkDestroyDescriptorPool(device,pool,nullptr);
        if(bindings)vkDestroyDescriptorSetLayout(device,bindings,nullptr);
        if(sampler)vkDestroySampler(device,sampler,nullptr);
        for(const auto& slot:images){
            if(slot.view)vkDestroyImageView(device,slot.view,nullptr);
            if(slot.image)vkDestroyImage(device,slot.image,nullptr);
            if(slot.memory)vkFreeMemory(device,slot.memory,nullptr);
        }
    }
    void allocate(VkPhysicalDevice gpu,Image& out,VkFormat format,bool input){
        VkFormatProperties props{};vkGetPhysicalDeviceFormatProperties(gpu,format,&props);
        const VkFormatFeatureFlags need=VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
            (input?VK_FORMAT_FEATURE_BLIT_DST_BIT:VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT);
        if((props.optimalTilingFeatures&need)!=need)throw std::runtime_error("unsupported post image format");
        out.format=format;
        VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        image.imageType=VK_IMAGE_TYPE_2D;image.format=format;image.extent={size.width,size.height,1};
        image.mipLevels=1;image.arrayLayers=1;image.samples=VK_SAMPLE_COUNT_1_BIT;
        image.usage=VK_IMAGE_USAGE_SAMPLED_BIT | (input?VK_IMAGE_USAGE_TRANSFER_DST_BIT:VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        check(vkCreateImage(device,&image,nullptr,&out.image),"image");
        VkMemoryRequirements req{};vkGetImageMemoryRequirements(device,out.image,&req);
        constexpr VkDeviceSize budget=256ull<<20;
        if(req.size>budget-bytes)throw std::runtime_error("post image budget exceeded");
        VkPhysicalDeviceMemoryProperties memory{};vkGetPhysicalDeviceMemoryProperties(gpu,&memory);
        unsigned index=0;
        while(index<memory.memoryTypeCount && (!(req.memoryTypeBits&(1u<<index)) ||
            !(memory.memoryTypes[index].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)))++index;
        if(index==memory.memoryTypeCount)throw std::runtime_error("post image memory unavailable");
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.allocationSize=req.size;allocation.memoryTypeIndex=index;
        check(vkAllocateMemory(device,&allocation,nullptr,&out.memory),"allocate");
        bytes+=req.size;
        check(vkBindImageMemory(device,out.image,out.memory,0),"bind");
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image=out.image;view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=format;
        view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        check(vkCreateImageView(device,&view,nullptr,&out.view),"view");
    }
    VkFramebuffer framebuffer(VkRenderPass pass,VkImageView view)const{
        VkFramebufferCreateInfo create{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        create.renderPass=pass;create.attachmentCount=1;create.pAttachments=&view;
        create.layers=1;create.width=size.width;create.height=size.height;
        VkFramebuffer result{};
        check(vkCreateFramebuffer(device,&create,nullptr,&result),"framebuffer");
        return result;
    }
    VkFramebuffer target(VkImageView view){
        auto& frame=targets[view];
        if(!frame)frame=framebuffer(draws.back().pass,view);
        return frame;
    }
    void pipeline(Draw& d,VkFormat format,VkShaderModule vertex,VkShaderModule fragment){
        VkAttachmentDescription color{};
        color.format=format;color.samples=VK_SAMPLE_COUNT_1_BIT;
        color.loadOp=color.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;color.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.finalLayout=d.output?VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:kMainImageLayout;
        VkAttachmentReference attachment{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount=1;sub.pColorAttachments=&attachment;
        VkRenderPassCreateInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        pass.attachmentCount=1;pass.pAttachments=&color;pass.subpassCount=1;pass.pSubpasses=&sub;
        check(vkCreateRenderPass(device,&pass,nullptr,&d.pass),"pass");
        if(d.output)d.frame=framebuffer(d.pass,images.at(d.output).view);
        VkPipelineShaderStageCreateInfo stages[2]{};
        for(auto& s:stages){s.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;s.pName="main";}
        stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vertex;
        stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=fragment;
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport viewport{0.f,0.f,float(size.width),float(size.height),0.f,1.f};
        VkRect2D scissor{{0,0},size};
        VkPipelineViewportStateCreateInfo view{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        view.viewportCount=view.scissorCount=1;view.pViewports=&viewport;view.pScissors=&scissor;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.lineWidth=1.f;raster.polygonMode=VK_POLYGON_MODE_FILL;
        VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        samples.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState blend{};blend.colorWriteMask=0xf;
        VkPipelineColorBlendStateCreateInfo colors{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        colors.attachmentCount=1;colors.pAttachments=&blend;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.stageCount=2;info.pStages=stages;info.pVertexInputState=&input;info.pInputAssemblyState=&assembly;
        info.pViewportState=&view;info.pRasterizationState=&raster;info.pMultisampleState=&samples;
        info.pColorBlendState=&colors;info.layout=layout;info.renderPass=d.pass;
        check(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&info,nullptr,&d.pipeline),"pipeline");
    }
    void prepare(Host& host,const vkmods::PostGraph& graph){
        device=host.device();size=host.extent();
        if(graph.passes.empty() || graph.passes.size()>16 || graph.formats.empty() || graph.formats.size()>9 ||
           !size.width || !size.height)throw std::runtime_error("invalid post graph extent");
        VkFormatProperties props{};vkGetPhysicalDeviceFormatProperties(host.physicalDevice(),host.format(),&props);
        if(!(props.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_SRC_BIT))throw std::runtime_error("post blit unavailable");
        images.resize(graph.formats.size());
        for(std::size_t i=0;i<images.size();++i)
            allocate(host.physicalDevice(),images[i],graph.formats[i]=="rgba16f"?VK_FORMAT_R16G16B16A16_SFLOAT:VK_FORMAT_R8G8B8A8_UNORM,i==0);
        VkSamplerCreateInfo sample{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sample.addressModeU=sample.addressModeV=sample.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sample.magFilter=sample.minFilter=VK_FILTER_NEAREST;
        check(vkCreateSampler(device,&sample,nullptr,&sampler),"sampler");
        VkDescriptorSetLayoutBinding slots[4]{};
        for(unsigned i=0;i<4;++i)slots[i]={i,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
        VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        set.bindingCount=4;set.pBindings=slots;
        check(vkCreateDescriptorSetLayout(device,&set,nullptr,&bindings),"bindings");
        const auto count=static_cast<std::uint32_t>(graph.passes.size());
        VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,count*4};
        VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        poolInfo.maxSets=count;poolInfo.poolSizeCount=1;poolInfo.pPoolSizes=&poolSize;
        check(vkCreateDescriptorPool(device,&poolInfo,nullptr,&pool),"pool");
        VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT,0,32};
        VkPipelineLayoutCreateInfo pip{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pip.setLayoutCount=1;pip.pSetLayouts=&bindings;pip.pushConstantRangeCount=1;pip.pPushConstantRanges=&range;
        check(vkCreatePipelineLayout(device,&pip,nullptr,&layout),"pipeline layout");
        Module vertex(device,graph.vertex);
        draws.resize(count);
        for(unsigned i=0;i<count;++i){
            const auto& pass=graph.passes[i];auto& d=draws[i];
            d.output=pass.output;
            if((!d.output)!=(i+1==count) || pass.inputs.empty() || pass.inputs.size()>4)
                throw std::runtime_error("invalid post bindings");
            const auto w=float(size.width),h=float(size.height);
            d.push={1.f/w,1.f/h,w,h};
            std::copy(pass.parameters.begin(),pass.parameters.end(),d.push.begin()+4);
            Module fragment(device,pass.fragment);
            pipeline(d,d.output?images.at(d.output).format:host.format(),vertex.shader,fragment.shader);
            VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            alloc.descriptorPool=pool;alloc.descriptorSetCount=1;alloc.pSetLayouts=&bindings;
            check(vkAllocateDescriptorSets(device,&alloc,&d.descriptor),"descriptor");
            VkDescriptorImageInfo views[4]{};
            VkWriteDescriptorSet writes[4]{};
            for(unsigned j=0;j<4;++j){
                auto slot=pass.inputs[j<pass.inputs.size()?j:0];
                if(slot && slot==d.output)throw std::runtime_error("post input aliases output");
                views[j]={sampler,images.at(slot).view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                auto& update=writes[j];
                update.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;update.dstSet=d.descriptor;
                update.dstBinding=j;update.descriptorCount=1;update.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                update.pImageInfo=&views[j];
            }
            vkUpdateDescriptorSets(device,4,writes,0,nullptr);
        }
        (void)target(host.currentImageView());
    }
    void encode(VkCommandBuffer cmd,VkImage surface,VkFramebuffer targetFrame)const noexcept{
        // A single graphics queue owns these immutable descriptors and image
        // slots. Explicit WAR barriers protect slot reuse across frames too.
        transition(cmd,surface,kMainImageLayout,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
        transition(cmd,images[0].image,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageBlit blit{};
        blit.srcSubresource=blit.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        blit.srcOffsets[1]=blit.dstOffsets[1]={int(size.width),int(size.height),1};
        vkCmdBlitImage(cmd,surface,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,images[0].image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&blit,VK_FILTER_NEAREST);
        transition(cmd,images[0].image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        for(const auto& draw:draws){
            const auto image=draw.output?images[draw.output].image:surface;
            transition(cmd,image,draw.output?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,draw.output?(VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT):
                VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
            VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            begin.renderPass=draw.pass;begin.framebuffer=draw.output?draw.frame:targetFrame;begin.renderArea.extent=size;
            vkCmdBeginRenderPass(cmd,&begin,VK_SUBPASS_CONTENTS_INLINE);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,draw.pipeline);
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&draw.descriptor,0,nullptr);
            vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_FRAGMENT_BIT,0,32,draw.push.data());
            vkCmdDraw(cmd,3,1,0,0);
            vkCmdEndRenderPass(cmd);
            if(draw.output)transition(cmd,image,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        }
    }
};

PostDevice::PostDevice()=default;
PostDevice::~PostDevice()=default;
void PostDevice::release()noexcept{active_.reset();revision_=0;}
void PostDevice::record(Host& host)noexcept{
    if(!host.currentImageView() || !host.currentImage() || !host.commandBuffer())return;
    auto& request=vkmods::detail::CurrentPostRequest();
    auto& status=request.status;
    if(revision_!=status.revision){
        revision_=status.revision;
        try{
            std::unique_ptr<State> next;
            if(request.graph){
                next=std::make_unique<State>();
                next->prepare(host,*request.graph);
            }
            if(active_)host.WaitFrameSubmission();
            active_.swap(next);
            status.bytes=active_?active_->bytes:0;
            status.error.clear();
        }catch(const std::exception& e){
            message(e.what());
            try{status.error=e.what();}catch(...){}
        }
    }
    if(!active_ || !request.graph)return;
    try{
        // Last fallible step before touching this frame's command buffer.
        auto frame=active_->target(host.currentImageView());
        active_->encode(host.commandBuffer(),host.currentImage(),frame);
        if(status.error.empty() && ++status.frames==1){
            char text[256];
            std::snprintf(text,sizeof(text),"recorded passes=%zu slots=%zu bytes=%llu",active_->draws.size(),
                active_->images.size()-1,static_cast<unsigned long long>(active_->bytes));
            message(text);
            for(const auto& origin:status.origins)message(origin.c_str());
        }
    }catch(const std::exception& e){
        if(status.error.empty())message(e.what());
        try{status.error=e.what();}catch(...){}
    }
}
}
