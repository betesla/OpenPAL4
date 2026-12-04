#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::portable {
inline std::string JsonText(std::string_view value){
    std::string out="\"";constexpr char hex[]="0123456789abcdef";
    for(unsigned char c:value){
        if(c=='"' || c=='\\'){out+='\\';out+=static_cast<char>(c);}
        else if(c<32){out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
        else out+=static_cast<char>(c);
    }
    return out+'"';
}
// Game thread publishes immutable JSON; the profiling network worker never
// reads a game object. OPEN pins a generation while READ pages are exported.
class DiagnosticSnapshots {
public:
    bool Publish(std::string channel,std::string json){
        if(!Channel(channel) || json.size()>4u*1024*1024)return false;
        std::lock_guard lock(mutex_);
        latest_[channel]=std::make_shared<Snapshot>(Snapshot{++next_,std::move(json)});return true;
    }
    std::string Request(std::string_view command){
        std::istringstream in{std::string(command)};std::string prefix,verb,arg,extra;in>>prefix>>verb;
        if(prefix!="DIAG")return Error("expected DIAG command");
        std::lock_guard lock(mutex_);
        if(verb=="META"){
            std::string out="{\"schema\":1,\"channels\":{";bool first=true;
            for(const auto& [name,snapshot]:latest_){if(!first)out+=',';first=false;out+=JsonText(name)+":"+std::to_string(snapshot->id);}
            return out+"}}";
        }
        if(verb=="ERROR"){verb="OPEN";arg="error";}
        else if(verb=="OPEN")in>>arg;
        if(verb=="OPEN"){
            if(!Channel(arg) || in>>extra)return Error("invalid channel");
            const auto found=latest_.find(arg);if(found==latest_.end())return "{\"schema\":1,\"available\":false}";
            const auto& s=found->second;retained_[s->id]=s;
            std::erase(open_order_,s->id);open_order_.push_back(s->id);
            while(open_order_.size()>4){retained_.erase(open_order_.front());open_order_.erase(open_order_.begin());}
            return "{\"schema\":1,\"available\":true,\"id\":"+std::to_string(s->id)+",\"bytes\":"+std::to_string(s->json.size())+",\"page_bytes\":2048}";
        }
        if(verb=="READ"){
            std::uint64_t id{};std::size_t offset{};
            if(!(in>>id>>offset) || in>>extra)return Error("expected READ id offset");
            const auto found=retained_.find(id);if(found==retained_.end())return Error("snapshot expired; OPEN again");
            const auto& text=found->second->json;if(offset>text.size())return Error("offset outside snapshot");
            const auto bytes=std::min<std::size_t>(2048,text.size()-offset),end=offset+bytes;
            return "{\"schema\":1,\"id\":"+std::to_string(id)+",\"offset\":"+std::to_string(offset)+",\"next\":"+(end==text.size()?"-1":std::to_string(end))+
                   ",\"encoding\":\"base64\",\"data\":\""+Base64(std::string_view(text).substr(offset,bytes))+"\"}";
        }
        return Error("expected META, ERROR, OPEN or READ");
    }
private:
    struct Snapshot{std::uint64_t id;std::string json;};
    std::mutex mutex_;std::uint64_t next_{};
    std::map<std::string,std::shared_ptr<const Snapshot>> latest_;
    std::map<std::uint64_t,std::shared_ptr<const Snapshot>> retained_;
    std::vector<std::uint64_t> open_order_;
    static bool Channel(std::string_view name){return name=="status" || name=="error" || name=="capture" || name=="actor_pose" || name=="loading" ||
        name=="debug_playback" || name=="debug_receipt" || name=="debug_frame" || name=="debug_rejected" || name=="debug_live" || name=="save_load" || name=="save_load_hold" ||
        name=="effect_clock" || name=="dialog_hold" || name=="gpu_presentation" || name=="gpu_presentation_trace" || name=="crt_seed";}
    static std::string Error(const char* text){return "{\"error\":"+JsonText(text)+'}';}
    static std::string Base64(std::string_view bytes){
        constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";std::string out;
        for(std::size_t i=0;i<bytes.size();i+=3){const auto left=bytes.size()-i;const auto word=(unsigned(static_cast<unsigned char>(bytes[i]))<<16)|
            (left>1?unsigned(static_cast<unsigned char>(bytes[i+1]))<<8:0)|(left>2?unsigned(static_cast<unsigned char>(bytes[i+2])):0);
            out+=alphabet[(word>>18)&63];out+=alphabet[(word>>12)&63];out+=left>1?alphabet[(word>>6)&63]:'=';out+=left>2?alphabet[word&63]:'=';}
        return out;
    }
};
inline DiagnosticSnapshots diagnostic_snapshots;
}
