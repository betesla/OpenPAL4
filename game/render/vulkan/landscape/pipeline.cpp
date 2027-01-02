#include "pipeline.h"
#include "package.h"
#include "upload.h"
#include "../vulkan_render_device.h"
#include "core/effects/render_device.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pal4::vulkan::landscape {
namespace {
constexpr std::uint32_t kVertexCode[]{
#include "landscape_vert.inc"
};
constexpr std::uint32_t kFragmentCode[]{
#include "landscape_frag.inc"
};
constexpr std::uint32_t kCompositeCode[]{
#include "landscape_composite.inc"
};
constexpr std::uint32_t kProbeCode[]{
#include "landscape_probes.inc"
};
using DetailMaps=std::optional<std::array<std::uint32_t,2>>;
constexpr VkShaderStageFlags kStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
using Formats = std::array<VkFormat, 2>;
using Variants = std::array<VkPipeline, 5>;
using TexturePair = std::pair<std::uint32_t, std::uint32_t>;

struct Push {
    std::array<float, 16> vp;
    std::array<float, 4> eyeTime, material, flags, options;
};
static_assert(sizeof(Push) == 128 && offsetof(Push, eyeTime) == 64 &&
              offsetof(Push, material) == 80 && offsetof(Push, flags) == 96);

// flags.y is the shader mode, not a descriptor index. Opaque and water
// geometry use the same camera transform with different sampled attachments.
float GeometryMode(Pass pass) {
    switch (pass) {
    case Pass::color:
    case Pass::flow: return 0.f;
    case Pass::reflection: return 1.f;
    case Pass::sunlight: return 2.f;
    case Pass::resolve: return 3.f;
    // Modes 4 and 5 are the main and reflected sky triangles.
    case Pass::cameraDepth: return 6.f;
    // Mode 7 copies opaque radiance into the transparent target.
    case Pass::probes: return 8.f;
    case Pass::canopy: return 9.f;
    default: throw std::invalid_argument("invalid landscape pass");
    }
}

bool Srgb(VkFormat format) {
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB ||
           format == VK_FORMAT_A8B8G8R8_SRGB_PACK32 || format == VK_FORMAT_R8G8B8_SRGB ||
           format == VK_FORMAT_B8G8R8_SRGB;
}

void Check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string("landscape ") + operation + ": VkResult " + std::to_string(result));
}

VkShaderModule Shader(VkDevice device, std::span<const std::uint32_t> code) {
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = code.size_bytes();
    info.pCode = code.data();
    VkShaderModule module{};
    Check(vkCreateShaderModule(device, &info, nullptr, &module), "create shader");
    return module;
}
} // namespace

struct Pipeline::Impl {
    Host& host;
    const Upload& upload;
    std::span<const Draw> draws;
    VkDevice device;
    VkShaderModule vert{}, frag{}, composite{}, probeShader{};
    VkDescriptorSet microSurface{}, probeSet{};
    DetailMaps detail;
    VkDescriptorSetLayout textures{};
    VkDescriptorPool pool{};
    VkPipelineLayout layout{};
    std::vector<VkDescriptorSet> drawSets;
    std::array<VkDescriptorSet,unsigned(Pass::count)> sceneSets{};
    // Like AtomicRaster, one subpass, one sample and a color/depth attachment.
    // Keep compatible pipelines alive across offscreen draws and swapchain changes.
    std::map<Formats, Variants> pipelines;

    Impl(Host& h, const Upload& u, std::span<const Draw> d)
        : host(h), upload(u), draws(d), device(h.device()) {}

    ~Impl() {
        for (const auto& entry : pipelines)
            for (auto pipeline : entry.second)
                if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
        if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
        if (pool) vkDestroyDescriptorPool(device, pool, nullptr);
        if (textures) vkDestroyDescriptorSetLayout(device, textures, nullptr);
        if (probeShader) vkDestroyShaderModule(device, probeShader, nullptr);
        if (composite) vkDestroyShaderModule(device, composite, nullptr);
        if (frag) vkDestroyShaderModule(device, frag, nullptr);
        if (vert) vkDestroyShaderModule(device, vert, nullptr);
    }

