#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace pal4::portable { class RenderDevice; class RenderTexture; }
namespace pal4::vulkan {
class Host;

class ShadowTextureProcess final {
public:
    ShadowTextureProcess(Host&,portable::RenderDevice&);
    ~ShadowTextureProcess();
    bool Downsample(portable::RenderTexture& destination,portable::RenderTexture& source,std::string&);
    bool Filter(portable::RenderTexture& first,portable::RenderTexture& auxiliary,std::uint32_t,std::string&);

private:
    struct Impl;
    Host& host_;
    portable::RenderDevice& device_;
    std::unique_ptr<Impl> impl_;
};
}
