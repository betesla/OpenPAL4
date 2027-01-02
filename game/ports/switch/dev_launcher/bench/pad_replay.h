#pragma once

// QA-only, process-local input state. No SDL, network or system input APIs.
// Call Step once per rendered game frame, then apply State on that same thread.
#include <array>
#include <cstdint>
#include <istream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pal4::switch_game::bench {
enum class PadKey : unsigned { A, B, X, Y, Plus, Up, Down, Left, Right, Count };
struct PadState {
    std::array<bool, static_cast<unsigned>(PadKey::Count)> keys{};
    // SDL signed-axis convention, including negative Y for up.
    std::int16_t lx{}, ly{}, rx{}, ry{};
};

class PadReplay final {
    enum class Kind { Key, Tap, Stick, Wait, Release };
    struct Action { Kind kind; unsigned key{}; int x{}, y{}; std::uint32_t ms{}; };
    std::vector<Action> actions_;
    PadState state_{};
    std::size_t next_{};
    std::uint64_t deadline_{}, last_{}, wait_start_{};
    bool running_{}, waiting_{}, tapped_{};
    unsigned tap_key_{};

    static unsigned Key(const std::string& key) {
        static constexpr const char* names[] = {"A", "B", "X", "Y", "PLUS", "UP", "DOWN", "LEFT", "RIGHT"};
        for (unsigned i = 0; i < static_cast<unsigned>(PadKey::Count); ++i)
            if (key == names[i]) return i;
        throw std::invalid_argument("unknown pad key");
    }
    static int Number(const std::string& s, int lo, int hi) {
        if (s.empty() || s.size() > 7) throw std::invalid_argument("invalid number");
        std::size_t pos = 0;
        int value;
        try { value = std::stoi(s, &pos, 10); }
        catch (const std::exception&) { throw std::invalid_argument("invalid number"); }
        if (pos != s.size() || value < lo || value > hi) throw std::invalid_argument("number out of range");
        return value;
    }
    static std::vector<Action> Parse(std::istream& in) {
        std::vector<Action> actions;
        std::string line;
        std::uint64_t total_wait = 0;
        std::size_t lines = 0;
        std::array<bool, static_cast<unsigned>(PadKey::Count)> held{};
        // Bounded even for streams without newlines; never allocate an unbounded line.
        while (in.peek() != std::char_traits<char>::eof()) {
            if (++lines > 8192) throw std::invalid_argument("too many lines");
            line.clear();
            char c;
            while (in.get(c) && c != '\n') {
                if (line.size() == 160) throw std::invalid_argument("line too long");
                line.push_back(c);
            }
            std::istringstream row(line);
            std::string op, a, b, c2, extra;
            if (!(row >> op) || op[0] == '#') continue;
            if (actions.size() == 4096) throw std::invalid_argument("too many actions");
            Action item{};
            if (op == "KEY") {
                if (!(row >> a)) throw std::invalid_argument("missing key");
                item.key = Key(a);
                if (!(row >> b)) b = "TAP";
                if (b == "TAP") item.kind = Kind::Tap;
                else if (b == "DOWN" || b == "UP") { item.kind = Kind::Key; item.x = b == "DOWN"; }
                else throw std::invalid_argument("invalid key action");
                if (item.kind == Kind::Tap && held[item.key]) throw std::invalid_argument("tap while key held");
                if (item.kind == Kind::Key) held[item.key] = item.x != 0;
            } else if (op == "STICK") {
                if (!(row >> a >> b >> c2) || (a != "LEFT" && a != "RIGHT")) throw std::invalid_argument("invalid stick");
                item.kind = Kind::Stick; item.key = a == "RIGHT";
                item.x = Number(b, -32768, 32767); item.y = Number(c2, -32768, 32767);
            } else if (op == "WAIT") {
                if (!(row >> a)) throw std::invalid_argument("missing wait");
                item.kind = Kind::Wait; item.ms = static_cast<std::uint32_t>(Number(a, 1, 60000));
                total_wait += item.ms;
                if (total_wait > 3600000) throw std::invalid_argument("total wait too long");
            } else if (op == "RELEASE_ALL") { item.kind = Kind::Release; held = {}; }
            else throw std::invalid_argument("unknown replay action");
            if (row >> extra) throw std::invalid_argument("extra replay arguments");
            actions.push_back(item);
        }
        if (in.bad() || (in.fail() && !in.eof())) throw std::runtime_error("replay read failed");
        if (actions.empty()) throw std::invalid_argument("empty replay");
        return actions;
    }
public:
    // Entire script is validated before changing state. Rejects reentrant start.
    // Clock is monotonic milliseconds; timeout is bounded to one hour.
    void Start(std::istream& in, std::uint64_t now_ms, std::uint32_t timeout_ms) {
        if (running_) throw std::logic_error("replay already running");
        if (!timeout_ms || timeout_ms > 3600000 || now_ms > UINT64_MAX - timeout_ms)
            throw std::invalid_argument("invalid replay timeout");
        auto parsed = Parse(in);
        actions_ = std::move(parsed); state_ = {}; next_ = 0; waiting_ = tapped_ = false;
        last_ = now_ms; deadline_ = now_ms + timeout_ms; running_ = true;
    }
    // Close and every terminal condition release all buttons and axes.
    void Stop() noexcept { running_ = waiting_ = tapped_ = false; state_ = {}; }
    bool Running() const noexcept { return running_; }
    const PadState& State() const noexcept { return state_; }
    // Returns false after completion/timeout/clock regression; state is then zero.
    // A TAP is held for at least one complete caller frame, not just one event.
    bool Step(std::uint64_t now_ms) noexcept {
        if (!running_) return false;
        if (now_ms < last_ || now_ms >= deadline_) { Stop(); return false; }
        last_ = now_ms;
        if (tapped_) { state_.keys[tap_key_] = false; tapped_ = false; return true; }
        if (waiting_) {
            if (now_ms - wait_start_ < actions_[next_ - 1].ms) return true;
            waiting_ = false;
        }
        // A completed script retains its last state for the previous frame only.
        if (next_ == actions_.size()) { Stop(); return false; }
        while (next_ < actions_.size()) {
            const auto& a = actions_[next_++];
            switch (a.kind) {
            case Kind::Key: state_.keys[a.key] = a.x != 0; break;
            case Kind::Tap:
                state_.keys[a.key] = true; tap_key_ = a.key; tapped_ = true; return true;
            case Kind::Stick:
                if (a.key) { state_.rx = static_cast<std::int16_t>(a.x); state_.ry = static_cast<std::int16_t>(a.y); }
                else { state_.lx = static_cast<std::int16_t>(a.x); state_.ly = static_cast<std::int16_t>(a.y); }
                break;
            case Kind::Wait: waiting_ = true; wait_start_ = now_ms; return true;
            case Kind::Release: state_ = {}; break;
            }
        }
        return true;
    }
};
} // namespace pal4::switch_game::bench
