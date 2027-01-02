#pragma once
#include <array>

namespace rw { struct Texture; }
namespace pal4::portable { enum class SceneCulling; }

namespace pal4::vulkan {
// Scoped scene material state, borrowed only during synchronous Atomic::render.
class ScopedAtomicLightmap final {
public:
    ScopedAtomicLightmap(rw::Texture*,std::array<float,4> scale,float alphaCutoff=-1.f,int blend=-1,int culling=0,bool sky=false,bool uvAlreadyApplied=false);
    // Override winding only, including when called inside another material scope.
    explicit ScopedAtomicLightmap(portable::SceneCulling winding) : previous_(current_) {
        current_.culling=static_cast<int>(winding);
    }
    ~ScopedAtomicLightmap();
    ScopedAtomicLightmap(const ScopedAtomicLightmap&)=delete;
    ScopedAtomicLightmap& operator=(const ScopedAtomicLightmap&)=delete;
private:
    friend class AtomicSubmission;
    friend struct SkinDrawPacket;
    struct State {
        rw::Texture* texture{};
        std::array<float,4> scale{1,1,1,1};
        float cutoff=-1.f;
        int blend=-1,culling=0;
        bool sky=false,uvOverride=false;
    };
    static thread_local State current_;
    State previous_;
};
}
