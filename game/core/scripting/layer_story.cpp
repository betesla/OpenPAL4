#include "core/scripting/layer_story.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <limits>
#include <map>
#include <stdexcept>

namespace pal4::portable {
namespace {
using Fields=std::map<std::string,std::string,std::less<>>;
void Require(bool valid,const char* message){
    if(!valid)throw std::invalid_argument(message);
}
std::string_view Take(std::string_view& text,char delimiter){
    const auto end=text.find(delimiter);
    auto part=text.substr(0,end);
    text=end==text.npos?std::string_view{}:text.substr(end+1);
    return part;
}
std::int32_t Number(std::string_view text){
    std::int32_t result{};
    const auto end=text.data()+text.size();
    const auto parsed=std::from_chars(text.data(),end,result);
    Require(parsed.ec==std::errc{} && parsed.ptr==end && result>0,"story: expected a positive integer");
    return result;
}
bool Id(std::string_view id){
    return !id.empty() && id.size()<=96 && id.front()!='.' && id.back()!='.' &&
        id.find("..")==id.npos && id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==id.npos;
}
bool ValidParty(const StoryBase& location){
    const auto& team=location.party;
    if(!Id(location.world) || !Id(location.room) || team.empty() || team.size()>16)return false;
    for(auto i=team.begin();i!=team.end();++i)
        if(*i<=0 || std::find(team.begin(),i,*i)!=i)return false;
    return std::find(team.begin(),team.end(),location.leader)!=team.end();
}
void CheckSpec(const StorySpec& spec){
    Require(Id(spec.package) && Id(spec.episode) && Id(spec.world) && Id(spec.room),"story: invalid story identity");
    Require(spec.story>0 && spec.story==spec.challenge.story && spec.monster>0 && ValidParty(spec.challenge),
            "story: invalid challenge");
    Require(spec.entry.starts_with("void ") && spec.entry.ends_with("()") && spec.entry.size()>7 &&
            Id(std::string_view(spec.entry).substr(5,spec.entry.size()-7)),"story: invalid declaration");
    Require(!spec.line.empty() && spec.line.size()<=4096 && spec.line.find_first_of("\r\n\0",0,3)==spec.line.npos &&
            (spec.voice.empty() || Id(spec.voice)),"story: invalid dialogue");
}
std::string Anchor(const StoryBase& location){
    auto text=location.world+"/"+location.room+" "+std::to_string(location.story)+" "+std::to_string(location.leader);
    for(const auto actor:location.party)text+=" "+std::to_string(actor);
    return text;
}
std::string Identity(const StorySpec& spec){
    return "pal4.story/1\n"+spec.package+"/"+spec.episode+"\n"+spec.world+"/"+spec.room+" "+
        std::to_string(spec.story)+" "+spec.entry+"\n"+Anchor(spec.challenge)+" "+std::to_string(spec.monster)+"\n";
}
std::uint64_t NewInstance(){
    // A reconstructed wait receives a new, process-local lease. Never
    // consume gameplay RNG or serialize an outstanding callback token.
    static std::atomic<std::uint64_t> next{
        static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count())};
    return ++next;
}
}

StorySpec ReadStorySpec(std::string_view text){
    Require(text.size()<=16384 && text.find('\0')==text.npos,"story: invalid source size or NUL");
    if(text.starts_with("\xef\xbb\xbf"))text.remove_prefix(3);
    Fields fields;
    while(!text.empty()){
        auto line=Take(text,'\n');
        if(line.ends_with('\r'))line.remove_suffix(1);
        if(line.empty() || line.starts_with('#'))continue;
        Require(line.find('=')!=line.npos && line.find('\r')==line.npos,"story: malformed property");
        const auto key=Take(line,'=');
        Require(Id(key) && fields.emplace(key,line).second,"story: invalid or duplicate key");
    }
    auto get=[&](std::string_view key){
        const auto it=fields.find(key);
        if(it==fields.end())throw std::invalid_argument("story: missing "+std::string(key));
        auto value=std::move(it->second);
        fields.erase(it);
        return value;
    };
    Require(get("format")=="1","story: unsupported format");
    StorySpec spec;
    spec.package=get("package");spec.episode=get("episode");
    spec.world=get("world");spec.room=get("room");spec.story=Number(get("story"));spec.entry=get("entry");
    spec.challenge.world=get("challengeWorld");spec.challenge.room=get("challengeRoom");spec.challenge.story=spec.story;
    const auto team=get("party");
    std::string_view remaining=team;
    Require(!remaining.ends_with(','),"story: invalid roster");
    while(!remaining.empty())spec.challenge.party.push_back(Number(Take(remaining,',')));
    spec.challenge.leader=Number(get("leader"));
    spec.monster=Number(get("monster"));spec.line=get("line");spec.voice=get("voice");
    Require(fields.empty(),"story: unknown field");
    CheckSpec(spec);
    return spec;
}

