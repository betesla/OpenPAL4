#pragma once
#include "core/characters/actor_resource_storage.h"
#include "core/characters/actor.h"
#include <functional>
namespace pal4::portable {
struct Actor;
struct SceneObjectGraphicsRuntimeState;
class RestoredSceneObjectResource;
class PlayerActions;
class ChapterSceneRenderer;
using PlayerResourceRestoreFactory=std::function<std::shared_ptr<RestoredSceneObjectResource>(
    std::uint32_t,const Actor&,const Matrix&,std::shared_ptr<ActorResourceStorage>,const SceneObjectGraphicsRuntimeState&)>;
class PlayerGraphicsResume {
public:
    ~PlayerGraphicsResume();
    PlayerGraphicsResume(const PlayerGraphicsResume&)=delete;
    PlayerGraphicsResume& operator=(const PlayerGraphicsResume&)=delete;
    void Validate();
    void Commit();
    bool Committed()const noexcept;
private:
    friend class PlayerActions;
    friend class ChapterSceneRenderer;
    struct Data;std::shared_ptr<Data> data_;
    explicit PlayerGraphicsResume(std::shared_ptr<Data>)noexcept;
    void CommitValidated()noexcept;
};
}
