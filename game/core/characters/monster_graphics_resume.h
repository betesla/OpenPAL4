#pragma once
#include <memory>
#include <vector>
namespace pal4::portable {
class SceneMonsterInstances;class MonsterSceneGraphics;class ActorRenderer;class ChapterSceneRenderer;
class MonsterProducerGraphicsResume {
public:
    ~MonsterProducerGraphicsResume();
    MonsterProducerGraphicsResume(const MonsterProducerGraphicsResume&)=delete;
    MonsterProducerGraphicsResume& operator=(const MonsterProducerGraphicsResume&)=delete;
    void Validate();void Commit();bool Committed()const noexcept;
private:
    friend class SceneMonsterInstances;friend class MonsterGraphicsResume;
    struct Data;std::shared_ptr<Data> data_;
    explicit MonsterProducerGraphicsResume(std::shared_ptr<Data>)noexcept;
    void CommitValidated()noexcept;
};
class MonsterGraphicsResume {
public:
    ~MonsterGraphicsResume();
    MonsterGraphicsResume(const MonsterGraphicsResume&)=delete;
    MonsterGraphicsResume& operator=(const MonsterGraphicsResume&)=delete;
    void Validate();void Commit();bool Committed()const noexcept;
    std::vector<ActorRenderer*> Renderers()const;
private:
    friend class MonsterSceneGraphics;friend class ChapterSceneRenderer;
    struct Data;std::shared_ptr<Data> data_;
    explicit MonsterGraphicsResume(std::shared_ptr<Data>)noexcept;
    void CommitValidated()noexcept;
};
}
