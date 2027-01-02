#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace pal4::graphics {
// One HAnim read feeds both representations. Copy the object bytes (RW
// need not initialize its padding words), then replace every non-XYZ lane
// before observing it. Neither output inherits source matrix flags.
template<class Matrix>
inline void ProjectActorBone(const Matrix& source,Matrix& skin,std::array<float,16>& numeric){
    static_assert(std::is_trivially_copyable_v<Matrix> && std::is_standard_layout_v<Matrix>);
    static_assert(sizeof(Matrix)==64 && sizeof(numeric)==64 &&
                  offsetof(Matrix,right)==0 && offsetof(Matrix,up)==16 &&
                  offsetof(Matrix,at)==32 && offsetof(Matrix,pos)==48 &&
                  offsetof(Matrix,flags)==12 && offsetof(Matrix,pad1)==28 &&
                  offsetof(Matrix,pad2)==44 && offsetof(Matrix,pad3)==60);
    Matrix clean;
    std::memcpy(&clean,&source,sizeof(clean));
    clean.flags=clean.pad1=clean.pad2=clean.pad3=0;
    skin=clean;
    std::memcpy(numeric.data(),&clean,sizeof(clean));
    numeric[15]=1.f;
}

// Each render hierarchy always owns its original, fixed-size allocation.
// Vulkan skin consumers only read matrices, so independent main actors can
// expose equal prefixes of one full pose. Detach a node before any private
// write. Both the hierarchy pointer slots and their backing outlive this plan;
// reset the views before discarding or resizing the shared pose.
template<class Matrix>
class ActorPaletteWrites {
    struct Scatter {Matrix* dst;std::uint8_t bone;};
    struct Target {Matrix** view;std::span<Matrix> owned;};
    std::vector<Target> full_;
    std::vector<std::span<Matrix>> dense_;
    std::vector<Scatter> sparse_;
    std::size_t size_{};
    Matrix* shared_{};
    bool split_{};
public:
    ActorPaletteWrites()=default;
    ActorPaletteWrites(const ActorPaletteWrites&)=delete;
    ActorPaletteWrites& operator=(const ActorPaletteWrites&)=delete;
    ~ActorPaletteWrites(){ResetViews();}
    std::size_t Bind(Matrix*& view,std::size_t count,std::span<const std::uint8_t> bones){
        const std::span<Matrix> dst(view,count);
        size_=std::max(size_,dst.size());
        full_.push_back({&view,dst});
        if(bones.size()*2>=dst.size())dense_.push_back(dst);
        else for(auto bone:bones){
            if(bone>=dst.size())throw std::out_of_range("invalid palette target");
            sparse_.push_back({&dst[bone],bone});
        }
        return full_.size()-1;
    }
    std::size_t Size()const noexcept{return size_;}
    void Share(std::span<Matrix> pose){
        if(pose.size()<size_)throw std::out_of_range("incomplete shared palette");
        if(shared_==pose.data() && !split_)return;
        shared_=pose.data();split_=false;
        for(auto& target:full_)*target.view=shared_;
    }
    std::size_t Detach(std::size_t index){
        if(!shared_)return 0;
        const auto& target=full_.at(index);
        if(*target.view==target.owned.data())return 0;
        std::copy_n(shared_,target.owned.size(),target.owned.data());
        *target.view=target.owned.data();
        split_=true;
        return target.owned.size();
    }
    void ResetViews()noexcept{
        if(!shared_)return;
        for(auto& target:full_)*target.view=target.owned.data();
        shared_=nullptr;split_=false;
    }
    std::size_t Publish(std::span<const Matrix> pose,bool initialize){
        if(pose.size()<size_)throw std::out_of_range("incomplete palette");
        if(shared_){ResetViews();initialize=true;}
        std::size_t writes{};
        if(initialize){
            for(const auto& target:full_){
                std::copy_n(pose.data(),target.owned.size(),target.owned.data());
                writes+=target.owned.size();
            }
            return writes;
        }
        for(auto dst:dense_){
            std::copy_n(pose.data(),dst.size(),dst.data());
            writes+=dst.size();
        }
        for(const auto& target:sparse_)*target.dst=pose[target.bone];
        return writes+sparse_.size();
    }
};

// Original frame + all 64 bytes of the source inverse bind, before flags
// are cleared for multiplication. Never compare floating-point values.
class ActorPalettePlan {
public:
    using InverseBits=std::array<std::uint32_t,16>;
    using Bind=std::pair<std::uint32_t,InverseBits>;
    // Construction only; no map lookups or retained pose values at draw time.
    struct Index {
        std::map<Bind,std::size_t> first;
        std::map<std::vector<std::size_t>,std::size_t> ranges;
    };
    std::size_t References()const noexcept{return references_;}
    std::size_t RowCount()const noexcept{return sources_.size()*3;}

    template<class Read>
    std::size_t Append(Index& index,std::span<const std::uint8_t> bones,Read read){
        const auto start=sources_.size();
        if(bones.empty())return RowCount();
        references_+=bones.size();
        for(auto bone:bones){
            const auto [it,added]=index.first.try_emplace(read(bone),RowCount());
            if(added)products_.push_back(it->first);
            sources_.push_back(it->second);
        }
        // A repeated sequence cannot contain a new product. Point the entire
        // node at the earlier contiguous range, keeping its original order.
        const auto [it,added]=index.ranges.try_emplace(
            std::vector<std::size_t>(sources_.begin()+start,sources_.end()),start*3);
        if(!added)sources_.resize(start);
        return it->second;
    }

    // First occurrences append three computed rows. For a partially shared
    // range the only extra input is an earlier triplet in this same output.
    template<class Rows,class Emit>
    void Prepare(Rows& rows,Emit emit)const{
        const auto base=rows.size();
        rows.reserve(base+RowCount());
        auto product=products_.begin();
        for(auto source:sources_){
            if(base+source==rows.size()){
                if(!emit(*product++)){rows.clear();return;}
            }else{
                for(unsigned i=0;i<3;++i)rows.push_back(rows[base+source+i]);
            }
        }
    }
private:
    std::size_t references_{};
    std::vector<Bind> products_;
    std::vector<std::size_t> sources_;
};
} // namespace pal4::graphics
