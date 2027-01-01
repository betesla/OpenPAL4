#pragma once
#include <array>

namespace rw {struct Texture;}
namespace pal4::portable::skin {
// Borrowed, versioned on the caller's model/owner scope. All texture pointers
// must outlive one synchronous atomic draw and expose a valid texture stamp.
struct Material {
    enum Kind {skin,cloth,eye,hair};
    Kind kind=skin;
    float mix=.75f,roughness=.46f,metallic=0,sheen=.25f,normal=.62f,knit=0,density=1,
          nacre=0,gilt=0,studio=1,coat=0,scatter=.35f,ior=1.38f,depth=.04f,wetness=.5f,occlusion=.3f;
    rw::Texture *map{},*zones{},*detail{};
    float iris=.36f,pupil=.13f;
    std::array<float,2> center{.5f,.5f};
    bool valid()const noexcept{
        auto unit=[](float x){return x>=0 && x<=1;};
        return map && kind>=skin && kind<=hair && unit(mix) && mix>0 &&
            unit(roughness) && unit(metallic) && unit(sheen) && normal>=0 && normal<=4 &&
            knit>=0 && knit<=2 && density>=0 && density<=8 && nacre>=0 && nacre<=2 &&
            gilt>=0 && gilt<=2 &&
            studio>=0 && studio<=4 && coat>=0 && coat<=2 && unit(scatter) && ior>=1 && ior<=2.5f &&
            unit(depth) && unit(wetness) && unit(occlusion) && unit(iris) && iris>0 &&
            unit(pupil) && pupil<iris && unit(center[0]) && unit(center[1]);
    }
};
inline thread_local const Material* (*lookup)(const rw::Texture*) noexcept{};
inline const Material* resolve(const rw::Texture* source)noexcept{
    const auto* m=lookup && source?lookup(source):nullptr;
    return m && m->valid()?m:nullptr;
}
}
