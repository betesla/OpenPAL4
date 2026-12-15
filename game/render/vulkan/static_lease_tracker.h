#pragma once
#include <memory>
#include <set>

namespace pal4::vulkan {
// CPU mesh entries belonging to a scene share one weak owner. Check the small
// owner set per frame and scan individual meshes only when an owner expires.
// Weak ownership keeps the existing resource lifetime and teardown semantics.
class StaticLeaseTracker {
public:
    void Track(const std::shared_ptr<void>& lease) { owners_.insert(lease); }
    bool RemoveExpired() {
        bool expired=false;
        for(auto it=owners_.begin();it!=owners_.end();) {
            if(it->expired()){it=owners_.erase(it);expired=true;}else ++it;
        }
        return expired;
    }
    std::size_t Size() const noexcept { return owners_.size(); }
private:
    std::set<std::weak_ptr<void>,std::owner_less<std::weak_ptr<void>>> owners_;
};
}
