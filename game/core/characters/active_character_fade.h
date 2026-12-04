#pragma once
#include "core/effects/atomic_distance.h"
#include <functional>
#include <memory>
#include <string>

namespace pal4::portable {
// Owns world +28c records. Borrowed material owners must outlive their record;
// leave must perform the actual ScriptOnRemove5 scene teardown. If it throws,
// the record remains for retry; any partial teardown must therefore be retryable.
class ActiveCharacterFade final {
public:
    using Leave = std::function<void()>;
    ActiveCharacterFade();
    ~ActiveCharacterFade();
    ActiveCharacterFade(const ActiveCharacterFade&)=delete;
    ActiveCharacterFade& operator=(const ActiveCharacterFade&)=delete;
    bool Enqueue(std::string name, AtomicDistanceInstance&, Leave);
    // Rejects negative and nonfinite frame times without changing the queue.
    void Advance(float seconds);
    std::size_t Size() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
