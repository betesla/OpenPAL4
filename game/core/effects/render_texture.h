#pragma once
#include <cstdint>
#include <vector>
#include <stdexcept>

namespace pal4::portable {
enum class RenderTextureFormat { rgb8, rgba8 };
struct RenderTextureOptions {
    int width{64},height{64};
    RenderTextureFormat format{RenderTextureFormat::rgb8};
    bool operator==(const RenderTextureOptions&)const=default;
};
// Defined color contents only, top-to-bottom RGBA bytes. No depth/stencil,
// sampler or native resource identity; callers must not read unwritten storage.
struct RenderTexturePixels {
    std::uint32_t version{1};
    RenderTextureOptions options;
    std::vector<std::uint8_t> rgba;
    bool operator==(const RenderTexturePixels&)const=default;
};
// Owned color/depth target. Native resources and context lifetime stay inside
// the backend; game callers see neither a graphics API nor a texture handle.
class RenderTexture {
public:
    virtual ~RenderTexture() = default;
    virtual const RenderTextureOptions& options() const = 0;
    virtual RenderTexturePixels CapturePixels()const{throw std::logic_error("render texture color capture unavailable");}
    virtual void RestorePixels(const RenderTexturePixels&){throw std::logic_error("render texture color restoration unavailable");}
};
}
