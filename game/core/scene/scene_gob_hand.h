#pragma once

#include "core/effects/effect_playback.h"
#include "core/scene/scene_objects.h"
#include "core/characters/actor_renderer.h"

namespace pal4::portable {
struct ChapterSceneGobHand final : SceneHandServices {
    SceneObjects& objects;
    EffectPlayback& effects;
    std::uint32_t gob;
    std::size_t actor;
    EffectPlayback::Handle effect{};
    std::unique_ptr<ActorSceneHandAttachment> binding;

    ChapterSceneGobHand(SceneObjects& scene, EffectPlayback& playback, std::uint32_t object)
        : objects(scene), effects(playback), gob(object), actor(scene.AttachmentActor(object)) {}
    ~ChapterSceneGobHand() override {
        if(binding)binding->Close();
        if(effects.Contains(effect))effects.Stop(effect);
        objects.ReleaseAttachmentGob(gob);
    }
    void AddToWorld() override {objects.SetAttachmentWorld(gob,true);}
    void RemoveFromWorld() override {objects.SetAttachmentWorld(gob,false);}
    std::array<std::uint32_t,2> CreateEffect(std::string_view name) override {
        // An empty script effect name attaches the model without a particle effect.
        if(name.empty())return {0xffffffffu,0u};
        effect=effects.CreateUnpausedAt(name,{0,1,1},1,false);
        return {effect.id,effect.system};
    }
    bool EffectNeedsUpdate(std::array<std::uint32_t,2> words) override {
        return effects.Contains({words[0],words[1]});
    }
    std::array<std::uint32_t,2> StopEffect(std::array<std::uint32_t,2> words) override {
        EffectPlayback::Handle handle{words[0],words[1]};
        effects.Stop(handle);
        effect=handle;
        return {handle.id,handle.system};
    }
    void PauseEffect(std::array<std::uint32_t,2> words) override {
        const EffectPlayback::Handle handle{words[0],words[1]};
        if(effects.Contains(handle))(void)effects.BeginWaiting(handle);
    }
    void SetEffectTransform(const Matrix& matrix) override {
        if(effects.Contains(effect))effects.Attach(effect,matrix);
    }
};
}