    void Initialize(EnvironmentViews views) {
        if (draws.empty()) throw std::invalid_argument("empty landscape draw list");
        vert = Shader(device, kVertexCode);
        frag = Shader(device, kFragmentCode);
        composite = Shader(device, kCompositeCode);
        probeShader = Shader(device, kProbeCode);
        const VkDescriptorSetLayoutBinding bindings[]{
            {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}
        };
        VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        setInfo.bindingCount = 2;
        setInfo.pBindings = bindings;
        VkDescriptorSetLayout setLayout{};
        Check(vkCreateDescriptorSetLayout(device, &setInfo, nullptr, &setLayout), "create set layout");
        textures = setLayout;
        const VkPushConstantRange range{kStages, 0, sizeof(Push)};
        VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        const VkDescriptorSetLayout layouts[]{textures,textures,textures,textures};
        info.setLayoutCount = 4;
        info.pSetLayouts = layouts;
        info.pushConstantRangeCount = 1;
        info.pPushConstantRanges = &range;
        VkPipelineLayout pipelineLayout{};
        Check(vkCreatePipelineLayout(device, &info, nullptr, &pipelineLayout), "create pipeline layout");
        layout = pipelineLayout;
        CreateDescriptors(views);
    }

    void CreateDescriptors(EnvironmentViews views) {
        const auto [sunlight, canopy, probes, reflection] = views;
        // A package can contain many batches sharing the same texture pair.
        // Reserve exactly one immutable descriptor set per distinct pair.
        std::map<TexturePair, VkDescriptorSet> pairs;
        for (const Draw& draw : draws) pairs.try_emplace({draw.albedo, draw.normal});
        if (pairs.size() > UINT32_MAX / 2) throw std::length_error("too many landscape materials");
        const auto count = static_cast<std::uint32_t>(pairs.size()+sceneSets.size()+2);
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * count};
        VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        info.maxSets = count;
        info.poolSizeCount = 1;
        info.pPoolSizes = &size;
        VkDescriptorPool descriptorPool{};
        Check(vkCreateDescriptorPool(device, &info, nullptr, &descriptorPool), "create descriptor pool");
        pool = descriptorPool;

        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool = pool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &textures;
        const auto allocate=[&](VkDescriptorSet& set, VkImageView a,VkImageView b) {
            Check(vkAllocateDescriptorSets(device, &alloc, &set), "allocate material descriptors");
            const VkDescriptorImageInfo images[]{
                {upload.sampler(), a, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                {upload.sampler(), b, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}
            };
            VkWriteDescriptorSet writes[2]{};
            for (std::uint32_t binding = 0; binding < 2; ++binding) {
                auto& write = writes[binding];
                write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                write.dstSet = set;
                write.dstBinding = binding;
                write.descriptorCount = 1;
                write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                write.pImageInfo = &images[binding];
            }
            vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
        };
        for(auto& [pair,set]:pairs) allocate(set,upload.texture(pair.first),upload.texture(pair.second));
        // Never bind the current color attachment as a sampled image.
        const auto fallback=upload.texture(0);
        allocate(microSurface,detail?upload.texture((*detail)[0]):fallback,
                              detail?upload.texture((*detail)[1]):fallback);
        allocate(probeSet,probes,fallback);
        allocate(sceneSets[unsigned(Pass::probes)],sunlight,canopy);
        allocate(sceneSets[unsigned(Pass::canopy)],fallback,fallback);
        allocate(sceneSets[unsigned(Pass::color)],sunlight,fallback);
        allocate(sceneSets[unsigned(Pass::reflection)],sunlight,fallback);
        allocate(sceneSets[unsigned(Pass::sunlight)],fallback,fallback);
        allocate(sceneSets[unsigned(Pass::resolve)],fallback,fallback);
        allocate(sceneSets[unsigned(Pass::flow)],fallback,reflection);
        allocate(sceneSets[unsigned(Pass::cameraDepth)],fallback,fallback);
        drawSets.reserve(draws.size());
        for (const Draw& draw : draws) drawSets.push_back(pairs.at({draw.albedo, draw.normal}));
    }

