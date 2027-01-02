#pragma once
#include "core/scene/scene.h"
#include <memory>
#include <string_view>

namespace pal4::portable {
class ArenaSource;
struct WaterSequence {
    Scene mesh;
    float period{};
    bool uses_environment_clump{};
};
std::shared_ptr<const WaterSequence> ReadWaterSequence(ArenaSource&,std::string_view world,std::string_view scene);

// Dedicated clump: all materials use the same frame. Backends opt in only
// when they can switch resident textures without rebuilding the geometry.
struct SequenceMaterial {
    virtual ~SequenceMaterial()=default;
    // Optional load-time residency. Never advance the playback clock or
    // change which frame the authored material selects.
    virtual void PrepareFrames() {}
    virtual void SelectFrame(std::size_t index)=0;
};

struct WaterClock {
    float last{},elapsed{};
    std::size_t frame{};
    // Original 66df20 advances at most one frame and drops excess time.
    void Update(float seconds,const WaterSequence& water){
        if(seconds<last)*this={};
        elapsed+=seconds-last;
        last=seconds;
        if(elapsed>=water.period){
            elapsed=0;
            frame=(frame+1)%water.mesh.textures.size();
        }
    }
};
}
