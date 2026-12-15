#include "upload.h"
#include "package.h"
#include "../vulkan_host.h"
#include "../vulkan_host_memory.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::vulkan::landscape {
namespace {
constexpr VkFormat kFormat = VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkImageUsageFlags kUsage = VK_IMAGE_USAGE_SAMPLED_BIT |
    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

void Check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string("landscape ") + operation + ": VkResult " + std::to_string(result));
}

struct Device {
    VkDevice handle;
    VkPhysicalDeviceMemoryProperties memory{};

    explicit Device(Host& host) : handle(host.device()) {
        vkGetPhysicalDeviceMemoryProperties(host.physicalDevice(), &memory);
    }

    VkDeviceMemory Allocate(VkMemoryRequirements requirements, bool staging = false) const {
        VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        info.allocationSize = requirements.size;
        if (staging) {
            info.memoryTypeIndex = HostVisibleMemoryType(memory, requirements.memoryTypeBits);
        } else {
            std::uint32_t i = 0;
            for (; i < memory.memoryTypeCount; ++i)
                if ((requirements.memoryTypeBits & (1u << i)) &&
                    (memory.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) break;
            if (i == memory.memoryTypeCount)
                throw std::runtime_error("landscape requires compatible device-local memory");
            info.memoryTypeIndex = i;
        }
        VkDeviceMemory allocation{};
        Check(vkAllocateMemory(handle, &info, nullptr, &allocation), "allocate memory");
        return allocation;
    }
};

struct Buffer {
    const Device& device;
    VkBuffer handle{};
    VkDeviceMemory memory{};

    explicit Buffer(const Device& d) : device(d) {}
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    ~Buffer() {
        if (handle) vkDestroyBuffer(device.handle, handle, nullptr);
        if (memory) vkFreeMemory(device.handle, memory, nullptr);
    }

    void Create(VkDeviceSize bytes, VkBufferUsageFlags usage) {
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = bytes;
        info.usage = usage;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkBuffer buffer{};
        Check(vkCreateBuffer(device.handle, &info, nullptr, &buffer), "create buffer");
        handle = buffer;
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(device.handle, handle, &requirements);
        memory = device.Allocate(requirements, usage == VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        Check(vkBindBufferMemory(device.handle, handle, memory, 0), "bind buffer");
    }
};

// One tightly packed upload. Vertex, index and RGBA8 byte counts are all
// multiples of four, including odd and non-power-of-two image dimensions.
struct Layout {
    VkDeviceSize vertexBytes, indexBytes, total;
    std::vector<VkDeviceSize> offsets;

    explicit Layout(Host& host, const Package& package)
        : vertexBytes(package.vertices.size() * sizeof(Vertex)),
          indexBytes(package.indices.size() * sizeof(std::uint32_t)), total(vertexBytes) {
        if (!vertexBytes || !indexBytes)
            throw std::invalid_argument("landscape requires nonempty geometry");
        Append(indexBytes);
        VkFormatProperties format{};
        vkGetPhysicalDeviceFormatProperties(host.physicalDevice(), kFormat, &format);
        constexpr VkFormatFeatureFlags required = VK_FORMAT_FEATURE_BLIT_SRC_BIT |
            VK_FORMAT_FEATURE_BLIT_DST_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        if ((format.optimalTilingFeatures & required) != required)
            throw std::runtime_error("landscape RGBA8 linear mip blit unsupported");
        VkImageFormatProperties limits{};
        Check(vkGetPhysicalDeviceImageFormatProperties(host.physicalDevice(), kFormat, VK_IMAGE_TYPE_2D,
            VK_IMAGE_TILING_OPTIMAL, kUsage, 0, &limits), "query image limits");
        offsets.reserve(package.textures.size());
        for (const auto& t : package.textures) {
            if (!t.width || !t.height || t.width > limits.maxExtent.width || t.height > limits.maxExtent.height ||
                t.width > INT32_MAX || t.height > INT32_MAX ||
                std::bit_width((std::max)(t.width, t.height)) > static_cast<int>(limits.maxMipLevels) ||
                VkDeviceSize(t.width) * t.height * 4 != t.rgba.size())
                throw std::invalid_argument("invalid landscape RGBA8 texture dimensions or length");
            offsets.push_back(total);
            Append(t.rgba.size());
        }
    }

