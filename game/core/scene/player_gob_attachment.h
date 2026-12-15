#pragma once
#include "core/characters/player_gob_attachment.h"
#include <memory>
namespace pal4::portable {
class PlayerRoster;class SceneObjects;class ChapterSceneRenderer;class EffectPlayback;
class ChapterPlayerGobAttachment final:public IPlayerGobAttachmentServices {
public:
    ChapterPlayerGobAttachment(PlayerRoster&,SceneObjects&,ChapterSceneRenderer&,EffectPlayback&);
    ~ChapterPlayerGobAttachment();
    ChapterPlayerGobAttachment(const ChapterPlayerGobAttachment&)=delete;
    ChapterPlayerGobAttachment& operator=(const ChapterPlayerGobAttachment&)=delete;
    void Attach(std::string_view gob,std::string_view effect,std::int32_t player,bool left);
    void Detach(std::int32_t player);
    void AttachPlayerEffect(std::int32_t player,std::string_view effect,bool left);
    void DetachPlayerEffects(std::int32_t player);
    void PrepareFrame();
    void Draw(std::uint32_t player);
    bool Active()const noexcept;
    bool HasPlayer(std::int32_t player)const override;
    std::uint32_t FindGob(std::string_view name)const override;
    void RemoveAnimatedGob(std::int32_t player,std::uint32_t gob,bool left)override;
    void AttachGob(std::int32_t player,std::uint32_t gob,std::string_view effect,bool left)override;
    void AttachUnit(std::int32_t player,std::string_view effect,bool left)override;
    void DetachGob(std::int32_t player)override;
    void AttachEffect(std::int32_t player,std::string_view effect,bool left)override;
    void DetachEffects(std::int32_t player)override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
