#pragma once

#include "core/effects/effect_particle.h"

#include <functional>
#include <map>

namespace pal4::portable {
class EffectCylinder;
class EffectStrip;
class EffectSequenceAnim;
class EffectClump;
class EffectCameraObject;

// MessageTask adapter for a real RtkPrtStdAtomicObject. It reuses the
// particle's +56 facet and forwards to the owning Dialog's message sender;
// it does not make a particle an EffectObject or add playback behavior.
class EffectVisualMessageTarget : public EffectNestedTarget {
public:
    using ConfiguredIdReader = std::function<std::int32_t(
        std::uint32_t, std::string_view, std::int32_t)>;
    using MessageSender = std::function<void(
        std::uint32_t, std::int32_t, std::string_view)>;

    using FacetResolver=std::function<std::uint32_t(std::uint32_t,std::string_view)>;
    using Dispatcher=std::function<void(std::int32_t,std::string_view,const MessageSender&)>;
    EffectVisualMessageTarget(FacetResolver,Dispatcher);
    void BindMessages(ConfiguredIdReader, MessageSender);

    [[nodiscard]] std::uint8_t Capabilities() const noexcept override;
    [[nodiscard]] std::uint32_t TaskFacet(
        std::uint32_t owner, std::string_view task) const override;
    void PlayEffect(std::uint32_t facet, std::uint8_t loop) override;
    [[nodiscard]] float RemainingEffectTime(std::uint32_t facet) override;
    void StopEffect(std::uint32_t facet) override;
    [[nodiscard]] std::int32_t ReadConfiguredId(
        std::uint32_t owner, std::string_view key,
        std::int32_t fallback) override;
    void SendMessage(std::uint32_t facet, std::int32_t id,
                     std::string_view text) override;

private:
    [[nodiscard]] std::uint32_t FacetOwner(std::uint32_t facet) const;

    FacetResolver resolver_;
    Dispatcher dispatcher_;
    ConfiguredIdReader id_reader_;
    MessageSender message_sender_;
    mutable std::map<std::uint32_t, std::uint32_t> owners_by_facet_;
};
class EffectStripMessageTarget final:public EffectVisualMessageTarget {
public:
    explicit EffectStripMessageTarget(EffectStrip&);
    void BindMessages(ConfiguredIdReader,MessageSender);
private: EffectStrip& strip_;
};
class EffectParticleMessageTarget final:public EffectVisualMessageTarget {
public:explicit EffectParticleMessageTarget(EffectParticle&);
};
class EffectBillboard;
class EffectBillboardMessageTarget final:public EffectVisualMessageTarget {
public:
    explicit EffectBillboardMessageTarget(EffectBillboard&);
    void BindMessages(ConfiguredIdReader,MessageSender);
private: EffectBillboard& billboard_;
};
class EffectCylinderMessageTarget final:public EffectVisualMessageTarget {
public:
    explicit EffectCylinderMessageTarget(EffectCylinder&);
    void BindMessages(ConfiguredIdReader,MessageSender);
private:EffectCylinder& cylinder_;
};
class EffectSequenceAnimMessageTarget final : public EffectVisualMessageTarget {
public:
    explicit EffectSequenceAnimMessageTarget(EffectSequenceAnim&);
};
class EffectClumpMessageTarget final : public EffectVisualMessageTarget {
public:
    explicit EffectClumpMessageTarget(EffectClump&);
};
class EffectCameraMessageTarget final : public EffectVisualMessageTarget {
public:
    explicit EffectCameraMessageTarget(EffectCameraObject&);
};
} // namespace pal4::portable
