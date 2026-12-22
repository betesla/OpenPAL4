#include "vulkan_host_memory.h"
#include "vulkan_render_texture.h"
#include "core/effects/render_device.h"

#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace pal4::vulkan {
namespace {
void Check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + ": VkResult " + std::to_string(result));
}

std::uint32_t MemoryType(Host& host, std::uint32_t bits, VkMemoryPropertyFlags flags) {
    VkPhysicalDeviceMemoryProperties properties{};
    vkGetPhysicalDeviceMemoryProperties(host.physicalDevice(), &properties);
    for (std::uint32_t index = 0; index < properties.memoryTypeCount; ++index)
        if ((bits & (1u << index)) && (properties.memoryTypes[index].propertyFlags & flags) == flags)
            return index;
#ifdef __SWITCH__
    if(flags==VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
        for(std::uint32_t index=0;index<properties.memoryTypeCount;++index)
            if(bits&(1u<<index))return index;
#endif
    throw std::runtime_error("no compatible Vulkan render texture memory");
}

VkImageView MakeView(Host& host, VkImage image, VkFormat format, VkImageAspectFlags aspect,
                     VkComponentMapping components = {}) {
    VkImageViewCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    info.image = image;
    info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    info.format = format;
    info.components = components;
    info.subresourceRange = {aspect, 0, 1, 0, 1};
    VkImageView view{};
    Check(vkCreateImageView(host.device(), &info, nullptr, &view), "create render texture view");
    return view;
}

struct ImageStorage {
    Host& host;
    VkImage image{};
    VkDeviceMemory memory{};
    VkImageView view{};
    VkFormat format{};
    explicit ImageStorage(Host& owner) : host(owner) {}
    ~ImageStorage() {
        if (view) vkDestroyImageView(host.device(), view, nullptr);
        if (image) vkDestroyImage(host.device(), image, nullptr);
        if (memory) vkFreeMemory(host.device(), memory, nullptr);
    }

    void Allocate(VkExtent2D extent, VkFormat pixelFormat, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
        format = pixelFormat;
        VkImageFormatProperties capabilities{};
        Check(vkGetPhysicalDeviceImageFormatProperties(host.physicalDevice(), format, VK_IMAGE_TYPE_2D,
            VK_IMAGE_TILING_OPTIMAL, usage, 0, &capabilities), "check render texture image support");
        if (extent.width > capabilities.maxExtent.width || extent.height > capabilities.maxExtent.height)
            throw std::invalid_argument("Vulkan render texture exceeds image extent");
        VkImageCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = format;
        info.extent = {extent.width, extent.height, 1};
        info.mipLevels = 1;
        info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = usage;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        Check(vkCreateImage(host.device(), &info, nullptr, &image), "create render texture image");
        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements(host.device(), image, &requirements);
        VkMemoryAllocateInfo allocation{};
        allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocation.allocationSize = requirements.size;
        allocation.memoryTypeIndex = MemoryType(host, requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        Check(vkAllocateMemory(host.device(), &allocation, nullptr, &memory), "allocate render texture image memory");
        Check(vkBindImageMemory(host.device(), image, memory, 0), "bind render texture image memory");
        view = MakeView(host, image, format, aspect);
    }
};

VkFormat DepthFormat(Host& host) {
    for (auto format : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM}) {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(host.physicalDevice(), format, &properties);
        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) return format;
    }
    throw std::runtime_error("no Vulkan depth attachment format");
}

struct Transfer {
    Host& host;
    VkCommandPool pool{};
    VkCommandBuffer command{};
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    explicit Transfer(Host& owner) : host(owner) {}
    ~Transfer() {
        if (pool) vkDestroyCommandPool(host.device(), pool, nullptr);
        if (buffer) vkDestroyBuffer(host.device(), buffer, nullptr);
        if (memory) vkFreeMemory(host.device(), memory, nullptr);
    }

    void Allocate(std::size_t bytes, VkBufferUsageFlags usage) {
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = bytes;
        info.usage = usage;
        Check(vkCreateBuffer(host.device(), &info, nullptr, &buffer), "create render texture transfer buffer");
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(host.device(), buffer, &requirements);
        VkMemoryAllocateInfo allocation{};
        allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocation.allocationSize = requirements.size;
        VkPhysicalDeviceMemoryProperties hostProperties{};
        vkGetPhysicalDeviceMemoryProperties(host.physicalDevice(), &hostProperties);
        allocation.memoryTypeIndex = HostVisibleMemoryType(hostProperties, requirements.memoryTypeBits);
        Check(vkAllocateMemory(host.device(), &allocation, nullptr, &memory), "allocate render texture transfer memory");
        Check(vkBindBufferMemory(host.device(), buffer, memory, 0), "bind render texture transfer memory");
        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        poolInfo.queueFamilyIndex = host.queueFamily();
        Check(vkCreateCommandPool(host.device(), &poolInfo, nullptr, &pool), "create render texture transfer pool");
        VkCommandBufferAllocateInfo commandInfo{};
        commandInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        commandInfo.commandPool = pool;
        commandInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        commandInfo.commandBufferCount = 1;
        Check(vkAllocateCommandBuffers(host.device(), &commandInfo, &command), "allocate render texture transfer commands");
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(command, &begin), "begin render texture transfer");
    }

    void Submit() {
        Check(vkEndCommandBuffer(command), "end render texture transfer");
        VkSubmitInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        info.commandBufferCount = 1;
        info.pCommandBuffers = &command;
        Check(vkQueueSubmit(host.queue(), 1, &info, VK_NULL_HANDLE), "submit render texture transfer");
        Check(vkQueueWaitIdle(host.queue()), "wait for render texture transfer");
    }
};