    const Variants& ForPass(VkRenderPass pass, const Formats& formats) {
        auto [it, inserted] = pipelines.try_emplace(formats);
        if (!inserted) return it->second;

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[0].module = vert;
        stages[1].module = frag;
        stages[0].pName = stages[1].pName = "main";

        const VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription attrs[]{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
            {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
            {3, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, tint)},
            {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, light)}
        };
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        input.vertexBindingDescriptionCount = 1;
        input.pVertexBindingDescriptions = &binding;
        input.vertexAttributeDescriptionCount = 5;
        input.pVertexAttributeDescriptions = attrs;
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = viewport.scissorCount = 1;
        const VkDynamicState values[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamic.dynamicStateCount = 2;
        dynamic.pDynamicStates = values;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.f;
        VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = VK_TRUE;
        depth.depthWriteEnable = VK_TRUE;
        depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        VkPipelineColorBlendAttachmentState color{};
        color.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                               VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        color.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        color.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        color.dstColorBlendFactor = color.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        color.colorBlendOp = color.alphaBlendOp = VK_BLEND_OP_ADD;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount = 1;
        blend.pAttachments = &color;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &samples;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &blend;
        info.pDynamicState = &dynamic;
        info.layout = layout;
        info.renderPass = pass;
        auto& result = it->second;
        // [PAL4_OHOS 启用] 复用宿主持久化 VkPipelineCache（其他平台为 VK_NULL_HANDLE），
        // 让首次进入户外/新场景时的景观管线编译结果跨启动复用。
        const VkPipelineCache pipelineCache = host.pipelineCache();
        try {
            Check(vkCreateGraphicsPipelines(device, pipelineCache, 1, &info, nullptr, &result[0]),
                  "create opaque pipeline");
            depth.depthWriteEnable = VK_FALSE;
            color.blendEnable = VK_TRUE;
            Check(vkCreateGraphicsPipelines(device, pipelineCache, 1, &info, nullptr, &result[1]),
                  "create alpha pipeline");
            color.blendEnable = VK_FALSE;
            depth.depthTestEnable = VK_FALSE;
            Check(vkCreateGraphicsPipelines(device, pipelineCache, 1, &info, nullptr, &result[2]),
                  "create fullscreen pipeline");
            // The probe update is a fullscreen atlas pass without depth, not a world draw.
            stages[1].module=probeShader;
            Check(vkCreateGraphicsPipelines(device,pipelineCache,1,&info,nullptr,&result[4]),
                  "create reflected daylight pipeline");
            stages[1].module=composite;
            depth.depthTestEnable=VK_TRUE;
            depth.depthWriteEnable=VK_TRUE;
            Check(vkCreateGraphicsPipelines(device,pipelineCache,1,&info,nullptr,&result[3]),
                  "create HDR composite pipeline");
        } catch (...) {
            for (auto pipeline : result)
                if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
            pipelines.erase(it);
            throw;
        }
        return result;
    }