std::string_view StoryWaitName(StoryWait wait) noexcept{
    switch(wait){
    case StoryWait::loadRoom:return "loadRoom";
    case StoryWait::dialogue:return "dialogue";
    case StoryWait::battle:return "battle";
    case StoryWait::retry:return "retry";
    case StoryWait::reward:return "reward";
    case StoryWait::returnBase:return "returnBase";
    }
    return "unknown";
}

LayerStory::LayerStory(StorySpec spec,StoryBase base,std::uint64_t generation,std::span<const std::byte> saved):
    spec_(std::move(spec)),base_(std::move(base)),generation_(generation),instance_(NewInstance()){
    CheckSpec(spec_);
    Require(generation_ && instance_ && ValidParty(base_),"story: invalid host baseline");
    if(!saved.empty())Restore(saved);
}

std::string LayerStory::RewardKey() const {
    return spec_.package+"/"+spec_.episode+"/win";
}

bool LayerStory::Enter(std::string_view module,std::string_view entry,std::int32_t story){
    if(module!=spec_.world || entry!=spec_.entry || story!=spec_.story || base_.story!=story ||
       base_.world!=module || base_.room!=spec_.room)return false;
    if(pending_)throw std::logic_error("story: gate already owned");
    if(finished_){
        // An EVF re-entry before the base story advances cannot hand off twice.
        action_=ScriptEntryAction::cancel;
        return true;
    }
    Issue(reenter_==StoryWait::returnBase?StoryWait::returnBase:StoryWait::loadRoom);
    needs_resume_=false;
    return true;
}

