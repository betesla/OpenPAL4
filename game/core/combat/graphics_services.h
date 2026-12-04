#pragma once
#include "core/combat/combat_matfx_session.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>

namespace pal4::portable {
class ChapterCombatSystemOwner;
class CombatActorManagerIdentity;
class CombatCameraProvider;
class ObjectMemory;

// A real backend-owned screen-effect manager and capture camera. Implementors
// retain their backend/device until Close and must reject unsupported effects.
class ICombatScreenCatalog {
public:
    virtual ~ICombatScreenCatalog()=default;
    virtual void Initialize()=0;
    virtual void Close()=0;
    virtual void HandleScript(std::int32_t)=0;
    virtual std::size_t HandlerCount()const noexcept=0;
    virtual std::uint32_t HandlerToken(std::uint32_t)const=0;
    virtual bool Initialized()const noexcept=0;
    virtual bool HasActiveEffect()const noexcept {return false;}
    virtual void CompositeActiveEffect(){throw std::logic_error("Combat screen composition is unavailable");}
};
// Owned for one factory lifetime; supplied services borrow the system,
// manager, camera and memory, and must retire before these owners.
class IChapterCombatGraphicsServices {
public:
    virtual ~IChapterCombatGraphicsServices()=default;
    virtual std::unique_ptr<ICombatScreenCatalog> CreateScreenCatalog(
        ChapterCombatSystemOwner&,CombatActorManagerIdentity&)=0;
    virtual std::unique_ptr<ICombatMatFxSessionServices> CreateMatFx(
        CombatCameraProvider&,ObjectMemory&,std::uint32_t owner)=0;
};
}
