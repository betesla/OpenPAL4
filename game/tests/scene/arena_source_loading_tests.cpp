#include "core/scene/arena_source.h"
#include "actor_texture_fixture.h"
#include "core/characters/actor_dff_source.h"
#include "core/characters/original_animation.h"
#include "core/resources/package.h"
#include "core/resources/texture_blocks.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace pal4::portable;

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::uint64_t Counter(std::string_view report,std::string_view name) {
    const std::string key="\""+std::string(name)+"\":";
    const auto at=report.find(key);Check(at!=std::string_view::npos,"missing animation catalog counter");
    const auto start=at+key.size();auto end=start;
    while(end<report.size() && report[end]>='0' && report[end]<='9')++end;
    Check(end>start,"invalid animation catalog counter");
    return std::stoull(std::string(report.substr(start,end-start)));
}
std::size_t CountText(std::string_view text,std::string_view needle) {
    std::size_t count=0,offset=0;
    while((offset=text.find(needle,offset))!=std::string_view::npos){++count;offset+=needle.size();}
    return count;
}
bool SameTexture(const Texture& a,const Texture& b) {
    if(a.width!=b.width || a.height!=b.height || a.rgba!=b.rgba || a.alpha!=b.alpha ||
       a.filter!=b.filter || a.address!=b.address || bool(a.blocks)!=bool(b.blocks))return false;
    return !a.blocks || (a.blocks->compression==b.blocks->compression && a.blocks->levels==b.blocks->levels);
}
bool SameTextures(const std::vector<Texture>& a,const std::vector<Texture>& b) {
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i)if(!SameTexture(a[i],b[i]))return false;
    return true;
}

template<class F> std::uint64_t TimeUs(F&& action) {
    const auto start=std::chrono::steady_clock::now();action();
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now()-start).count());
}
template<class F> std::uint64_t MedianUs(F&& action,unsigned repeats) {
    std::vector<std::uint64_t> samples;samples.reserve(repeats);
    for(unsigned i=0;i<repeats;++i)samples.push_back(TimeUs(action));
    std::sort(samples.begin(),samples.end());return samples[samples.size()/2];
}
OriginalSceneArchivePresence DirectSceneArchivePresence(const std::filesystem::path& game_data,
    std::string_view world,std::string_view scene) {
    std::string lower(world);for(auto& c:lower)if(c>='A' && c<='Z')c=static_cast<char>(c-'A'+'a');
    std::ifstream scene_input(game_data/"scenedata.cpk",std::ios::binary);
    std::ifstream world_input(game_data/"PALWorld"/(lower+".cpk"),std::ios::binary);
    Check(bool(scene_input)&&bool(world_input),"cannot open original scene/world packages");
    PackageReader scenes(scene_input),worlds(world_input);
    const auto base=std::string(world)+"\\"+std::string(scene)+"\\";
    const bool floor=bool(scenes.Find(base+std::string(scene)+"_floor.dff"));
    const bool bsp=bool(worlds.Find(std::string(scene)+"\\"+std::string(scene)+".bsp"));
    Check(floor&&bsp,"original floor/world package member is missing");
    return {bool(scenes.Find(base+std::string(scene)+"_intri.dff")),
            bool(scenes.Find(base+"MiniMap.df")),bool(worlds.Find(std::string(scene)+"\\MiniMap.df"))};
}
int RunScenePresence(const std::filesystem::path& game_data,std::string_view world,std::string_view scene) {
    ArenaSource source(game_data);
    (void)source.ReadOriginalCollision(world,scene);
    (void)source.ReadOriginalWorld(world,scene);
    const auto direct=DirectSceneArchivePresence(game_data,world,scene);
    const auto actual=source.ReadOriginalSceneArchivePresence(world,scene);
    Check(actual.intri_collision==direct.intri_collision&&actual.scene_minimap==direct.scene_minimap&&
          actual.world_minimap==direct.world_minimap,"cached archive presence differs from direct package readers");
    std::ostringstream before;source.WriteReport(before);
    const auto direct_us=MedianUs([&]{(void)DirectSceneArchivePresence(game_data,world,scene);},7);
    const auto cached_us=MedianUs([&]{(void)source.ReadOriginalSceneArchivePresence(world,scene);},31);
    std::ostringstream after;source.WriteReport(after);
    Check(before.str()==after.str(),"archive presence query read or decoded package members");
    std::cout<<"world="<<world<<" scene="<<scene<<" direct_constructor_find_median_us="<<direct_us
             <<" cached_find_median_us="<<cached_us<<" intri="<<actual.intri_collision
             <<" scene_minimap="<<actual.scene_minimap<<" world_minimap="<<actual.world_minimap<<'\n';
    return 0;
}
}

