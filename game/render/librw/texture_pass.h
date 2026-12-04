#pragma once
#include <cstdint>
namespace rw {struct Camera;struct Raster;}
namespace pal4::graphics {
struct TexturePassRaster { rw::Raster* color;rw::Raster* depth; };
// Adapter only: pass order and quad construction live in CameraTexturePass.
void RenderLibrwTexturePass(rw::Camera&,TexturePassRaster first,TexturePassRaster second,
                           bool repeated,std::uint32_t iterations,bool d3d9SampleCenters);
}
