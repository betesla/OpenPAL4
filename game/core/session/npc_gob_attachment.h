#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string_view>

namespace pal4::portable {
class SceneNpcs;
class SceneObjects;
class ChapterSceneRenderer;
class EffectPlayback;

class ChapterNpcGobAttachment final {
public:
    using Renderer = std::function<ChapterSceneRenderer&()>;
    ChapterNpcGobAttachment(SceneNpcs&, SceneObjects&, Renderer, EffectPlayback&);
    ~ChapterNpcGobAttachment();
    void Attach(std::string_view gob, std::string_view effect, std::string_view npc, bool left);
    void Detach(std::string_view npc);
    bool AttachEffect(std::string_view npc, std::string_view effect, bool left);
    void DetachEffects(std::string_view npc);
    void SynchronizeNpcCount();
    void RetireNpc(std::size_t index);
    void PrepareFrame();
    void Draw(std::size_t npc);
    bool Active() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
