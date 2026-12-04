#pragma once
#include "core/resources/binary_xml_config.h"
#include "core/effects/effect_texture.h"
#include "core/effects/effect_render_state.h"
#include <array>
#include <memory>
#include <optional>
#include <span>
namespace pal4::portable {
// One original HEF context. Hook positions are live world-space weapon-frame
// positions, sampled after the hand attachment has synchronized this frame.
class CombatWeaponHef final {
public:
    using Point = std::array<float,3>;
    using Pair = std::array<Point,2>;
    CombatWeaponHef(const BinaryXmlNode&, EffectTextures&, bool has_secondary_hooks);
    CombatWeaponHef(std::span<const std::uint8_t>, EffectTextures&, bool has_secondary_hooks);
    ~CombatWeaponHef();
    CombatWeaponHef(const CombatWeaponHef&)=delete;
    CombatWeaponHef& operator=(const CombatWeaponHef&)=delete;
    void Advance(double seconds, const Pair& primary, const std::optional<Pair>& secondary={});
    [[nodiscard]] Scene Mesh() const;
    [[nodiscard]] EffectRenderState RenderState() const;
    // Original hand deactivation removes its XML context immediately.
    void Close() noexcept;
    [[nodiscard]] bool Active() const noexcept;
private:
    struct Impl; std::unique_ptr<Impl> impl_;
};
}
