#pragma once
#include "core/effects/effect_strip.h"
#include <functional>
#include <memory>

namespace pal4::portable {
// The pool and its source Strip must outlive every task borrowing this owner.
// The callback registers and retires actual child objects in the Dialog queue.
class EffectRumpShadow final {
public:
    using QueueChild = std::function<void(std::size_t, bool)>;
    EffectRumpShadow(EffectStrip&, const BinaryXmlNode& strip_config,
                     EffectTextures&, EffectObjectCounts&, QueueChild);
    ~EffectRumpShadow();
    EffectRumpShadow(const EffectRumpShadow&)=delete;
    EffectRumpShadow& operator=(const EffectRumpShadow&)=delete;
    void Configure(const BinaryXmlNode& task_config);
    void Initialize();
    void Activate();
    void Advance(float elapsed);
    void AdvanceChildren(double elapsed);
    void Stop();
    std::size_t ChildCount() const;
    const EffectStrip& Child(std::size_t) const;
    const std::array<float,16>& ChildTransform(std::size_t) const;
    bool ChildQueued(std::size_t) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