int main(int argc,char** argv) {
    try {
        if(argc==5 && std::string_view(argv[1])=="--actor-textures")
            return actor_fixture::Run(argv[2],argv[3],argv[4]);
        if(argc==3 && std::string_view(argv[1])=="--actor-495-texture") {
            ArenaSource source{std::filesystem::path(argv[2])};
            constexpr auto directory="gamedata\\PALActor\\495\\";
            Check(!source.TryReadOriginalTexture(directory,"Map #36"),"495 missing image is unexpectedly present");
            Check(bool(source.TryReadOriginalTexture(directory,"zjsi8")),"495 shipped texture missing");
            const auto actor=source.ReadOriginalActorResource(directory,"495",{},true);
            Check(actor.render_bindings.has_value(),"495 original bindings missing");
            const auto& bindings=*actor.render_bindings;bool missing_draw=false,present_draw=false;
            for(std::size_t i=0;i<bindings.draws.size();++i){
                const auto& binding=bindings.draws[i];const auto& atomic=bindings.atomics.at(binding.atomic);
                const auto& draw=actor.mesh.draws.at(i);
                if(atomic.geometry==3 && binding.material_slot==1){
                    const bool white=std::ranges::all_of(draw.color,[](float component){return component==1.0f;});
                    Check(draw.diffuse==-1 && draw.count==48 && white,"495 original missing texture material lost geometry or color");
                    missing_draw=true;
                }
                present_draw|=draw.diffuse>=0;
            }
            Check(missing_draw&&present_draw,"495 missing/present material distinction lost");
            std::cout<<"495 missing original texture retains white 16-triangle material; other textures are bound\n";return 0;
        }
        if(argc==3 && std::string_view(argv[1])=="--q06jh-collision") {
            const std::filesystem::path data=argv[2];
            std::ifstream input(data/"scenedata.cpk",std::ios::binary);
            Check(bool(input),"original scene package unavailable");PackageReader package(input);
            Check(bool(package.Find("Q06\\Q06JH\\Q06JH_floor.dff")),"Q06JH original floor missing");
            Check(!package.Find("Q06\\Q06JH\\Q06JH_wall.dff"),"Q06JH wall absence no longer holds");
            for(const auto* member:{"Q06\\Q06JH\\Q06JH.evf","Q06\\Q06JH\\npcInfo.npc","Q06\\Q06JH\\GameObjs.gob"})
                Check(bool(package.Find(member)),"Q06JH own scene member missing");
            ArenaSource source(data);const auto mesh=source.ReadOriginalCollision("Q06","Q06JH");
            Check(!mesh.floor.empty()&&mesh.wall.empty(),"Q06JH collision did not preserve exact optional wall");
            const auto world=source.ReadOriginalWorld("Q06","Q06JH");
            Check(!world.vertices.empty(),"Q06JH original BSP is empty");
            bool rejected=false;try{(void)source.ReadOriginalCollision("Q06","Q06JH_missing");}catch(const std::exception&){rejected=true;}
            Check(rejected,"unknown missing collision pair was accepted");
            std::cout<<"Q06JH original floor and BSP retained; missing wall stays empty; unknown missing pair rejected\n";
            return 0;
        }
        if(argc==5 && std::string_view(argv[1])=="--scene-presence")
            return RunScenePresence(argv[2],argv[3],argv[4]);
        if(argc!=4 && argc!=5)throw std::runtime_error("usage: arena_source_loading_tests GAME_DATA ACTOR_DIRECTORY MODEL [VARIANT]");
        ArenaSource source{std::filesystem::path(argv[1])};
        const std::string directory=argv[2],model=argv[3];
        const std::string variant=argc==5?argv[4]:"";
        OriginalAnimationCatalog first,second,after_release;
        const auto first_us=TimeUs([&]{first=source.OpenOriginalAnimations(directory,model);});
        const auto cached_us=TimeUs([&]{second=source.OpenOriginalAnimations(directory,model);});
        Check(!first.names.empty(),"selected actor has no original animation catalog");
        Check(first.names==second.names,"cached catalog changed animation names or order");
        Check(first.store==second.store,
              "repeated original animation catalogs did not share their live clip store");

        std::ostringstream first_report;source.WriteReport(first_report);
        Check(first_report.str().find("\"animation_catalog_scans\":1")!=std::string::npos,
              "repeated catalog request did not reuse the exact-prefix result");
        Check(first_report.str().find("\"animation_catalog_cache_hits\":1")!=std::string::npos,
              "catalog cache hit counter mismatch");
        Check(first_report.str().find("\"animation_name_list_loads\":1")!=std::string::npos,
              "archive filename list was loaded more than once");
        const auto listed=Counter(first_report.str(),"animation_names_enumerated");
        const auto probes=Counter(first_report.str(),"animation_find_probes");
        Check(listed>0 && probes>0,"actual archive name traversal was not measured");

        Actor actor_first;
        const auto first_actor_us=TimeUs([&]{actor_first=source.ReadOriginalActorResource(directory,model,variant,true);});
        Check(!actor_first.mesh.textures.empty(),"selected original actor has no texture to exercise");
        std::ostringstream actor_first_report;source.WriteReport(actor_first_report);
        const auto hits_after_first=Counter(actor_first_report.str(),"original_texture_cache_hits");
        const auto misses_after_first=Counter(actor_first_report.str(),"original_texture_cache_misses");
        Actor actor_second;
        const auto repeated_actor_us=TimeUs([&]{actor_second=source.ReadOriginalActorResource(directory,model,variant,true);});
        std::shared_ptr<const AnimationClip> first_store_clip,second_store_clip;
        const auto first_decode_us=TimeUs([&]{first_store_clip=actor_first.clip_loader(actor_first.clips.front().name);});
        const auto repeated_decode_us=TimeUs([&]{second_store_clip=actor_second.clip_loader(actor_second.clips.front().name);});
        Check(first_store_clip==second_store_clip,
              "same-model actor resources did not share an active decoded animation");
        const auto first_clip=first.store->Get(first.names.front());
        const auto second_clip=second.store->Get(second.names.front());
        Check(first_clip==second_clip && first_clip==first_store_clip,
              "catalog and actor instances did not share the original decoded animation");
        Check(first_clip->original_bytes && second_clip->original_bytes &&
              *first_clip->original_bytes==*second_clip->original_bytes,
              "cached catalog changed the original animation bytes");
        Check(SameTextures(actor_first.mesh.textures,actor_second.mesh.textures),
              "texture memo changed decoded actor texture bytes or sampler flags");
        std::ostringstream actor_second_report;source.WriteReport(actor_second_report);
        std::ostringstream expected_read;
        expected_read<<"\"member\":"<<std::quoted(model+"\\"+actor_first.clips.front().name+".anm");
        Check(CountText(actor_second_report.str(),expected_read.str())==1,
              "same-model actor owners reread the decoded original ANM from CPK");
        Check(Counter(actor_second_report.str(),"original_texture_cache_hits")>hits_after_first,
              "repeated actor texture requests missed the decoded texture memo");
        Check(Counter(actor_second_report.str(),"original_texture_cache_bytes")<=16u*1024u*1024u &&
              Counter(actor_second_report.str(),"original_texture_cache_entries")<=128,
              "source texture memo exceeded its declared bounds");
        Check(Counter(actor_second_report.str(),"animation_store_cache_hits")>=3 &&
              Counter(actor_second_report.str(),"animation_store_cache_creations")==1,
              "same-package actor resources did not reuse their hierarchy-matched animation store");
        if(variant.empty() && actor_first.dff_source && !actor_first.dff_source->textures.empty()){
            const auto neutral=source.ReadOriginalTexture(directory,actor_first.dff_source->textures.front().name);
            const auto index=actor_first.dff_source->textures.front().texture;
            Check(index<actor_first.mesh.textures.size() && actor_first.mesh.textures[index].filter==TextureFilter::linear &&
                  neutral.filter==TextureFilter::trilinear && neutral.address==TextureAddress::repeat,
                  "actor sampler preparation contaminated the cached decoded texture");
        }

        const auto missing_name="__codex_missing_texture_20261110__";
        std::ostringstream before_missing_report;source.WriteReport(before_missing_report);
        const auto before_missing_hits=Counter(before_missing_report.str(),"original_texture_cache_hits");
        const auto before_missing_misses=Counter(before_missing_report.str(),"original_texture_cache_misses");
        for(unsigned attempt=0;attempt<2;++attempt){
            bool missing_rejected=false;
            try{(void)source.ReadOriginalTexture(directory,missing_name);}
            catch(const std::runtime_error&){missing_rejected=true;}
            Check(missing_rejected,"missing texture fallback unexpectedly resolved");
        }
        std::ostringstream missing_report;source.WriteReport(missing_report);
        Check(Counter(missing_report.str(),"original_texture_cache_hits")==before_missing_hits &&
              Counter(missing_report.str(),"original_texture_cache_misses")==before_missing_misses+2,
              "missing fallback was memoized as a texture hit");

        Check(source.ReleaseUnusedArchives()==0,"archive released while lazy catalogs still own it");
        first.store.reset();second.store.reset();actor_first.clip_loader={};actor_second.clip_loader={};
        Check(source.ReleaseUnusedArchives()==1,"archive was not released after its catalogs were destroyed");
        const auto reopened_us=TimeUs([&]{after_release=source.OpenOriginalAnimations(directory,model);});
        Check(first.names==after_release.names,"archive reopen changed animation names or order");
        Actor actor_after_release=source.ReadOriginalActorResource(directory,model,variant,true);
        Check(SameTextures(actor_after_release.mesh.textures,actor_first.mesh.textures),
              "archive release changed original texture bytes or flags");
        std::ostringstream texture_reopened_report;source.WriteReport(texture_reopened_report);
        Check(Counter(texture_reopened_report.str(),"original_texture_cache_insertions")>
              Counter(missing_report.str(),"original_texture_cache_insertions"),
              "archive reopen did not rebuild the decoded texture memo");
        Check(Counter(texture_reopened_report.str(),"original_texture_cache_bytes")<=16u*1024u*1024u &&
              Counter(texture_reopened_report.str(),"original_texture_cache_entries")<=128,
              "reopened source texture memo exceeded its declared bounds");

        std::ostringstream reopened_report;source.WriteReport(reopened_report);
        Check(reopened_report.str().find("\"animation_catalog_scans\":2")!=std::string::npos,
              "released archive did not rebuild its animation catalog");
        Check(reopened_report.str().find("\"animation_name_list_loads\":2")!=std::string::npos,
              "released archive did not rebuild its filename list");
        Check(Counter(reopened_report.str(),"animation_names_enumerated")==listed*2,
              "archive release did not invalidate the filename-list memo");
        Check(Counter(reopened_report.str(),"animation_find_probes")==probes*2,
              "archive release did not invalidate the animation-candidate memo");
        std::cout<<"animation_names="<<first.names.size()<<" first_us="<<first_us
                 <<" cached_us="<<cached_us<<" actor_first_us="<<first_actor_us
                 <<" actor_repeat_us="<<repeated_actor_us<<" anm_decode_us="<<first_decode_us
                 <<" anm_shared_lookup_us="<<repeated_decode_us<<" reopened_us="<<reopened_us<<'\n';
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}
