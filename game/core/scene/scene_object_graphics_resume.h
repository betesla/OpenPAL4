#pragma once
#include <memory>
namespace pal4::portable {
class SceneObjects;
class ChapterSceneRenderer;
// Prepared native candidates; the real CPU collection stays frozen until the
// complete scene coordinator has validated its global Frame domain.
class SceneObjectGraphicsResume {
public:
    ~SceneObjectGraphicsResume();
    SceneObjectGraphicsResume(const SceneObjectGraphicsResume&)=delete;
    SceneObjectGraphicsResume& operator=(const SceneObjectGraphicsResume&)=delete;
    void Validate();
    void Commit();
    bool Committed()const noexcept;
private:
    friend class SceneObjects;
    friend class ChapterSceneRenderer;
    struct Data;std::shared_ptr<Data> data_;
    explicit SceneObjectGraphicsResume(std::shared_ptr<Data>)noexcept;
    void CommitValidated()noexcept;
};
}