void LayerStory::Issue(StoryWait wait){
    if(sequence_==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("story receipt exhausted");
    StoryRequest next;
    next.wait=wait;next.view=wait==StoryWait::returnBase?base_:spec_.challenge;
    next.generation=generation_;next.sequence=++sequence_;next.instance=instance_;
    if(wait==StoryWait::dialogue){next.line=spec_.line;next.voice=spec_.voice;}
    if(wait==StoryWait::battle)next.monster=spec_.monster;
    if(wait==StoryWait::reward)next.eventKey=RewardKey();
    pending_=std::move(next);
    action_=ScriptEntryAction::hold;
}

void LayerStory::Return(bool resume){
    resume_=resume;
    if(away_)Issue(StoryWait::returnBase);
    else {
        pending_.reset();
        action_=resume?ScriptEntryAction::resume:ScriptEntryAction::cancel;
        reenter_=StoryWait::dialogue;
    }
}

bool LayerStory::Complete(const StoryRequest& request,StoryResult result){
    if(!pending_ || *pending_!=request || native_line_)return false;
    // Only a successful load publishes the temporary view. Until the real
    // return succeeds keep the overlay and its original, independently valid base.
    switch(request.wait){
    case StoryWait::loadRoom:
        if(result==StoryResult::loaded){
            away_=true;
            Issue(reenter_);
            reenter_=StoryWait::dialogue;
        }else if(result==StoryResult::failed || result==StoryResult::cancel || result==StoryResult::skip)
            Return(result==StoryResult::skip);
        else return false;
        break;
    case StoryWait::dialogue:
        if(result==StoryResult::advance)Issue(StoryWait::battle);
        else if(result==StoryResult::skip || result==StoryResult::cancel || result==StoryResult::failed)
            Return(result==StoryResult::skip);
        else return false;
        break;
    case StoryWait::battle:
        if(result==StoryResult::won)Issue(StoryWait::reward);
        else if(result==StoryResult::lost)Issue(StoryWait::retry);
        else if(result==StoryResult::failed || result==StoryResult::cancel)Return(false);
        else return false;
        break;
    case StoryWait::retry:
        if(result==StoryResult::retry)Issue(StoryWait::battle);
        else if(result==StoryResult::skip || result==StoryResult::cancel)Return(result==StoryResult::skip);
        else return false;
        break;
    case StoryWait::reward:
        if(result==StoryResult::committed){
            committed_=true;
            Return(true);
        }else if(result==StoryResult::failed)Issue(StoryWait::reward); // same event key, fresh receipt
        else return false;
        break;
    case StoryWait::returnBase:
        if(result==StoryResult::failed)Issue(StoryWait::returnBase);
        else if(result==StoryResult::loaded){
            away_=false;
            Return(resume_);
        }else return false;
        break;
    }
    return true;
}

bool LayerStory::PresentDialogue(ScriptStack& stack){
    if(!pending_ || pending_->wait!=StoryWait::dialogue || native_line_)return false;
    native_line_=true;
    try{
        if(stack.PresentEntryDialogue(*this,spec_.line,spec_.voice))return true;
        native_line_=false;
        return false;
    }catch(...){
        native_line_=false;
        throw;
    }
}
void LayerStory::DialogueClosed(bool success){
    if(!native_line_ || !pending_ || pending_->wait!=StoryWait::dialogue)
        throw std::logic_error("story: wrong dialogue owner");
    native_line_=false;
    Complete(*pending_,success?StoryResult::advance:StoryResult::failed);
}
void LayerStory::Detached(bool handoff) noexcept {
    pending_.reset();
    if(handoff)finished_=true;
    native_line_=away_=false;
    action_=ScriptEntryAction::resume;
    reenter_=committed_ && !finished_?StoryWait::returnBase:StoryWait::dialogue;
    resume_=committed_;
    needs_resume_=committed_ && !finished_;
}

std::optional<std::vector<std::byte>> LayerStory::Save() const {
    // Serialize a declarative continuation only. Arena transfers, live battle
    // ownership and an unacknowledged reward transaction are not checkpoints.
    std::string node;
    if(finished_)node=committed_?"won":"skipped";
    else if(pending_){
        switch(pending_->wait){
        case StoryWait::dialogue:node="dialogue";break;
        case StoryWait::retry:node="retry";break;
        case StoryWait::returnBase:
            if(!committed_)return std::nullopt;
            node="returnBase";break;
        default:return std::nullopt;
        }
    }else if(committed_)node="returnBase";
    else if(resume_)return std::nullopt;
    else if(reenter_==StoryWait::retry)node="retry";
    else node=needs_resume_?"dialogue":"ready";
    const auto data=Identity(spec_)+Anchor(base_)+"\n"+node+"\n"+(committed_?RewardKey():"-")+"\n";
    const auto bytes=std::as_bytes(std::span(data));
    return std::vector<std::byte>(bytes.begin(),bytes.end());
}

void LayerStory::Restore(std::span<const std::byte> saved){
    Require(saved.size()<=4096,"story: checkpoint too large");
    std::string_view data(reinterpret_cast<const char*>(saved.data()),saved.size());
    const auto identity=Identity(spec_);
    Require(data.starts_with(identity),"story: package, schema or target changed");
    data.remove_prefix(identity.size());
    const auto anchor=Take(data,'\n');
    const auto node=Take(data,'\n');
    const bool won=node=="won" || node=="returnBase";
    Require(data==(won?RewardKey():"-")+"\n","story: invalid reward key or trailing payload");
    Require(node=="ready" || node=="dialogue" || node=="retry" || node=="returnBase" || node=="won" || node=="skipped",
            "story: unsupported continuation");
    Require(anchor==Anchor(base_),"story: baseline changed; retain this layer on its compatible branch");
    committed_=won;
    finished_=node=="won" || node=="skipped";
    needs_resume_=!finished_ && node!="ready";
    resume_=won;
    if(node=="retry")reenter_=StoryWait::retry;
    if(node=="returnBase")reenter_=StoryWait::returnBase;
}
} // namespace pal4::portable