    void Append(VkDeviceSize bytes) {
        if (bytes > (std::numeric_limits<std::size_t>::max)() - total)
            throw std::length_error("landscape staging buffer too large");
        total += bytes;
    }

    void Fill(Buffer& staging, const Package& package) const {
        staging.Create(total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        const auto device = staging.device.handle;
        void* mapped{};
        Check(vkMapMemory(device, staging.memory, 0, VK_WHOLE_SIZE, 0, &mapped), "map staging");
        auto* dst = static_cast<std::byte*>(mapped);
        std::memcpy(dst, package.vertices.data(), static_cast<std::size_t>(vertexBytes));
        std::memcpy(dst + vertexBytes, package.indices.data(), static_cast<std::size_t>(indexBytes));
        for (std::size_t i = 0; i < offsets.size(); ++i) {
            const auto& bytes = package.textures[i].rgba;
            std::memcpy(dst + offsets[i], bytes.data(), bytes.size());
        }
        try {
            FlushHostMemory(device, staging.memory);
        } catch (...) {
            vkUnmapMemory(device, staging.memory);
            throw;
        }
        vkUnmapMemory(device, staging.memory);
    }
};

struct Image {
    VkImage handle{};
    VkDeviceMemory memory{};
    VkImageView view{};
    std::uint32_t levels{};

    void Create(const Device& device, const Texture& texture) {
        levels = std::bit_width((std::max)(texture.width, texture.height));
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = kFormat;
        info.extent = {texture.width, texture.height, 1};
        info.mipLevels = levels;
        info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = kUsage;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImage image{};
        Check(vkCreateImage(device.handle, &info, nullptr, &image), "create image");
        handle = image;
        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements(device.handle, handle, &requirements);
        memory = device.Allocate(requirements);
        Check(vkBindImageMemory(device.handle, handle, memory, 0), "bind image");
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = handle;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = kFormat;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, 1};
        VkImageView imageView{};
        Check(vkCreateImageView(device.handle, &vi, nullptr, &imageView), "create image view");
        view = imageView;
    }

    void Record(VkCommandBuffer cmd, VkBuffer staging, VkDeviceSize offset, const Texture& texture) const {
        constexpr auto dst = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        constexpr auto src = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = handle;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, 1};
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = dst;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &barrier);

        VkBufferImageCopy region{};
        region.bufferOffset = offset;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {texture.width, texture.height, 1};
        vkCmdCopyBufferToImage(cmd, staging, handle, dst, 1, &region);

        VkOffset3D extent{static_cast<int>(texture.width), static_cast<int>(texture.height), 1};
        for (std::uint32_t level = 1; level < levels; ++level) {
            barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 1, 0, 1};
            barrier.oldLayout = dst;
            barrier.newLayout = src;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                0, 0, nullptr, 0, nullptr, 1, &barrier);
            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1};
            blit.srcOffsets[1] = extent;
            extent.x = (std::max)(1, extent.x / 2);
            extent.y = (std::max)(1, extent.y / 2);
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
            blit.dstOffsets[1] = extent;
            vkCmdBlitImage(cmd, handle, src, handle, dst, 1, &blit, VK_FILTER_LINEAR);
        }

        // Only the last level was never a blit source. For 1x1 there is
        // just that level and no source range to transition.
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.oldLayout = dst;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, levels - 1, 1, 0, 1};
        VkImageMemoryBarrier ready[2]{barrier, barrier};
        if (levels > 1) {
            ready[1].srcAccessMask |= VK_ACCESS_TRANSFER_READ_BIT;
            ready[1].oldLayout = src;
            ready[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels - 1, 0, 1};
        }
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
            0, 0, nullptr, 0, nullptr, levels > 1 ? 2u : 1u, ready);
    }
};

