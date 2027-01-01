#pragma once
#include "core/objects/collection_camera_bootstrap.h"
#include "core/objects/game_camera.h"
#include <algorithm>
#include <bit>
#include <cstdint>

namespace pal4::vulkan {
// TradeWindow::SetVisible and TradeWindowModelDisplay::SetGameObjectDisplay
// raise the lotus, LH and item together by 20 world units relative to BJ's
// inventory preview. Apply that translation before the sheet's top anchor.
inline std::array<float,16> ShopPreviewProjection(std::array<float,16> projection,
                                                  std::uint32_t width,std::uint32_t height){
    constexpr float shopLift=20.f;
    for(unsigned i=0;i<4;++i)projection[12+i]+=shopLift*projection[4+i];
    const float dp=std::min(width/800.f,height/600.f);
    const float offset=300.f*dp-height*.5f;
    // Translate in clip space, preserving both axis scales and depth.
    for(unsigned i=0;i<4;++i)projection[4*i+1]+=(2.f*offset/height)*projection[4*i+3];
    return projection;
}

// ZJM and BJ share the original collection camera. Fit the 800x600 design
// area into the actual viewport, including portrait and offscreen targets.
class SystemBackgroundCamera final {
public:
    explicit SystemBackgroundCamera(const portable::Scene& world) {
        using C=pal4::CollectionCameraBootstrap;
        camera_.SetCollision(false);
        camera_.SetParameters(0,{std::bit_cast<float>(C::kLookAtBits[0]),std::bit_cast<float>(C::kLookAtBits[1]),std::bit_cast<float>(C::kLookAtBits[2])},
            {std::bit_cast<float>(C::kFirstAngleBits),std::bit_cast<float>(C::kSecondAngleBits),0},std::bit_cast<float>(C::kDistanceBits));
        camera_.Update(0,world);
    }
    portable::RenderCamera RenderPose(std::uint32_t width,std::uint32_t height) const {
        const float aspect = float(width) / height;
        auto pose = camera_.RenderPose(aspect, 0, fit);
        if (aspect < 1.f) pose.viewWindow = {pose.viewWindow[1], pose.viewWindow[1] / aspect};
        return pose;
    }
    std::array<float,16> Matrix(std::uint32_t width,std::uint32_t height) const {
        const float aspect = float(width) / height;
        auto matrix = camera_.Matrix(aspect, 0, fit);
        // GameCameraSystem fits the long axis below 1:1. Expand both view
        // dimensions equally so the original width stays visible in portrait.
        if (aspect < 1.f) {
            for (unsigned col=0; col<4; ++col) {
                matrix[4*col] *= aspect;
                matrix[4*col+1] *= aspect;
            }
        }
        return matrix;
    }
private:
    static constexpr auto fit = portable::GameCameraFit::preserve_vertical_widescreen;
    portable::GameCameraSystem camera_{{5.f,45000.f,.5f}};
};
}
