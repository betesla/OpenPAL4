#pragma once

#include "dff_frustum_cache.h"
#include "dff_cull_batch.h"
#include <bit>
#include <span>
#include <type_traits>

namespace pal4::vulkan {

// Main-thread reentrancy guard, not a thread lock. The owning draw always
// joins the worker before it grants write access to the detached inputs.
class DffSnapshotAccess {
    bool& busy_;
public:
    const bool owns;
    explicit DffSnapshotAccess(bool& busy,bool eligible=true)
        :busy_(busy),owns(eligible && !busy){if(owns)busy_=true;}
    DffSnapshotAccess(const DffSnapshotAccess&)=delete;
    ~DffSnapshotAccess(){if(owns)busy_=false;}
};

inline bool SameDffFrustum(const DffValidatedFrustum& a,const DffValidatedFrustum& b) {
    if(a.valid!=b.valid || a.reorderSafe!=b.reorderSafe)return false;
    for(unsigned i=0;i<6;++i){
        for(unsigned j=0;j<3;++j)
            if(std::bit_cast<std::uint64_t>(a.planes[i].normal[j])!=std::bit_cast<std::uint64_t>(b.planes[i].normal[j]))return false;
        if(std::bit_cast<std::uint64_t>(a.planes[i].distance)!=std::bit_cast<std::uint64_t>(b.planes[i].distance))return false;
    }
    return true;
}

// Only the default synchronous world pass can borrow frames between pipeline
// validation and drawing. No LTM is read speculatively (getLTM can sync a
// dirty hierarchy). A failed range check discards the entire borrowed view.
template<class Atomic, class Geometry, class Frame>
struct DffSerialBinding {
    Atomic* atomic{};
    Geometry* bounded{}; // null for missing/invalid bounds
    Frame* frame{};
    // Index in the immutable draw list, or a sentinel for multi-mesh nodes.
    // The visibility value itself belongs to the current callback, not here.
    std::size_t onlyDraw{static_cast<std::size_t>(-1)};

    template<class IsDefault>
    static bool Validate(std::span<DffSerialBinding> entries, IsDefault isDefault) {
        for(std::size_t i=0;i<entries.size();++i){
#ifdef __SWITCH__
            if(i+12<entries.size()){
                if(auto* next=entries[i+12].atomic){
                    __builtin_prefetch(next);
                    __builtin_prefetch(&next->renderCB);
                }
            }
#endif
            auto& entry=entries[i];
            auto* atomic=entry.atomic;
            if(!atomic)continue;
            if(!isDefault(atomic))return false;
            entry.frame=entry.bounded && atomic->geometry==entry.bounded?atomic->getFrame():nullptr;
        }
        return true;
    }
};

// The serial traversal already reads every LTM to validate its memo. Use
// those hot bytes for the OBB projection rather than fetching a second
// matrix from a scattered mesh. Widen exactly as in BoundsMatrix, without
// assuming packed vectors (RW has flags/padding between columns).
template<class Matrix>
struct DffLtmAxes {
    const Matrix& m;
    std::array<double,3> operator[](unsigned j) const {
        const auto& v=j==0?m.right:(j==1?m.up:m.at);
        return {v.x,v.y,v.z};
    }
};

// Kept contiguous, away from mesh vectors, materials, and local bounds.
template<class Matrix, bool cached=true>
struct DffLiveBounds {
    struct Uncached {void Invalidate() const {}};
    Matrix transform{};
    DffWorldBox box{};
    std::uint8_t hint{6};
    // 0..6 mirrors the detached input for this exact transform. The token
    // must also be invalidated by a queued draw refreshing the live bounds.
    static constexpr std::uint8_t unpublished=255;
    std::uint8_t publishedHint{unpublished};
    std::conditional_t<cached,DffCullMemo,Uncached> memo;

    template<class Convert>
    bool Refresh(const Matrix& live,const DffBounds& bounds,DffMatrix& matrix,Convert convert) {
        if(!box.valid || std::memcmp(&transform,&live,sizeof(live))!=0){
            memo.Invalidate();
            if constexpr(cached)publishedHint=unpublished;
            std::memcpy(&transform,&live,sizeof(live));
            matrix=convert(live);
            box=PrepareDffWorldBox(bounds,matrix);
        }
        return box.valid;
    }
    template<class Convert>
    bool Outside(const Matrix& live,const DffBounds& bounds,DffMatrix& matrix,Convert convert,
                 const DffValidatedFrustum& frustum,std::uint64_t generation,
                 std::size_t& hits,std::size_t& misses) requires(cached) {
        if(!Refresh(live,bounds,matrix,convert))return false;
        if constexpr(std::is_same_v<Matrix,DffMatrix>)
            return memo.Outside(generation,box,matrix,frustum,hint,hits,misses);
        else
            return memo.Outside(generation,box,DffLtmAxes<Matrix>{transform},frustum,hint,hits,misses);
    }

    // Only the owner calls this after Wait. A missing result still seeds
    // the next detached batch while computing the current draw serially.
    template<class Convert,class Stats>
    bool OutsideSnapshot(const Matrix& live,const DffBounds& bounds,DffMatrix& matrix,Convert convert,
                         const DffValidatedFrustum& frustum,std::uint64_t generation,
                         DffCullBatchItem& snapshot,const DffCullBatchResult* result,
                         bool verify,Stats& stats) requires(cached) {
        if(!Refresh(live,bounds,matrix,convert))return false;
        bool culled;
        if(result && publishedHint==hint && box.reorderSafe && generation){
            ++stats.batchUsed;
            culled=result->culled;
            if(verify){
                ++stats.batchVerified;
                const bool expected=DffOutsideFrustum(box,matrix,frustum,&hint);
                if(expected!=culled || hint!=result->hint)++stats.batchMismatch;
                culled=expected;
            }else hint=result->hint;
            memo.Publish(generation,hint,culled);
        }else{
            culled=memo.Outside(generation,box,DffLtmAxes<Matrix>{transform},frustum,hint,
                                stats.cacheHits,stats.cacheMisses);
        }
        if(publishedHint!=hint && box.reorderSafe){
            if(publishedHint==unpublished){
                snapshot.box=box;
                snapshot.matrix=matrix;
                snapshot.eligible=true;
            }
            snapshot.hint=hint;
            publishedHint=hint;
        }
        return culled;
    }
};
}
