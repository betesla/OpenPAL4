#include "core/characters/actor_playback.h"
#include "core/scene/arena_source.h"
#include "core/session/game_session.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace pal4::portable;

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::uint64_t Counter(std::string_view report,std::string_view name) {
    const std::string key="\""+std::string(name)+"\":";
    const auto at=report.find(key);Check(at!=std::string_view::npos,"missing actor AMF cache counter");
    const auto start=at+key.size();auto end=start;
    while(end<report.size() && report[end]>='0' && report[end]<='9')++end;
    Check(end>start,"invalid actor AMF cache counter");
    return std::stoull(std::string(report.substr(start,end-start)));
}
std::string Report(const OriginalActionMetadataCache& cache) {
    std::ostringstream output;cache.WriteReport(output);return output.str();
}
void ExerciseBounds() {
    OriginalActionMetadataCache cache;unsigned reads{};
    for(unsigned i=0;i<OriginalActionMetadataCache::entry_limit;++i){
        const auto member="fixture\\A"+std::to_string(i)+".amf";
        const auto bytes=cache.Read(member,[&]{++reads;return std::optional(std::vector<std::uint8_t>(2048,static_cast<std::uint8_t>(i)));});
        Check(bytes && bytes->size()==2048,"fixture AMF was not loaded");
    }
    Check(reads==OriginalActionMetadataCache::entry_limit,"fixture AMF source read count mismatch");
    (void)cache.Read("fixture\\A0.amf",[&]()->std::optional<std::vector<std::uint8_t>>{throw std::runtime_error("LRU hit re-read source");});
    (void)cache.Read("fixture\\A256.amf",[&]{++reads;return std::optional(std::vector<std::uint8_t>{7});});
    Check(Counter(Report(cache),"entries")==OriginalActionMetadataCache::entry_limit &&
          Counter(Report(cache),"bytes")==OriginalActionMetadataCache::byte_limit-2048+1 &&
          Counter(Report(cache),"evictions")==1,"actor AMF cache exceeded its byte or entry bound");
    (void)cache.Read("fixture\\A0.amf",[&]()->std::optional<std::vector<std::uint8_t>>{throw std::runtime_error("recent LRU entry was evicted");});
    (void)cache.Read("fixture\\A1.amf",[&]{++reads;return std::optional(std::vector<std::uint8_t>(2048,1));});
    Check(reads==258 && Counter(Report(cache),"evictions")==2,"actor AMF LRU order mismatch");

    for(unsigned i=0;i<2;++i){
        const auto missing=cache.Read("fixture\\missing.amf",[]{return std::optional<std::vector<std::uint8_t>>{};});
        Check(!missing,"missing AMF request returned bytes");
    }
    Check(Counter(Report(cache),"hits")==2 && Counter(Report(cache),"misses")==260,
          "missing AMF request was cached as a successful hit");
    const auto before=reads;
    for(unsigned i=0;i<2;++i)(void)cache.Read("fixture\\large.amf",[&]{++reads;return std::optional(std::vector<std::uint8_t>(OriginalActionMetadataCache::byte_limit+1));});
    Check(reads==before+2,"oversized AMF payload was retained in the bounded memo");
    unsigned amd_reads{};
    for(unsigned i=0;i<2;++i)(void)cache.Read("fixture\\C02.amd",[&]{++amd_reads;return std::optional(std::vector<std::uint8_t>{1});});
    Check(amd_reads==2,"non-AMF member was included in the metadata memo");
    cache.Clear();Check(Counter(Report(cache),"entries")==0 && Counter(Report(cache),"bytes")==0 &&
        Counter(Report(cache),"hits")==0 && Counter(Report(cache),"source_reads")==0,
        "actor AMF cache clear did not reset its retained state");
}
}

int main(int argc,char** argv) {
    try {
        if(argc!=2)throw std::runtime_error("usage: actor_action_metadata_cache_tests GAME_DATA");
        ExerciseBounds();
        const std::filesystem::path game_data(argv[1]);
        ChapterHost host;host.game_data=game_data.string();
        const std::string c02="101\\C02.amf",c03="101\\C03.amf";
        const auto original_c02=ReadActorMember(host,c02);Check(original_c02 && !original_c02->empty(),"original C02 AMF is missing");
        const auto cached_c02=ReadActorMember(host,c02);Check(cached_c02 && *cached_c02==*original_c02,"cached C02 AMF bytes changed");

        ArenaSource source(game_data);
        auto actor=source.ReadOriginalActorResource("gamedata\\PALActor\\101\\","101",{},true);
        Check(actor.clip_loader && !actor.clips.empty(),"original actor action resource was not lazy-loaded");
        std::ifstream direct_stream(ResolveOriginalPath(game_data/"palactor.cpk"),std::ios::binary);
        PackageReader direct_package(direct_stream);unsigned direct_reads{};
        ActorPlayback cached_playback(actor,"101",[&](std::string_view name){return ReadActorMember(host,name);});
        ActorPlayback direct_playback(actor,"101",[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{
            if(!direct_package.Find(name))return {};++direct_reads;return direct_package.Read(name);
        });
        for(const auto* action:{"C02","C03","C02","C03"}){
            Check(cached_playback.Select(action) && direct_playback.Select(action),"original player action selection failed");
            cached_playback.Advance(.01f);direct_playback.Advance(.01f);
            std::ostringstream cached_report,direct_report;
            cached_playback.WriteReport(cached_report);direct_playback.WriteReport(direct_report);
            Check(cached_report.str()==direct_report.str(),"cached AMF changed parsed action events or playback state");
        }
        const auto original_c03=ReadActorMember(host,c03);Check(original_c03 && !original_c03->empty(),"original C03 AMF is missing");
        const auto cached_c03=ReadActorMember(host,c03);Check(cached_c03 && *cached_c03==*original_c03,"cached C03 AMF bytes changed");
        Check(direct_reads==4,"direct playback did not exercise repeated C02/C03 source reads");
        Check(Counter(Report(host.actor_action_metadata),"source_reads")==2 &&
              Counter(Report(host.actor_action_metadata),"hits")>=5,
              "host AMF cache did not remove repeated source reads");

        const auto before_missing=Report(host.actor_action_metadata);
        for(unsigned i=0;i<2;++i)Check(!ReadActorMember(host,"101\\__missing_action_cache_test__.amf"),
            "missing AMF resource returned a cached value");
        const auto after_missing=Report(host.actor_action_metadata);
        Check(Counter(after_missing,"hits")==Counter(before_missing,"hits") &&
              Counter(after_missing,"source_reads")==Counter(before_missing,"source_reads") &&
              Counter(after_missing,"misses")==Counter(before_missing,"misses")+2,
              "missing AMF request was retained or hidden");

        StopGame(host);
        Check(!host.actor_package && Counter(Report(host.actor_action_metadata),"entries")==0,
              "StopGame did not release actor package metadata");
        const auto reopened=ReadActorMember(host,c02);
        Check(reopened && *reopened==*original_c02 && Counter(Report(host.actor_action_metadata),"source_reads")==1,
              "actor package reopen did not reread the original AMF bytes");
        StopGame(host);
        std::cout<<"original C02/C03 AMF operation, bounded LRU and StopGame release passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}