    void Record(portable::RenderDevice& renderDevice, float seconds, Pass phase, Lighting light, bool clearGrade) {
        const auto pass = ActiveRenderPass(renderDevice);
        const auto formats = ActiveAttachmentFormats(renderDevice);
        const auto area = ActiveViewport(renderDevice);
        const auto camera = renderDevice.observedCamera();
        if (!camera) throw std::logic_error("landscape requires an active camera");
        Push push{CurrentViewProjection(renderDevice),
                  {camera->eye[0], camera->eye[1], camera->eye[2], seconds},
                  {}, {Srgb(formats[0]) ? 1.f : 0.f, GeometryMode(phase),
                       1.f/area.extent.width,1.f/area.extent.height},
                  {detail?1.f:0.f,light.sunXY[0],light.sunXY[1],light.liveBounce?1.f:0.f}};
        const auto& variants = ForPass(pass, formats);
        const auto cmd = host.commandBuffer();
        const VkViewport viewport{static_cast<float>(area.offset.x), static_cast<float>(area.offset.y),
                                  static_cast<float>(area.extent.width), static_cast<float>(area.extent.height),
                                  0.f, 1.f};
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &area);
        const VkDeviceSize offset = 0;
        const VkBuffer buffer = upload.vertices();
        vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &offset);
        vkCmdBindIndexBuffer(cmd, upload.indices(), 0, VK_INDEX_TYPE_UINT32);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,1,1,
                                &sceneSets[unsigned(phase)],0,nullptr);
        // Water needs sunlight rather than the opaque mineral maps. Reuse
        // the two already-completed depth views from the opaque pass.
        const auto& surface = phase==Pass::flow ? sceneSets[unsigned(Pass::color)] : microSurface;
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,2,1,&surface,0,nullptr);
        const auto& field = (phase==Pass::probes || phase==Pass::sunlight || phase==Pass::canopy) ? microSurface : probeSet;
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,3,1,&field,0,nullptr);
        if (phase==Pass::probes) {
            vkCmdPushConstants(cmd,layout,kStages,0,sizeof(push),&push);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,variants[4]);
            vkCmdDraw(cmd,3,1,0,0);
            return;
        }
        // All variants use the same layout, so the frame-level push data
        // and unchanged descriptor sets survive an opaque/alpha switch.
        if (phase==Pass::resolve || phase==Pass::color || phase==Pass::reflection || phase==Pass::flow) {
            // Shared full-screen triangle: sky before geometry, grade only once at resolve.
            Push screen=push;
            if (phase==Pass::flow) screen.flags[1]=7.f; // linear opaque copy
            else if(phase!=Pass::resolve)screen.flags[1]=phase==Pass::color ? 4.f : 5.f;
            screen.material[0]=clearGrade?1.f:0.f;
            vkCmdPushConstants(cmd, layout, kStages, 0, sizeof(screen), &screen);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,variants[phase==Pass::resolve?3:2]);
            const VkDescriptorSet source=phase==Pass::resolve?sceneSets[unsigned(Pass::color)]:drawSets.front();
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&source,0,nullptr);
            vkCmdDraw(cmd,3,1,0,0);
            if(phase==Pass::resolve)return;
        }
        vkCmdPushConstants(cmd, layout, kStages, 0, sizeof(push), &push);
        VkPipeline bound{};
        VkDescriptorSet material{};
        for (std::size_t i = 0; i < draws.size(); ++i) {
            const Draw& draw = draws[i];
            if (((phase==Pass::color || phase==Pass::cameraDepth) && draw.kind>=6) ||
                (phase==Pass::flow && draw.kind<6) ||
                (phase==Pass::reflection && draw.kind==6) ||
                ((phase==Pass::sunlight || phase==Pass::canopy) && draw.kind>=6)) continue;
            const auto pipeline = variants[draw.kind >= 6];
            if (bound != pipeline) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
                bound = pipeline;
            }
            if (material != drawSets[i]) {
                material = drawSets[i];
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &material, 0, nullptr);
            }
            push.material = {static_cast<float>(draw.kind), draw.roughness, draw.gain, draw.variation};
            vkCmdPushConstants(cmd, layout, kStages, offsetof(Push, material), sizeof(push.material),
                               push.material.data());
            vkCmdDrawIndexed(cmd, draw.count, 1, draw.first, 0, 0);
        }
    }
};

Pipeline::Pipeline(Host& host, const Upload& upload, std::span<const Draw> draws,
                   EnvironmentViews views, DetailMaps detail)
    : impl_(std::make_unique<Impl>(host, upload, draws)) {
    impl_->detail=detail;
    impl_->Initialize(views);
}
Pipeline::~Pipeline() = default;
void Pipeline::BindSceneColor(VkImageView depth, VkImageView bed, VkImageView scene) {
    const auto bind=[&](Pass pass,VkImageView view,unsigned binding=0){
        const VkDescriptorImageInfo image{impl_->upload.sampler(),view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet=impl_->sceneSets[unsigned(pass)];
        write.dstBinding=binding;
        write.descriptorCount=1;
        write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo=&image;
        vkUpdateDescriptorSets(impl_->device,1,&write,0,nullptr);
    };
    bind(Pass::color,depth,1);
    bind(Pass::flow,bed);
    bind(Pass::resolve,scene);
    bind(Pass::resolve,depth,1);
}
void Pipeline::Record(portable::RenderDevice& device, float seconds, Pass phase, Lighting light, bool clearGrade) {
    impl_->Record(device, seconds, phase, light, clearGrade);
}
} // namespace pal4::vulkan::landscape
