#pragma once
#include "core/extensions/actors/actors.h"

namespace pal4::actors {
// The DFF identity survives immutable asset copies and renderer rebuilds.
// Never use a raw address as a persistent model identity.
void RegisterModel(const Actor&,std::string_view model);
std::string ModelOf(const Actor&);
void SetRenderContext(std::string_view);

struct RenderPolicy {
    std::string model,action,owner,lock;
    std::uint64_t generation{};
    Vector tint{1,1,1};
    bool posed{},shadow{};
    bool Enabled() const noexcept {return !owner.empty();}
    void Apply(std::span<portable::DrawAppearance>) const;
    void Submitted(std::size_t atomic,bool prepared) const noexcept;
};
}
