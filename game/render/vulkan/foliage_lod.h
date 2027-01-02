#pragma once
#include "foliage_lod_source.h"
#include <limits>
#include <map>
#include <vector>

namespace pal4::vulkan {
// One instance per static environment clump. No dependency on scene names,
// mutable frame pointers as keys across clumps, or per-frame collection.
class FoliageLod {
    friend class FoliageLodBuilder;
    using Vec=foliage_detail::Vec;
    struct Pair {
        std::size_t index[2]{};
        foliage_detail::Snapshot source[2];
        Vec center{},normal[2]{};
        float extent{};
        int selected{-1};
    };
    std::vector<Pair> pairs_;
    std::vector<std::size_t> slots_;
    std::size_t Slot(std::size_t i) const noexcept {return i<slots_.size()?slots_[i]:none;}
public:
    static constexpr std::size_t none=std::numeric_limits<std::size_t>::max();
    std::size_t PairCount() const noexcept {return pairs_.size();}
    std::size_t Mate(std::size_t i) const noexcept {
        const auto slot=Slot(i);
        return slot==none?none:pairs_[slot/2].index[1-(slot&1)];
    }
    void Reset(std::size_t i) noexcept {
        const auto slot=Slot(i);
        if(slot!=none)pairs_[slot/2].selected=-1;
    }
    // Reject mutable inputs even when a geometry is re-used at the same
    // address. The caller additionally owns raster revision, pipeline, live
    // appearance/UV and visibility checks for BOTH members.
    template<class Atomic>
    bool Unchanged(std::size_t i,const Atomic& atomic) const {
        const auto slot=Slot(i);
        if(slot==none)return false;
        foliage_detail::Snapshot live;
        return live.Read(atomic) && live==pairs_[slot/2].source[slot&1];
    }
    // A draw call can be recorded for a partly clipped or entirely off-screen
    // quad. Require the complete cross inside the current positive-W view.
    bool InView(std::size_t i,const std::array<float,16>& mvp) const noexcept {
        const auto slot=Slot(i);
        if(slot==none)return false;
        const auto& pair=pairs_[slot/2];
        const auto inside=[&](int r,int sign,bool addW){
            const auto w=[&](int k)->double{return addW?mvp[k+3]:0.;};
            const auto component=[&](int k){return w(k)+sign*double(mvp[k+r]);};
            double c=component(12),radius=0,magnitude=std::abs(w(12))+std::abs(mvp[12+r]);
            for(int j=0;j<3;++j){
                const double m=component(j*4),x=m*pair.center[j];
                // The longer edge bounds the half diagonal plus the allowed
                // warp and center mismatch, including slightly skewed cards.
                c+=x;radius+=std::abs(m)*pair.extent;
                magnitude+=(std::abs(w(j*4))+std::abs(mvp[j*4+r]))*(std::abs(pair.center[j])+pair.extent);
            }
            return std::isfinite(magnitude) && c>radius+1.e-5*(1+magnitude);
        };
        return inside(2,1,false) && inside(2,-1,true) &&
               inside(0,1,true) && inside(0,-1,true) && inside(1,1,true) && inside(1,-1,true);
    }

