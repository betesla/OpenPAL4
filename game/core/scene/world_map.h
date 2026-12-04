#pragma once

#include "core/scripting/script_stack.h"

#include <array>
#include <string_view>

namespace pal4::portable {

inline constexpr std::size_t kWorldMapLocationCount = 21;
using WorldMapLayout = std::array<std::array<float,2>, kWorldMapLocationCount>;

struct WorldMapLocationView {
    std::string_view name;
    std::uint32_t state{};
    bool enabled{};
};

struct ChapterWorldMapView {
    bool visible{}, flying{}, marker_visible{};
    std::optional<std::size_t> pending;
    std::optional<std::uint32_t> prompt;
    std::array<WorldMapLocationView, kWorldMapLocationCount> locations{};
    std::array<float,2> marker{};
    std::string_view sequence;
};

class ChapterWorldMap final {
public:
    ChapterWorldMap();
    const ChapterWorldMapView& View() const noexcept { return view_; }
    void SetLayout(WorldMapLayout positions);
    bool Select(std::size_t index);
    bool Confirm(bool yes);

    // The initializer runs the original CSB synchronously against the same
    // globals before the caller publishes its external wait.
    void Open(ScriptToken, std::string_view source_world, ScriptGlobals&,
              std::span<const std::uint8_t> csb);
    void SetLocation(std::string_view name, std::int32_t state);
    bool Advance(float elapsed);
    struct Arrival {
        ScriptToken token;
        std::string_view destination;
    };
    std::optional<Arrival> TakeArrival();
    bool CancelWait(ScriptToken);
    void Reset() noexcept;

private:
    ChapterWorldMapView view_;
    std::optional<WorldMapLayout> positions_;
    std::optional<ScriptToken> waiting_;
    std::optional<Arrival> arrival_;
    std::array<float,2> velocity_{}, travel_{};
    float threshold_{}, timer_{};
};

} // namespace pal4::portable
