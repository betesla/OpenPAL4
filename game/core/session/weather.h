#pragma once
#include "core/effects/effect_playback.h"
#include "core/scene/game_world_weather_effects.h"
#include <bit>
#include <stdexcept>

namespace pal4::portable {
// Scene-scoped owner. Retire before its EffectPlayback is cleared or destroyed.
class SceneWeather final : private pal4::IGameWorldWeatherRuntime {
public:
    explicit SceneWeather(EffectPlayback& playback):playback_(playback){}
    ~SceneWeather(){try{Close();}catch(...) {}}
    void Open(std::int32_t type){(void)pal4::GameWorldWeatherEffects::Select(world,type,*this);}
    void Close(){(void)pal4::GameWorldWeatherEffects::UpdateExisting(world,*this);}
    void Sync(Point3 eye){eye_=eye;(void)pal4::GameWorldWeatherEffects::SyncCameraPosition(world,0,0,*this);}
private:
    static constexpr std::uint32_t world=0x1000,camera=0x2000,manager=0x3000;
    EffectPlayback& playback_;EffectPlayback::Handle handles_[2]{};Point3 eye_{};
    EffectPlayback::Handle& Handle(std::uint32_t address){if(address==world+408)return handles_[0];if(address==world+416)return handles_[1];throw std::logic_error("invalid weather handle");}
    void GetActorControl()override{}
    bool NeedsEffectUpdate(std::uint32_t address)override{return playback_.Contains(Handle(address));}
    std::uint8_t UpdateEffectContent(std::uint32_t address)override{playback_.Stop(Handle(address));return 1;}
    std::uint32_t GetEffectManager()override{return manager;}
    pal4::GameWorldEffectHandle CreateEffect(std::uint32_t owner,std::string_view name,std::uint32_t position,std::uint32_t first,std::uint32_t second,pal4::GameWorldEffectHandle& temporary)override{
        if(owner!=manager || position!=pal4::GameWorldWeatherEffects::kPositionAddress || first!=1 || second!=0)throw std::logic_error("invalid weather creation");
        const auto h=playback_.CreateAt(name,{0,1,1},1,false);temporary={h.id,h.system};return temporary;
    }
    void WriteWord(std::uint32_t address,std::uint32_t value)override{if(address==world+416)handles_[1].id=value;else if(address==world+420)handles_[1].system=value;else throw std::logic_error("invalid weather handle write");}
    std::uint32_t ResetTemporary(pal4::GameWorldEffectHandle& h)override{h={};return 0;}
    std::uint32_t GetCameraManager()override{return manager;}
    std::uint32_t ActiveCamera(std::uint32_t owner)override{if(owner!=manager)throw std::logic_error("invalid weather camera");return camera;}
    std::uint32_t ReadWord(std::uint32_t address)override{if(address<camera+116 || address>camera+124 || (address-camera-116)%4)throw std::logic_error("invalid weather camera field");return std::bit_cast<std::uint32_t>(eye_[(address-camera-116)/4]);}
    std::uint8_t UpdateEffectProperties(std::uint32_t address,const std::array<std::uint32_t,3>& p,std::uint8_t flag)override{if(flag)throw std::logic_error("invalid weather update");auto& h=Handle(address);playback_.SetPosition(h,{std::bit_cast<float>(p[0]),std::bit_cast<float>(p[1]),std::bit_cast<float>(p[2])});return 1;}
};
}
