#pragma once
#include <array>
#include <cstdint>
#include <string_view>
#include <stdexcept>
namespace pal4::portable {
class IPlayerGobAttachmentServices {
public:
    virtual ~IPlayerGobAttachmentServices()=default;
    virtual bool HasPlayer(std::int32_t player) const=0;
    virtual std::uint32_t FindGob(std::string_view name) const=0;
    virtual void RemoveAnimatedGob(std::int32_t player,std::uint32_t gob,bool left)=0;
    virtual void AttachGob(std::int32_t player,std::uint32_t gob,std::string_view effect,bool left)=0;
    virtual void AttachUnit(std::int32_t player,std::string_view effect,bool left)=0;
    virtual void DetachGob(std::int32_t player)=0;
    virtual void AttachEffect(std::int32_t,std::string_view,bool){throw std::logic_error("player effect attachment unavailable");}
    virtual void DetachEffects(std::int32_t){throw std::logic_error("player effect detachment unavailable");}
};
class PlayerGobAttachment {
public:
    explicit PlayerGobAttachment(IPlayerGobAttachmentServices& services):services_(services){}
    void Attach(std::string_view gob,std::string_view effect,std::int32_t player,bool left);
    void Detach(std::int32_t player);
    void AttachEffect(std::int32_t player,std::string_view effect,bool left);
    void DetachEffects(std::int32_t player);
private:
    IPlayerGobAttachmentServices& services_;
};
}
