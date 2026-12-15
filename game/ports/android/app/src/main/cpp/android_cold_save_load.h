#pragma once
#include <charconv>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace pal4::android {
struct ColdSaveLoadRequest {
    std::int32_t slot{};
    std::string command;
    bool hold_when_ready{};
};

// Android callbacks only queue a cold load. The render owner supplies its real
// menu/context state and invokes the existing shared loader exactly once.
class ColdSaveLoadQueue final {
public:
    static std::int32_t ParseSlot(std::string_view text) {
        if(text.empty())throw std::invalid_argument("save slot must be an integer in 0..99");
        std::int32_t slot{};
        const auto parsed=std::from_chars(text.data(),text.data()+text.size(),slot);
        if(text.find_first_not_of("0123456789")!=text.npos ||
           parsed.ec!=std::errc{} || parsed.ptr!=text.data()+text.size() || slot<0 || slot>99)
            throw std::invalid_argument("save slot must be an integer in 0..99");
        return slot;
    }
    void Queue(std::int32_t slot,std::string command,bool cold_menu,bool paused,bool hold_when_ready=false) {
        if(slot<0 || slot>99)throw std::invalid_argument("save slot must be an integer in 0..99");
        if(!cold_menu)throw std::logic_error("save load requires the cold main menu");
        if(paused)throw std::logic_error("save load requires an unpaused cold main menu");
        if(pending_)throw std::logic_error("a cold save load is already queued");
        pending_=ColdSaveLoadRequest{slot,std::move(command),hold_when_ready};
    }
    const std::optional<ColdSaveLoadRequest>& Pending() const noexcept {return pending_;}
    template<class Loader>
    std::optional<ColdSaveLoadRequest> Consume(bool cold_menu,bool graphics_ready,Loader&& load) {
        if(!pending_ || !graphics_ready)return {};
        auto request=std::exchange(pending_,std::nullopt);
        if(!cold_menu)throw std::logic_error("queued save load lost its cold main menu");
        // Consume before calling: a real archive/restore failure cannot silently
        // retry on the next render frame or fall through to a NewGame request.
        load(request->slot);
        return request;
    }
private:
    std::optional<ColdSaveLoadRequest> pending_;
};
}
