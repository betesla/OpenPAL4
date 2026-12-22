#pragma once
#include "core/effects/geometry_queue_order.h"
#include <functional>
#include <memory>

namespace pal4::portable {
// Frame-local game submission queue. Commands may own backend resources, but
// the queue and its ordering expose no native graphics/window API.
class SceneRenderQueue {
public:
    // A backend can wrap an uninterrupted run after sorting. It must execute
    // the supplied commands synchronously, exactly once and in their given order.
    using RunScope=void(*)(const std::function<void()>&);
    void Enqueue(float squared_distance,std::function<void()> draw,RunScope scope=nullptr);
    void KeepAlive(std::shared_ptr<void> resource);
    void Flush();
    void Clear();
    bool Empty() const noexcept {return commands_.empty();}
private:
    std::vector<std::shared_ptr<void>> leases_;
    std::vector<GeometryQueueEntry> entries_;
    struct Command {std::function<void()> draw;RunScope scope;};
    std::vector<Command> commands_;
    bool flushing_{};
};
}