void Transition(VkCommandBuffer command, VkImage image, VkImageLayout from, VkImageLayout to,
                VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(command, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

VkBufferImageCopy CopyRegion(VkExtent2D extent) {
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {extent.width, extent.height, 1};
    return copy;
}
}

struct VulkanRenderTexture::Impl {
    Host& host;
    portable::RenderDevice& device;
    portable::RenderTextureOptions options;
    VkExtent2D extent{};
    ImageStorage color;
    ImageStorage depth;
    VkImageView opaqueSample{};
    VkFramebuffer shadowFramebuffer{};
    bool initialized{};

    Impl(Host& h, portable::RenderDevice& d, const portable::RenderTextureOptions& requested)
        : host(h), device(d), options(requested), color(h), depth(h) {}

    ~Impl() {
        try { host.WaitIdle(); } catch (...) {}
        if (shadowFramebuffer) vkDestroyFramebuffer(host.device(), shadowFramebuffer, nullptr);
        if (opaqueSample) vkDestroyImageView(host.device(), opaqueSample, nullptr);
    }

    std::size_t PixelBytes() const {
        if (color.format != VK_FORMAT_R8G8B8A8_UNORM)
            throw std::logic_error("HDR render textures do not expose RGBA8 snapshots");
        return std::size_t(extent.width) * extent.height * 4;
    }

    void RequireIdle() const {
        if (!device.resourceChangesAllowed())
            throw std::logic_error("Vulkan render texture transfer requires an idle device");
    }
};

VulkanRenderTexture::VulkanRenderTexture(Host& host, portable::RenderDevice& device,
                                         const portable::RenderTextureOptions& options)
    : VulkanRenderTexture(host, device, options, Storage::bytes) {}

VulkanRenderTexture::VulkanRenderTexture(Host& host, portable::RenderDevice& device,
                                         const portable::RenderTextureOptions& options, Storage storage)
    : impl_(std::make_unique<Impl>(host, device, options)) {
    auto& texture = *impl_;
    texture.RequireIdle();
    const bool hdr = storage == Storage::linear16;
    const std::size_t bytesPerPixel = hdr ? 8 : 4;
    if (options.width <= 0 || options.height <= 0 ||
        (options.format != portable::RenderTextureFormat::rgb8 && options.format != portable::RenderTextureFormat::rgba8) ||
        std::size_t(options.width) > std::numeric_limits<std::size_t>::max() / bytesPerPixel / std::size_t(options.height))
        throw std::invalid_argument("invalid Vulkan render texture dimensions or format");
    texture.extent = {std::uint32_t(options.width), std::uint32_t(options.height)};
    const auto format = hdr ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R8G8B8A8_UNORM;
    VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (hdr) {
        VkFormatProperties caps{};
        vkGetPhysicalDeviceFormatProperties(host.physicalDevice(), format, &caps);
        constexpr VkFormatFeatureFlags required = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT |
            VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
            VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        if ((caps.optimalTilingFeatures & required) != required)
            throw std::runtime_error("HDR target requires filtered, blendable RGBA16F");
    } else {
        usage |= VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    }
    texture.color.Allocate(texture.extent, format, usage, VK_IMAGE_ASPECT_COLOR_BIT);
    texture.depth.Allocate(texture.extent, DepthFormat(host), VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                           VK_IMAGE_ASPECT_DEPTH_BIT);
    if (options.format == portable::RenderTextureFormat::rgb8)
        texture.opaqueSample = MakeView(host, texture.color.image, texture.color.format, VK_IMAGE_ASPECT_COLOR_BIT,
            {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_ONE});
}

VulkanRenderTexture::~VulkanRenderTexture() = default;
const portable::RenderTextureOptions& VulkanRenderTexture::options() const { return impl_->options; }
portable::RenderDevice& VulkanRenderTexture::owner() const noexcept { return impl_->device; }
VkExtent2D VulkanRenderTexture::extent() const noexcept { return impl_->extent; }
VkImage VulkanRenderTexture::colorImage() const noexcept { return impl_->color.image; }
VkImageView VulkanRenderTexture::colorView() const noexcept { return impl_->color.view; }
VkFormat VulkanRenderTexture::colorFormat() const noexcept { return impl_->color.format; }
VkImageView VulkanRenderTexture::sampledView() const noexcept { return impl_->opaqueSample ? impl_->opaqueSample : impl_->color.view; }
VkImage VulkanRenderTexture::depthImage() const noexcept { return impl_->depth.image; }
VkImageView VulkanRenderTexture::depthView() const noexcept { return impl_->depth.view; }
VkFormat VulkanRenderTexture::depthFormat() const noexcept { return impl_->depth.format; }
VkFramebuffer VulkanRenderTexture::ShadowFramebuffer(VkRenderPass clearPass) {
    if (impl_->shadowFramebuffer) return impl_->shadowFramebuffer;
    const VkImageView views[]{colorView(), depthView()};
    VkFramebufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    info.renderPass = clearPass;
    info.attachmentCount = 2;
    info.pAttachments = views;
    info.width = extent().width;
    info.height = extent().height;
    info.layers = 1;
    VkFramebuffer framebuffer{};
    Check(vkCreateFramebuffer(impl_->host.device(), &info, nullptr, &framebuffer), "create shadow framebuffer");
    return impl_->shadowFramebuffer = framebuffer;
}
void VulkanRenderTexture::MarkColorWritten() noexcept { impl_->initialized = true; }
bool VulkanRenderTexture::hasColorContents() const noexcept { return impl_->initialized; }

portable::RenderTexturePixels VulkanRenderTexture::CapturePixels() const {
    const auto& texture = *impl_;
    texture.RequireIdle();
    if (!texture.initialized) throw std::logic_error("Vulkan render texture pixels have not been written");
    portable::RenderTexturePixels pixels;
    pixels.options = options();
    pixels.rgba.resize(texture.PixelBytes());
    Transfer transfer(texture.host);
    transfer.Allocate(pixels.rgba.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    const auto image = colorImage();
    Transition(transfer.command, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    const auto copy = CopyRegion(extent());
    vkCmdCopyImageToBuffer(transfer.command, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, transfer.buffer, 1, &copy);
    VkBufferMemoryBarrier hostRead{};
    hostRead.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    hostRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    hostRead.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    hostRead.srcQueueFamilyIndex = hostRead.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    hostRead.buffer = transfer.buffer;
    hostRead.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(transfer.command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 0, nullptr, 1, &hostRead, 0, nullptr);
    Transition(transfer.command, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    transfer.Submit();
    void* data{};
    Check(vkMapMemory(texture.host.device(), transfer.memory, 0, VK_WHOLE_SIZE, 0, &data), "map render texture readback");
    InvalidateHostMemory(texture.host.device(), transfer.memory);
    std::memcpy(pixels.rgba.data(), data, pixels.rgba.size());
    vkUnmapMemory(texture.host.device(), transfer.memory);
    if (options().format == portable::RenderTextureFormat::rgb8)
        for (std::size_t i = 3; i < pixels.rgba.size(); i += 4) pixels.rgba[i] = 255;
    return pixels;
}

void VulkanRenderTexture::RestorePixels(const portable::RenderTexturePixels& pixels) {
    auto& texture = *impl_;
    texture.RequireIdle();
    if (pixels.version != 1 || pixels.options != options() || pixels.rgba.size() != texture.PixelBytes())
        throw std::invalid_argument("Vulkan render texture snapshot format mismatch");
    if (options().format == portable::RenderTextureFormat::rgb8)
        for (std::size_t i = 3; i < pixels.rgba.size(); i += 4)
            if (pixels.rgba[i] != 255) throw std::invalid_argument("opaque Vulkan render texture snapshot contains alpha");
    Transfer transfer(texture.host);
    transfer.Allocate(pixels.rgba.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    void* data{};
    Check(vkMapMemory(texture.host.device(), transfer.memory, 0, VK_WHOLE_SIZE, 0, &data), "map render texture restore memory");
    std::memcpy(data, pixels.rgba.data(), pixels.rgba.size());
    FlushHostMemory(texture.host.device(), transfer.memory);
    vkUnmapMemory(texture.host.device(), transfer.memory);
    const auto image = colorImage();
    Transition(transfer.command, image,
        texture.initialized ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, texture.initialized ? VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT : 0,
        VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    const auto copy = CopyRegion(extent());
    vkCmdCopyBufferToImage(transfer.command, transfer.buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    Transition(transfer.command, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    transfer.Submit();
    MarkColorWritten();
}

std::unique_ptr<portable::RenderTexture> CreateVulkanRenderTexture(
    Host& host, portable::RenderDevice& device, const portable::RenderTextureOptions& options, std::string& error) {
    try {
        auto texture = std::make_unique<VulkanRenderTexture>(host, device, options);
        error.clear();
        return texture;
    } catch (const std::exception& failure) {
        error = failure.what();
        return {};
    }
}
}
