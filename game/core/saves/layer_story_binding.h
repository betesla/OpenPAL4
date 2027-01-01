#pragma once
#include "core/scripting/layer_story.h"
#include <sstream>
#include <stdexcept>

namespace pal4::portable {
// A completed quest's receipt may outlive its map. Recover the historical
// team only to validate through LayerStory::Restore, never to move the player.
inline StoryBase HistoricalStoryAnchor(const StorySpec& spec,std::span<const std::byte> saved) {
    if(saved.empty() || saved.size()>4096)throw std::invalid_argument("invalid story checkpoint");
    std::string_view data(reinterpret_cast<const char*>(saved.data()),saved.size());
    if(!data.starts_with("pal4.story/1\n"))throw std::invalid_argument("unknown story checkpoint");
    for(int i=0;i<4;++i){
        const auto end=data.find('\n');
        if(end==data.npos)throw std::invalid_argument("truncated story checkpoint");
        data.remove_prefix(end+1);
    }
    StoryBase result{spec.world,spec.room,spec.story,{}};
    std::istringstream row{std::string(data.substr(0,data.find('\n')))};
    std::string scene;
    int story{},member{};
    if(!(row>>scene>>story>>result.leader) || scene!=spec.world+"/"+spec.room || story!=spec.story)
        throw std::invalid_argument("incompatible story anchor");
    while(row>>member){
        if(result.party.size()>=16)throw std::invalid_argument("invalid party");
        result.party.push_back(member);
    }
    if(!row.eof())throw std::invalid_argument("invalid story anchor");
    return result;
}
}
