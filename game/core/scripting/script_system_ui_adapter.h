#pragma once
#include <cstdint>

namespace pal4::portable {
// The application owns both the state transition and its UI event dispatcher.
class IScriptSystemUiOwner {
public:
    virtual ~IScriptSystemUiOwner() = default;
    virtual void EnterSystem(std::uint32_t state, std::uint32_t flags) = 0;
    virtual void DispatchSystemEvent(std::uint32_t descriptor,
                                     std::uint32_t selector,
                                     std::uint32_t reserved) = 0;
};

class ScriptSystemUiAdapter final {
public:
    explicit ScriptSystemUiAdapter(IScriptSystemUiOwner& owner) : owner_(owner) {}
    void Open(std::int32_t index);
private:
    IScriptSystemUiOwner& owner_;
};
}
