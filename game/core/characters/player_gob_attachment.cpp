#include "core/characters/player_gob_attachment.h"
#include "core/scripting/script_player_gob_attachment.h"
#include <limits>
#include <stdexcept>
namespace pal4::portable {
namespace {
class Runtime final:public pal4::IScriptPlayerGobAttachmentRuntime {
    IPlayerGobAttachmentServices& services_;std::string_view gob_,effect_;
    std::int32_t player_{};
    bool left_{};
    static constexpr std::uint32_t manager=0x1000,objects=0x2000,arena=0x3000,gob_text=0x4000,effect_text=0x5000;
public:
    Runtime(IPlayerGobAttachmentServices& services,std::string_view gob,std::string_view effect,std::int32_t player=0,bool left=false)
        :services_(services),gob_(gob),effect_(effect),player_(player),left_(left){}
    std::uint32_t PlayerManager() override{return manager;}
    std::uint32_t PlayerByIndex(std::uint32_t owner,std::int32_t index) override{if(owner!=manager)throw std::logic_error("foreign attachment player manager");return services_.HasPlayer(index)?static_cast<std::uint32_t>(index)+1:0;}
    std::uint32_t ReadWord(std::uint32_t address) override{
        if(address==gob_text+4)return gob_text;
        if(address==effect_text+4)return effect_text;
        if(address==gob_text+8)return static_cast<std::uint32_t>(gob_.size());
        if(address==effect_text+8)return static_cast<std::uint32_t>(effect_.size());
        if(address>=0x10014 && (address-0x10014)%0x1000==0)return (address-0x14);
        throw std::logic_error("foreign attachment word");
    }
    bool NameDiffersFromEmptyError(std::uint32_t object,std::uint32_t) override{if(object!=gob_text)throw std::logic_error("foreign attachment string");return !gob_.empty();}
    std::uint32_t EmptyStringAddress() override{return 0;}
    std::uint32_t ObjectManager() override{return objects;}
    std::uint32_t FindObject(std::uint32_t owner,std::uint32_t name) override{if(owner!=objects || name!=gob_text)throw std::logic_error("foreign attachment lookup");return services_.FindGob(gob_);}
    std::uint32_t ArenaManager() override{return arena;}
    void RemoveAnimatedObject(std::uint32_t owner,std::uint32_t gob) override{if(owner!=arena)throw std::logic_error("foreign attachment arena");services_.RemoveAnimatedGob(player_,gob,left_);}
    std::uint32_t RenderUnit(std::uint32_t player,std::uint32_t,const std::array<float,3>&,std::uint32_t,bool left) override{services_.AttachUnit(static_cast<std::int32_t>(player-1),effect_,left);return 1;}
    std::uint32_t RenderObject(std::uint32_t player,std::uint32_t gob,std::uint32_t transform,std::uint32_t,bool left) override{if(transform!=gob+0xb8)throw std::logic_error("foreign attachment transform");services_.AttachGob(static_cast<std::int32_t>(player-1),gob,effect_,left);return 1;}
    std::uint32_t CleanupWeapons(std::uint32_t player) override{services_.DetachGob(static_cast<std::int32_t>(player-1));return 1;}
    std::uint32_t SetupLeftHandEffect(std::uint32_t player,std::uint32_t name) override{if(name!=effect_text)throw std::logic_error("foreign effect name");services_.AttachEffect(static_cast<std::int32_t>(player-1),effect_,true);return 1;}
    std::uint32_t SetupRightHandEffect(std::uint32_t player,std::uint32_t name) override{if(name!=effect_text)throw std::logic_error("foreign effect name");services_.AttachEffect(static_cast<std::int32_t>(player-1),effect_,false);return 1;}
    std::uint32_t UpdateWeaponEffects(std::uint32_t player) override{services_.DetachEffects(static_cast<std::int32_t>(player-1));return 1;}
};
}
void PlayerGobAttachment::Attach(std::string_view gob,std::string_view effect,std::int32_t player,bool left){
    if(gob.find('\0')!=gob.npos || effect.find('\0')!=effect.npos || gob.size()>std::numeric_limits<std::uint32_t>::max() || effect.size()>std::numeric_limits<std::uint32_t>::max())throw std::invalid_argument("invalid attachment string");
    Runtime runtime(services_,gob,effect,player,left);(void)pal4::ScriptPlayerGobAttachment::Attach(0x4000,0x5000,player,left,runtime);
}
void PlayerGobAttachment::Detach(std::int32_t player){Runtime runtime(services_,{},{});(void)pal4::ScriptPlayerGobAttachment::Detach(player,runtime);}
void PlayerGobAttachment::AttachEffect(std::int32_t player,std::string_view effect,bool left){
    if(effect.find('\0')!=effect.npos || effect.size()>std::numeric_limits<std::uint32_t>::max())throw std::invalid_argument("invalid effect attachment string");
    Runtime runtime(services_,{},effect);(void)pal4::ScriptPlayerGobAttachment::AttachEffect(player,0x5000,left,runtime);
}
void PlayerGobAttachment::DetachEffects(std::int32_t player){Runtime runtime(services_,{},{});(void)pal4::ScriptPlayerGobAttachment::DetachEffect(player,runtime);}
}
