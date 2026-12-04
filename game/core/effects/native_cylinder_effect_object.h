#pragma once
#include "core/effects/cylinder_object.h"
#include <memory>
namespace pal4 {
class NativeBaseObjectMemory;
class NativeEventDocumentRuntime;
class NativeEffectTextureDictionary;
class IEffectProximityRuntime;
class INativeDialogParticleQueues;
class NativeCylinderEffectObject final {
public:
    NativeCylinderEffectObject(NativeBaseObjectMemory&,NativeEventDocumentRuntime&,
                              NativeEffectTextureDictionary&,std::uint32_t system);
    ~NativeCylinderEffectObject();
    CylinderObjectState& State();
    bool Load(std::uint32_t document);
    std::uint32_t Frame();
    void Show(bool visible);
    void SetMode(std::uint32_t mode);
    bool Reset();
    void Advance(double delta);
    std::uint8_t Draw(std::uint32_t context,std::uint32_t gate,IEffectProximityRuntime&);
    void ReadScale(std::array<float,3>&);
    void ReadPosition(std::array<float,3>&);
    void ReadRotation(std::array<float,3>&);
    void Rotate(const std::array<float,3>&,bool relative);
    void Move(const std::array<float,3>&,bool relative);
    void SetScale(const std::array<float,3>&,std::uint32_t mode);
    void ReadColor(std::array<std::uint8_t,4>&);
    void SetColor(const std::array<std::uint8_t,4>&);
    void ReleasePlayback(INativeDialogParticleQueues&);
private:
    class Runtime;
    std::unique_ptr<Runtime> runtime_;
};
} // namespace pal4
