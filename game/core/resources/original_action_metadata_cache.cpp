#include "core/resources/original_action_metadata_cache.h"
#include "core/base/frame_profile.h"
#include "core/resources/mounted_resource.h"
#include <algorithm>
#include <iomanip>
#include <ostream>
#include <stdexcept>

namespace pal4::portable {
namespace {
bool IsAmf(std::string_view member) {
    if(member.size()<4)return false;
    std::string extension(member.substr(member.size()-4));
    for(auto& c:extension)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
    return extension==".amf";
}
}

std::optional<std::vector<std::uint8_t>> OriginalActionMetadataCache::Read(
    std::string_view member,const Loader& load) {
    if(!load)throw std::invalid_argument("original action metadata loader is empty");
    if(!IsAmf(member)){
        profile::Scope timing("actor.member.read");
        return load();
    }
    profile::Scope timing("actor.amf.read");
    const std::string key(member);
    if(const auto found=entries_.find(key);found!=entries_.end()){
        ++hits_;found->second.last_use=++clock_;return found->second.bytes;
    }
    ++misses_;
    std::optional<std::vector<std::uint8_t>> data;
    {
        profile::Scope source_timing("actor.amf.source_read");
        data=load();
        // Original loaders may short-circuit on a missing CPK index entry.
        // A newly mounted actor has no such entry; resolve the AMF alongside
        // its ANMs. Keep the original path authoritative if it exists.
        if(!data)if(auto file=gameResources.open(member))data=file.bytes(4u<<20);
    }
    if(!data)return {};
    ++source_reads_;source_bytes_+=data->size();
    if(data->size()<=byte_limit){
        while(entries_.size()>=entry_limit || bytes_>byte_limit-data->size()){
            if(entries_.empty())break;
            auto oldest=std::min_element(entries_.begin(),entries_.end(),[](const auto& a,const auto& b){
                return a.second.last_use<b.second.last_use;
            });
            bytes_-=oldest->second.bytes.size();entries_.erase(oldest);++evictions_;
        }
        if(data->size()<=byte_limit-bytes_){
            auto [entry,inserted]=entries_.emplace(key,Entry{*data,++clock_});
            (void)entry;
            if(inserted){bytes_+=data->size();++insertions_;}
        }
    }
    return data;
}

void OriginalActionMetadataCache::Clear() noexcept {
    entries_.clear();bytes_=0;clock_=hits_=misses_=source_reads_=source_bytes_=insertions_=evictions_=0;
}

void OriginalActionMetadataCache::WriteReport(std::ostream& output) const {
    output<<"{\"entries\":"<<entries_.size()<<",\"bytes\":"<<bytes_
          <<",\"hits\":"<<hits_<<",\"misses\":"<<misses_
          <<",\"source_reads\":"<<source_reads_<<",\"source_bytes\":"<<source_bytes_
          <<",\"insertions\":"<<insertions_<<",\"evictions\":"<<evictions_<<'}';
}
}
