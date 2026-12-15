#pragma once
#include "core/scene/bsp_world_source.h"
#include <cstdint>
#include <array>
#include <optional>
#include <span>
#include <vector>
#include <utility>
namespace pal4::vulkan {
// Returns false for ambiguous ranges; unmapped draws deliberately stay visible.
inline bool ClaimBspDraws(const portable::BspWorldSource& source,std::size_t count,std::vector<std::uint8_t>& claimed){
 std::vector<std::uint8_t> next(count);if(source.sectors.empty())return false;
 for(const auto& sector:source.sectors){if(sector.firstDraw>count || sector.drawCount>count-sector.firstDraw)return false;
  for(std::size_t i=sector.firstDraw;i<std::size_t(sector.firstDraw)+sector.drawCount;++i)if(next[i]++)return false;}
 claimed=std::move(next);return true;
}
inline std::vector<std::uint8_t> SelectBspDraws(const portable::BspWorldSource& source,std::span<const std::uint8_t> claimed,std::span<const std::uint32_t> visible){
 std::vector<std::uint8_t> selected(claimed.size());for(std::size_t i=0;i<selected.size();++i)selected[i]=claimed[i]?0:1;
 for(auto id:visible){const auto& sector=source.sectors.at(id);for(std::size_t i=sector.firstDraw;i<std::size_t(sector.firstDraw)+sector.drawCount;++i)selected.at(i)=1;}
 return selected;
}
// Exact camera inputs to SectorTree::Visible: eye, frustum AABB and six
// planes. The owning world/tree and traversal order have the cache lifetime.
using BspVisibilityKey = std::array<std::uint32_t,33>;
class BspVisibilityCache {
public:
 template<class Query>
 const std::vector<std::uint8_t>& Resolve(const BspVisibilityKey& key,
     const portable::BspWorldSource& source,std::span<const std::uint8_t> claimed,Query&& query){
  if(!key_ || *key_!=key){
   auto visible=query();
   auto selected=SelectBspDraws(source,claimed,visible);
   visibleCount_=visible.size();selected_=std::move(selected);key_=key;
  }
  return selected_;
 }
 std::size_t VisibleCount()const{return visibleCount_;}
private:
 std::optional<BspVisibilityKey> key_;
 std::vector<std::uint8_t> selected_;
 std::size_t visibleCount_{};
};
}