    // Choice alone is never authorization to drop an item. Keep both if the
    // chosen mate did not actually draw or is not guaranteed to draw in this
    // same pass. Reset on uncertain/dynamic inputs or a disabled LOD policy.
    // eye/forward are in world space; focalPixels is height/(2*viewWindowY).
    std::size_t Preferred(std::size_t i,const Vec& eye,const Vec& forward,float focalPixels) noexcept {
        using namespace foliage_detail;
        const auto slot=Slot(i);
        if(slot==none)return none;
        auto& pair=pairs_[slot/2];
        const auto keepBoth=[&](){pair.selected=-1;return none;};
        auto ray=Sub(pair.center,eye);
        const float depth=Dot(ray,forward),nearest=depth-pair.extent*.5f;
        if(!(nearest>0 && std::isfinite(depth) && std::isfinite(focalPixels) && focalPixels>0 &&
             std::abs(Dot(forward,forward)-1)<.005f))return keepBoth();
        // The longer card edge is a stable size measure: it does not shrink
        // just because one plane is edge-on. Hysteresis belongs to the pair.
        const float pixels=focalPixels*pair.extent/nearest;
        if(!(pixels<(pair.selected<0?32.f:42.f)))return keepBoth();
        float distance;
        if(!Normalize(ray,distance))return keepBoth();
        const float facing[2]={std::abs(Dot(pair.normal[0],ray)),std::abs(Dot(pair.normal[1],ray))};
        // Looking along the common axis, neither original sheet represents
        // the silhouette. Prefer the complete cross to an almost empty card.
        if(std::max(facing[0],facing[1])<(pair.selected<0?.60f:.50f))return keepBoth();
        if(pair.selected<0)pair.selected=facing[1]>facing[0]?1:0;
        else if(facing[1-pair.selected]>facing[pair.selected]+.10f)pair.selected=1-pair.selected;
        return pair.index[pair.selected];
    }
};

// Drawing the preferred card is a two-phase operation. A command rejected
// later by clipping/occlusion must not serve as evidence to drop its mate.
struct FoliageDecision {
    bool skip{};
    std::uint64_t* confirmation{};
    std::uint64_t ticket{};
    void Drawn() const noexcept {if(confirmation)*confirmation=ticket;}
};
template<class Signature>
class FoliageDrawRecord {
    Signature signature_{};
    std::size_t ordinal_{FoliageLod::none};
    std::uint64_t issued_{},confirmed_{};
public:
    void Clear() noexcept {ordinal_=FoliageLod::none;confirmed_=0;}
    FoliageDecision Before(std::size_t current,std::size_t preferred,const Signature& signature){
        if(preferred==FoliageLod::none){Clear();return {};}
        if(current!=preferred)
            return {confirmed_ && confirmed_==issued_ && ordinal_==preferred && signature_==signature};
        signature_=signature;ordinal_=current;confirmed_=0;
        if(++issued_==0)++issued_;
        return {false,&confirmed_,issued_};
    }
};

// Load-time only. Supply static cutout candidates with the default pipeline,
// no skin, MatFX, lightmap, UV animation, or other mutable material source.
// Rebuild on clump replacement. The frame parent must own exactly two
// candidates; larger authored clusters cannot be arbitrarily paired.
class FoliageLodBuilder {
    struct Candidate {
        std::size_t index{};
        foliage_detail::Snapshot source;
        foliage_detail::Shape shape;
    };
    struct Group {std::size_t count{},first{},second{};};
    std::vector<Candidate> cards_;
    std::map<const void*,Group> groups_;
    std::map<const void*,std::map<std::array<int,4>,bool>> cutouts_;
public:
    template<class Atomic>
    void Add(std::size_t i,const Atomic& atomic){
        const auto* frame=atomic.getFrame();
        if(!frame || !frame->getParent())return;
        auto& group=groups_[frame->getParent()];
        if(++group.count>2)return;
        Candidate card;
        card.index=i;
        if(!card.source.Read(atomic) || !foliage_detail::Describe(card.source,card.shape)){
            group.count=3;return;
        }
        const auto& state=card.source.state;
        std::array<int,4> rect;
        if(!card.shape.TexelRect(state,rect)){group.count=3;return;}
        auto [it,inserted]=cutouts_[state.raster].try_emplace(rect);
        if(inserted)it->second=state.Cutout(rect);
        if(!it->second){group.count=3;return;}
        (group.count==1?group.first:group.second)=cards_.size();
        cards_.push_back(card);
    }
    FoliageLod Build(std::size_t count) const {
        FoliageLod result;
        for(const auto& entry:groups_){
            const auto& group=entry.second;
            if(group.count!=2)continue;
            const auto& a=cards_[group.first];const auto& b=cards_[group.second];
            if(a.index>=count || b.index>=count || a.index==b.index ||
               a.source.frame==b.source.frame || a.source.state!=b.source.state ||
               !foliage_detail::Crossed(a.shape,b.shape))continue;
            if(result.slots_.empty())result.slots_.assign(count,FoliageLod::none);
            if(result.slots_[a.index]!=FoliageLod::none || result.slots_[b.index]!=FoliageLod::none)
                return {}; // Ambiguous native ordinal ownership.
            const auto base=result.pairs_.size()*2;
            result.slots_[a.index]=base;result.slots_[b.index]=base+1;
            auto& pair=result.pairs_.emplace_back();
            pair.index[0]=a.index;pair.index[1]=b.index;
            pair.source[0]=a.source;pair.source[1]=b.source;
            pair.normal[0]=a.shape.normal;pair.normal[1]=b.shape.normal;
            for(int j=0;j<3;++j)pair.center[j]=(a.shape.center[j]+b.shape.center[j])*.5f;
            pair.extent=std::max({a.shape.width,a.shape.height,b.shape.width,b.shape.height});
        }
        return result;
    }
};
}
