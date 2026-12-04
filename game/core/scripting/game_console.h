#pragma once
#include <cstdint>
#include <memory>

namespace pal4::portable {
// Owns the original console state, independently of any modal UI frame.
// This boundary supports its visibility word and construction/retirement;
// command input, history and drawing are separate, still unbound consumers.
class GameConsole final {
public:
    explicit GameConsole(std::uint8_t construction_byte=0);
    ~GameConsole();
    GameConsole(const GameConsole&)=delete;
    GameConsole& operator=(const GameConsole&)=delete;
    [[nodiscard]] std::uint32_t VisibilityWord() const noexcept;
    [[nodiscard]] bool Active() const noexcept{return VisibilityWord()!=0;}
    // Original state Entry adapters directly write this word; retain all bits.
    void SetVisibilityWord(std::uint32_t);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
