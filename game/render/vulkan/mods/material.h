#pragma once
#include "compiler.h"

namespace pal4::vkmods {
// Render thread, between complete view families. A request is acknowledged
// only after its first non-pick draw can use a validated device pipeline.
// Hits count matching submissions (including split cutouts), not pixels.
struct MaterialStatus {
    std::uint64_t requested{},generation{},hits{},installs{};
    bool pending{};
    std::string slot,key,error;
};
std::uint64_t StageMaterial(std::string slot,std::shared_ptr<const Program> program,Parameters values={});
std::uint64_t UpdateMaterial(Parameters values);
std::uint64_t UndoMaterial();
MaterialStatus GetMaterialStatus();
} // namespace pal4::vkmods
