#include "core/scene/world_map.h"
#include "core/base/gbk.h"
#include "core/scene/world_map_frame.h"
#include "core/scene/world_map_motion.h"
#include "core/session/view_lease.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <string>

namespace pal4::portable {
namespace {
constexpr float fly_speed = std::bit_cast<float>(WorldMapFrame::kFlySpeedBits);
std::string Upper(std::string_view name) {
    std::string result(name);
    for (auto& c : result)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return result;
}
class InitServices final : public IScriptContextServices {
public:
    explicit InitServices(ChapterWorldMap& map) : map_(map) {}
    ScriptResponse Invoke(const ScriptRequest& request) override {
        const auto& call = request.call;
        if (call.system_id != 130 || call.arguments.size() != 2)
            throw std::runtime_error("unexpected worldMap.csb initializer service");
        map_.SetLocation(std::get<std::string>(call.arguments[0]), std::get<std::int32_t>(call.arguments[1]));
        return {};
    }
private:
    ChapterWorldMap& map_;
};
}

ChapterWorldMap::ChapterWorldMap() { Reset(); }

void ChapterWorldMap::Reset() noexcept {
    view_ = {};
    for (std::size_t i = 0; i < view_.locations.size(); ++i)
        view_.locations[i].name = kOriginalWorldMapLocations[i];
    waiting_.reset();
    arrival_.reset();
    velocity_ = {};
    travel_ = {};
    threshold_ = timer_ = 0.f;
}

void ChapterWorldMap::SetLayout(WorldMapLayout positions) {
    if (view_.visible) throw std::logic_error("cannot replace active WorldMap layout");
    for (const auto point : positions)
        if (!std::isfinite(point[0]) || !std::isfinite(point[1]))
            throw std::invalid_argument("invalid WorldMap location position");
    positions_ = positions;
}

void ChapterWorldMap::Open(ScriptToken token, std::string_view source_world,
                           ScriptGlobals& globals, std::span<const std::uint8_t> csb) {
    if (!positions_ || waiting_ || arrival_ || !token.context || !token.sequence)
        throw std::logic_error("WorldMap requires an idle presented layout and a valid invoking wait");
    Reset();
    try {
        InitServices services(*this);
        ScriptStack initializer(globals);
        initializer.LoadCsb("worldMap:init", csb, DecodeGbk);
        if (!initializer.Push("worldMap:init","void init()",services) ||
            initializer.Tick(0) != ScriptState::finished)
            throw std::runtime_error("original worldMap.csb init failed: " + initializer.Error());
        const auto current = Upper(source_world);
        for (std::size_t i = 0; i < view_.locations.size(); ++i) {
            if (view_.locations[i].name != current) continue;
            view_.marker_visible = true;
            view_.marker = (*positions_)[i];
            break;
        }
        view_.visible = true;
        waiting_ = token;
    } catch (...) {
        Reset();
        throw;
    }
}

void ChapterWorldMap::SetLocation(std::string_view name, std::int32_t state) {
    const auto key = Upper(name);
    for (auto& location : view_.locations) {
        if (location.name != key) continue;
        location.state = std::bit_cast<std::uint32_t>(state);
        location.enabled = !view_.flying;
        return;
    }
}

bool ChapterWorldMap::Select(std::size_t index) {
    if (!view_.visible || !view_.marker_visible || view_.prompt || view_.flying ||
        index >= view_.locations.size()) return false;
    const auto& location = view_.locations[index];
    if (!location.state || !location.enabled) return false;
    if (location.state == 2) view_.prompt = 246;
    else {
        view_.pending = index;
        view_.prompt = static_cast<std::uint32_t>(index) + 287;
    }
    return true;
}

bool ChapterWorldMap::Confirm(bool yes) {
    if (!view_.visible || !view_.prompt) return false;
    view_.prompt.reset();
    if (!yes || !view_.pending) {
        view_.pending.reset();
        return true;
    }
    const auto target = (*positions_)[*view_.pending];
    const float dx = target[0] - view_.marker[0], dy = target[1] - view_.marker[1];
    threshold_ = std::sqrt(dx * dx + dy * dy);
    velocity_ = threshold_ > 0.f ? std::array{dx / threshold_ * .1f, dy / threshold_ * .1f}
                                 : std::array{0.f,0.f};
    view_.sequence = WorldMapDirectionSequence(velocity_[0], velocity_[1]);
    view_.flying = true;
    for (auto& location : view_.locations) location.enabled = false;
    travel_ = {};
    timer_ = fly_speed;
    return true;
}

bool ChapterWorldMap::Advance(float elapsed) {
    if (!std::isfinite(elapsed) || elapsed < 0.f) throw std::invalid_argument("invalid WorldMap frame delta");
    if (!view_.flying) return false;
    auto* loan=travelLease && travelLease->map==this?travelLease:nullptr;
    const bool continuous=loan && loan->sampleElapsed;
    if (!continuous && timer_ >= elapsed) {
        timer_ -= elapsed;
        return false;
    }
    timer_ = continuous?0.f:std::max(0.f, fly_speed - (elapsed - timer_));
    float gain=1.f;
    if(loan){
        const auto remaining=std::max(0.f,threshold_-std::hypot(travel_[0],travel_[1]));
        const float last=remaining/(.1f*fly_speed)+.001f;
        const float step=continuous?elapsed/fly_speed:1.f;
        gain=loan->finish?last:std::min(last,std::clamp(loan->speed,.03f,20.f)*step);
    }
    for (std::size_t axis = 0; axis < travel_.size(); ++axis) {
        const float delta = WorldMapFlightStep(velocity_[axis], fly_speed)*gain;
        travel_[axis] += delta;
        view_.marker[axis] += delta;
    }
    if(loan)loan->progress=threshold_>0?std::min(1.f,std::hypot(travel_[0],travel_[1])/threshold_):1.f;
    if (std::sqrt(travel_[0] * travel_[0] + travel_[1] * travel_[1]) < threshold_)
        return false;
    arrival_.emplace(Arrival{*waiting_, view_.locations[*view_.pending].name});
    if(loan)loan->arrived=true;
    waiting_.reset();
    view_.visible = view_.flying = view_.marker_visible = false;
    view_.pending.reset();
    return true;
}

std::optional<ChapterWorldMap::Arrival> ChapterWorldMap::TakeArrival() {
    const auto result = arrival_;
    arrival_.reset();
    return result;
}

bool ChapterWorldMap::CancelWait(ScriptToken token) {
    if ((!waiting_ || *waiting_ != token) && (!arrival_ || arrival_->token != token)) return false;
    Reset();
    return true;
}

} // namespace pal4::portable
