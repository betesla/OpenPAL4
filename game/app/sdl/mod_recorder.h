#pragma once
#include <string>
#include <string_view>
#include <cstdint>
namespace pal4::sdl_game::recording {
struct State {
    std::string phase, file, error;
    std::uint64_t frames{}, dropped{};
};
struct Endpoint {
    virtual bool request(std::string_view owner,std::string_view action)=0;
    virtual State status(std::string_view owner) const=0;
protected:
    ~Endpoint()=default;
};
// Trusted input adapters only; no direct guest/VM command. The player owns the
// endpoint for this SDL thread. Neither action nor owner is a filename.
inline thread_local Endpoint* endpoint{};
inline bool Request(std::string_view owner,std::string_view action) noexcept {
    try {
        return endpoint && !owner.empty() && owner.size()<=128 &&
               (action=="start" || action=="start-clean" || action=="stop") && endpoint->request(owner,action);
    } catch(...) {return false;}
}
inline State Status(std::string_view owner) noexcept {
    try {if(endpoint)return endpoint->status(owner);}
    catch(...) {}
    return {"unavailable",{},{}};
}
}
