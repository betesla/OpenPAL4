#pragma once
#include <memory>
namespace pal4::portable {
class SceneNpcs;
class ChapterSceneRenderer;
// Exclusive prepared candidates. CPU simulation and original pose producers
// stay frozen until commit. Destruction cancels before canonical storage dies.
class SceneNpcGraphicsResume {
public:
    ~SceneNpcGraphicsResume();
    SceneNpcGraphicsResume(const SceneNpcGraphicsResume&)=delete;
    SceneNpcGraphicsResume& operator=(const SceneNpcGraphicsResume&)=delete;
    void Validate();
    void Commit();
    bool Committed()const noexcept;
private:
    friend class SceneNpcs;
    friend class ChapterSceneRenderer;
    struct Data;std::shared_ptr<Data> data_;
    explicit SceneNpcGraphicsResume(std::shared_ptr<Data>)noexcept;
    // Only a coordinator that validated and performed no game callbacks in
    // between may publish after its final global resource validation.
    void CommitValidated()noexcept;
};
}
