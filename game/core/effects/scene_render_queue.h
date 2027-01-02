#pragma once
#include "core/effects/geometry_queue_order.h"
#include <functional>
#include <memory>
#include <variant>

namespace pal4::portable {
// Frame-local game submission queue. Commands may own backend resources, but
// the queue and its ordering expose no native graphics/window API.
class SceneRenderQueue {
public:
    // A backend can wrap an uninterrupted run after sorting. It must execute
    // the supplied commands synchronously, exactly once and in their given order.
    using RunScope=void(*)(const std::function<void()>&);
    void Enqueue(float squared_distance,std::function<void()> draw,RunScope scope=nullptr);
    // Many draws can share one snapshot. Keep its owner in each command,
    // but not a heap-allocated closure or a pointer into a growing vector.
    template<class T>
    void EnqueueIndexed(float distance,const std::shared_ptr<T>& snapshot,std::size_t index,RunScope scope=nullptr){
        Append(distance,{IndexedDraw{snapshot,index,[](const void* data,std::size_t i){
            static_cast<const T*>(data)->Draw(i);
        }},scope});
    }
    void KeepAlive(std::shared_ptr<void> resource);
    void Flush();
    void Clear();
    bool Empty() const noexcept {return commands_.empty();}
private:
    std::vector<std::shared_ptr<void>> leases_;
    std::vector<GeometryQueueEntry> entries_;
    struct IndexedDraw {
        std::shared_ptr<const void> snapshot;
        std::size_t index;
        void (*invoke)(const void*,std::size_t);
        explicit operator bool()const noexcept{return bool(snapshot);}
        void operator()()const{invoke(snapshot.get(),index);}
    };
    struct Command {
        std::variant<std::function<void()>,IndexedDraw> draw;
        RunScope scope;
        void Execute()const{std::visit([](const auto& f){f();},draw);}
    };
    void Append(float distance,Command command);
    std::vector<Command> commands_;
    bool flushing_{};
};
}