// Independent pool: do not advance swapchain frame slots or reuse the
// frame command buffer while setting up immutable assets.
struct Batch {
    VkDevice device;
    VkCommandPool pool{};
    explicit Batch(Host& host) : device(host.device()) {
        VkCommandPoolCreateInfo info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        info.queueFamilyIndex = host.queueFamily();
        info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        Check(vkCreateCommandPool(device, &info, nullptr, &pool), "create upload pool");
    }
    Batch(const Batch&) = delete;
    Batch& operator=(const Batch&) = delete;
    ~Batch() { vkDestroyCommandPool(device, pool, nullptr); }

    VkCommandBuffer Begin() const {
        VkCommandBufferAllocateInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        info.commandPool = pool;
        info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        info.commandBufferCount = 1;
        VkCommandBuffer cmd{};
        Check(vkAllocateCommandBuffers(device, &info, &cmd), "allocate upload command");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(cmd, &begin), "begin upload");
        return cmd;
    }

    void Submit(VkQueue queue, VkCommandBuffer cmd) const {
        Check(vkEndCommandBuffer(cmd), "end upload");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        Check(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE), "submit upload");
        const auto result = vkQueueWaitIdle(queue);
        if (result != VK_SUCCESS) {
            // Avoid retiring staging or the pool while work may be pending.
            if (result != VK_ERROR_DEVICE_LOST) (void)vkDeviceWaitIdle(device);
            Check(result, "wait for upload");
        }
    }
};
} // namespace

struct Upload::Impl {
    Device device;
    Buffer vertices, indices;
    std::vector<Image> textures;
    VkSampler sampler{};

    explicit Impl(Host& host) : device(host), vertices(device), indices(device) {}
    ~Impl() {
        if (sampler) vkDestroySampler(device.handle, sampler, nullptr);
        for (const auto& t : textures) {
            if (t.view) vkDestroyImageView(device.handle, t.view, nullptr);
            if (t.handle) vkDestroyImage(device.handle, t.handle, nullptr);
            if (t.memory) vkFreeMemory(device.handle, t.memory, nullptr);
        }
    }

    void Initialize(Host& host, const Package& package) {
        const Layout layout(host, package);
        vertices.Create(layout.vertexBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        indices.Create(layout.indexBytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        textures.resize(package.textures.size());
        for (std::size_t i = 0; i < textures.size(); ++i)
            textures[i].Create(device, package.textures[i]);

        VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        info.minFilter = info.magFilter = VK_FILTER_LINEAR;
        info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        info.maxLod = VK_LOD_CLAMP_NONE;
        VkSampler sampling{};
        Check(vkCreateSampler(device.handle, &info, nullptr, &sampling), "create sampler");
        sampler = sampling;

        Buffer staging(device);
        layout.Fill(staging, package);
        Batch batch(host);
        const auto cmd = batch.Begin();
        const VkBufferCopy vertexCopy{0, 0, layout.vertexBytes};
        const VkBufferCopy indexCopy{layout.vertexBytes, 0, layout.indexBytes};
        vkCmdCopyBuffer(cmd, staging.handle, vertices.handle, 1, &vertexCopy);
        vkCmdCopyBuffer(cmd, staging.handle, indices.handle, 1, &indexCopy);
        VkMemoryBarrier available{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        available.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        available.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
            0, 1, &available, 0, nullptr, 0, nullptr);
        for (std::size_t i = 0; i < textures.size(); ++i)
            textures[i].Record(cmd, staging.handle, layout.offsets[i], package.textures[i]);
        batch.Submit(host.queue(), cmd);
    }
};

Upload::Upload(Host& host, const Package& package) : impl_(std::make_unique<Impl>(host)) {
    impl_->Initialize(host, package);
}
Upload::~Upload() = default;
VkBuffer Upload::vertices() const noexcept { return impl_->vertices.handle; }
VkBuffer Upload::indices() const noexcept { return impl_->indices.handle; }
VkSampler Upload::sampler() const noexcept { return impl_->sampler; }
VkImageView Upload::texture(std::uint32_t index) const { return impl_->textures.at(index).view; }
} // namespace pal4::vulkan::landscape
