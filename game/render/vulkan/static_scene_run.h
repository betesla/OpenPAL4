#pragma once

#include <array>
#include <cstring>
#include <memory>

namespace pal4::vulkan {
// One exact matrix product for a single view. The owner resets it at a
// view change. Reuse the actual product, not an identity shortcut: even
// the sign bits of zero participate in the pose and view comparisons.
class ScenePoseProduct {
public:
    using Matrix=std::array<float,16>;
    void Reset() noexcept {valid_=false;}
    bool MatchesView(const Matrix& installed,const Matrix& live) const noexcept {
        return valid_ && Equal(installed,live);
    }
    template<class Product>
    Matrix Project(const Matrix& pose,Product product) {
        if(!valid_ || !Equal(pose_,pose)){
            mvp_=product();
            pose_=pose;
            valid_=true;
        }
        return mvp_;
    }
private:
    static bool Equal(const Matrix& a,const Matrix& b) noexcept {
        return std::memcmp(a.data(),b.data(),16*sizeof(float))==0;
    }
    bool valid_{};
    Matrix pose_,mvp_;
};

// Only synchronous, callback-free portions of a scene render may share
// device state. Entering even a disabled nested scope invalidates the parent:
// restoring the previous *scope* does not restore the previous camera/target.
class StaticSceneRun final {
public:
    explicit StaticSceneRun(bool enabled) noexcept : previous_(current_) {
        if(previous_)previous_->owner_=nullptr;
        current_=enabled?this:nullptr;
    }
    ~StaticSceneRun(){current_=previous_;}
    StaticSceneRun(const StaticSceneRun&)=delete;
    StaticSceneRun& operator=(const StaticSceneRun&)=delete;

    static StaticSceneRun* Current() noexcept {return current_;}
    static StaticSceneRun* PreparedFor(const void* owner) noexcept {
        return current_ && current_->owner_==owner?current_:nullptr;
    }
    static void Invalidate(const void* owner) noexcept {
        if(current_ && current_->owner_==owner)current_->owner_=nullptr;
    }
    template<class Prepare>
    void PrepareFor(const void* owner,Prepare prepare) {
        if(owner_==owner)return;
        owner_=nullptr;
        projection_.Reset();
        mainTarget_=prepare();
        owner_=owner;
    }
    bool MainTarget() const noexcept {return mainTarget_;}

    using Matrix=ScenePoseProduct::Matrix;
    template<class Product>
    Matrix Project(const Matrix& pose,Product product) {
        return projection_.Project(pose,product);
    }
private:
    static inline thread_local StaticSceneRun* current_{};
    StaticSceneRun* previous_;
    const void* owner_{};
    bool mainTarget_{};
    ScenePoseProduct projection_;
};

// Avoid an atomic strong-reference increment/decrement in a static cache
// hit. Checking both control block and pointee matters for aliasing leases
// and for a new scene whose allocations reused the previous addresses.
inline bool SameStaticLease(const std::weak_ptr<void>& cached,const void* address,
                            const std::shared_ptr<void>& live) noexcept {
    return live && address==live.get() && !cached.expired() &&
           !cached.owner_before(live) && !live.owner_before(cached);
}
}
