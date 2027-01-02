#pragma once
#include "core/scripting/script_stack.h"
#include "core/session/puzzle_layout_data.h"
#include "core/session/puzzle_focus.h"
#include <span>
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
class VulkanSlidingPuzzle final {
public:
    struct Tile { int id, x, y, w, h; unsigned glyph; };
    enum class Phase { inactive, playing, won, exhausted };
    Phase phase() const noexcept { return phase_; }
    bool visible() const noexcept { return phase_ != Phase::inactive; }
    int remaining() const noexcept { return remaining_; }
    int selected() const noexcept { return selected_; }
    int focus() const noexcept { return focus_; }
    unsigned titleTextId() const noexcept { return titleTextId_; }
    const std::vector<Tile>& tiles() const noexcept { return tiles_; }

    // Shared original normal-puzzle layouts used by UiPropertyGrid.
    ScriptResponse Invoke(const ScriptRequest& r) {
        if (r.call.system_id == 131 && r.call.arguments.empty())
            return {std::int32_t(result_), false};
        if (r.call.system_id != 300 || r.call.arguments.size() != 1)
            throw std::invalid_argument("unsupported Vulkan sliding puzzle layout");
        const auto layout = std::get<std::int32_t>(r.call.arguments.front());
        std::span<const puzzle_data::PuzzleElementSpec> elements;
        int budget{};
        switch (layout) {
        case 0: elements = puzzle_data::kPuzzleEa; budget = 60; break;
        case 1: elements = puzzle_data::kPuzzleEb; budget = 70; break;
        case 2: elements = puzzle_data::kPuzzleEc; budget = 70; break;
        case 3: elements = puzzle_data::kPuzzleEd; budget = 80; break;
        case 4: elements = puzzle_data::kPuzzleEe; budget = 90; break;
        case 5: elements = puzzle_data::kPuzzleEf; budget = 70; break;
        default: throw std::invalid_argument("unsupported Vulkan sliding puzzle layout");
        }
        if (waiting_) throw std::logic_error("sliding puzzle already has a script wait");
        tiles_.clear();
        for (const auto& e : elements)
            tiles_.push_back({int(e[0]),int(e[1]),int(e[2]),int(e[3]),int(e[4]),e[5]});
        focus_ = 1;
        selected_ = 0;
        titleTextId_ = 0xeau + unsigned(layout);
        remaining_ = budget;
        result_ = 0;
        phase_ = Phase::playing;
        resultElapsed_ = 0;
        waiting_ = r.token;
        return {{}, true};
    }
    bool Select(int x, int y) noexcept {
        if (phase_ != Phase::playing) return false;
        for (const auto& t : tiles_)
            if (contains(t, x, y)) { focus_ = selected_ = t.id; return true; }
        return false;
    }
    void Confirm() noexcept {
        if (phase_ == Phase::playing) selected_ = selected_ ? 0 : focus_;
    }
    // A large piece can hide a smaller one from every directional scan.
    // Cycle in layout order, not by ID (some layouts omit or reorder IDs).
    void CycleFocus(bool next) noexcept {
        if (phase_ != Phase::playing || selected_) return;
        const auto n = tiles_.size();
        for (std::size_t i = 0; i < n; ++i) if (tiles_[i].id == focus_) {
            focus_ = tiles_[(i + (next ? 1 : n - 1)) % n].id;
            return;
        }
    }
    // Navigation never consumes a step. Only report committed slides as moves.
    bool Direction(int dx, int dy) noexcept {
        if (phase_ != Phase::playing || !cardinal(dx, dy)) return false;
        if (selected_) return Move(dx, dy);
        for (const auto& t : tiles_) if (t.id == focus_) {
            const int next = PuzzleNeighbor(t.x, t.y, t.w, t.h, 4, 6,
                dx != 0, dx < 0 || dy < 0, [&](int x, int y) {
                    for (const auto& other : tiles_) if (contains(other, x, y)) return other.id;
                    return 0;
                });
            if (next) focus_ = next;
            break;
        }
        return false;
    }
    bool Move(int dx, int dy) noexcept {
        if (phase_ != Phase::playing || remaining_ == 0 || !selected_ || !cardinal(dx, dy)) return false;
        for (auto& t : tiles_) if (t.id == selected_) {
            Tile next = t;
            next.x += dx;
            next.y += dy;
            if (next.x < 0 || next.y < 0 || next.x + next.w > 4 || next.y + next.h > 6) return false;
            for (int x = next.x; x < next.x + next.w; ++x)
                for (int y = next.y; y < next.y + next.h; ++y) {
                    if (y == 5 && (next.id != 7 || x < 1 || x > 2)) return false;
                    for (const auto& other : tiles_)
                        if (other.id != t.id && contains(other, x, y)) return false;
                }
            t = next;
            --remaining_;
            if (t.id == 7 && (contains(t, 1, 5) || contains(t, 2, 5))) phase_ = Phase::won;
            else if (!remaining_) phase_ = Phase::exhausted;
            return true;
        }
        return false;
    }
    bool resultPending() const noexcept { return phase_ == Phase::won || phase_ == Phase::exhausted; }
    void Tick(float dt) noexcept {
        if (!resultPending()) { resultElapsed_ = 0; return; }
        if ((resultElapsed_ += dt) >= 4.f) Close();
    }
    void Escape() noexcept {
        if (phase_ != Phase::playing) return;
        if (selected_) selected_ = 0;
        else Close();
    }
    void Close() noexcept {
        if (!visible()) return;
        result_ = phase_ == Phase::won ? 1 : 0;
        phase_ = Phase::inactive;
        focus_ = selected_ = 0;
    }
    bool CancelWait(ScriptToken token) noexcept {
        if (!waiting_ || *waiting_ != token) return false;
        Reset();
        return true;
    }
    std::optional<ScriptToken> TakeCompletion() noexcept {
        if (visible()) return {};
        auto completed = waiting_;
        waiting_.reset();
        return completed;
    }
    void Reset() noexcept {
        phase_ = Phase::inactive;
        waiting_.reset();
        focus_ = selected_ = result_ = remaining_ = 0;
    }

private:
    static bool cardinal(int dx, int dy) noexcept {
        return (dx == 0 && (dy == -1 || dy == 1)) || (dy == 0 && (dx == -1 || dx == 1));
    }
    static bool contains(const Tile& t, int x, int y) noexcept {
        return x >= t.x && x < t.x + t.w && y >= t.y && y < t.y + t.h;
    }
    std::vector<Tile> tiles_;
    std::optional<ScriptToken> waiting_;
    Phase phase_{Phase::inactive};
    int remaining_{}, focus_{}, selected_{}, result_{};
    unsigned titleTextId_{};
    float resultElapsed_{};
};
} // namespace pal4::portable
