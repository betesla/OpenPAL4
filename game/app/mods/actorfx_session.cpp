#include "app/mods/actorfx_session.h"
#include "app/mods/p0_bridge.h"
#include "app/mods/dev_provider.h"
#include <algorithm>
#include "core/mods/actorfx_context.h"
#include "core/mods/cpvk.h"
#include "core/base/data_sha256.h"
#include "core/characters/actor_dff_source.h"
#include "render/skin_material.h"
#include "render/skin_map.h"
#include <rw.h>
#include <cstdio>
#include <chrono>
#include "render/actor_cost.h"
#include <ostream>
#include <map>
#include <memory>
#include <stdexcept>

namespace pal4::mods {
namespace {
using namespace pal4::portable;
using namespace pal4::portable::actorfx;
using Json=nlohmann::json;
struct MaterialEntry {
    portable::skin::Material value;std::string map,zones,detail;
    std::shared_ptr<rw::Texture> mapTexture,zonesTexture,detailTexture;
    bool loaded{};
};
struct Entry {std::string hash;std::unique_ptr<Bank> bank;std::map<std::string,MaterialEntry> materials;};
thread_local std::vector<Entry> entries;
struct FxCounters {std::uint64_t calls{},panelHits{},deformed{},materialCalls{},materialHits{},deformSamples{},deformNs{},materialSamples{},materialNs{};};
struct SampleTime {
    using Clock=std::chrono::steady_clock;
    std::uint64_t& count;std::uint64_t& nanos;bool enabled;Clock::time_point start;
    SampleTime(std::uint64_t& c,std::uint64_t& n,bool on) noexcept:count(c),nanos(n),enabled(on),start(on?Clock::now():Clock::time_point{}){}
    ~SampleTime(){if(enabled){++count;nanos+=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();}}
};
thread_local FxCounters fxCounters;
void reportFx() noexcept {
    std::uint64_t samples=0,cache=0,unmatched=0,pages=0,decodes=0,same=0;
    for(const auto& e:entries){const auto& s=e.bank->stats;samples+=s.samples;cache+=s.poseCacheHits;
        unmatched+=s.unmatched;pages+=s.pageLoads;decodes+=s.frameDecodes;same+=s.sameFrameCopies;}
    if(!fxCounters.calls && !fxCounters.materialCalls)return;
    actorcost::line("actorfx-perf calls=%llu panels=%llu deformed=%llu materialLookups=%llu materialHits=%llu samples=%llu poseCache=%llu unmatched=%llu pageLoads=%llu frameDecodes=%llu sameFrame=%llu deformSamples=%llu deformNs=%llu materialSamples=%llu materialNs=%llu\n",
        (unsigned long long)fxCounters.calls,(unsigned long long)fxCounters.panelHits,(unsigned long long)fxCounters.deformed,
        (unsigned long long)fxCounters.materialCalls,(unsigned long long)fxCounters.materialHits,(unsigned long long)samples,
        (unsigned long long)cache,(unsigned long long)unmatched,(unsigned long long)pages,(unsigned long long)decodes,(unsigned long long)same,
        (unsigned long long)fxCounters.deformSamples,(unsigned long long)fxCounters.deformNs,
        (unsigned long long)fxCounters.materialSamples,(unsigned long long)fxCounters.materialNs);
    Bank::Stats total{};
    for(const auto& entry:entries){
        const auto& v=entry.bank->stats;
        total.frameHits+=v.frameHits;total.pageHits+=v.pageHits;
        total.readNs+=v.readNs;total.inflateNs+=v.inflateNs;total.decodeNs+=v.decodeNs;
        total.searchSamples+=v.searchSamples;total.searchNs+=v.searchNs;total.compressedBytes+=v.compressedBytes;
    }
    actorcost::line("actorfx-cache calls=%llu loads=%llu inflatesAvoided=%llu decodes=%llu decodeHits=%llu bytes=%llu readNs=%llu inflateNs=%llu decodeNs=%llu searchSamples=%llu searchNs=%llu\n",
        (unsigned long long)fxCounters.calls,(unsigned long long)pages,(unsigned long long)total.pageHits,
        (unsigned long long)decodes,(unsigned long long)total.frameHits,(unsigned long long)total.compressedBytes,
        (unsigned long long)total.readNs,(unsigned long long)total.inflateNs,(unsigned long long)total.decodeNs,
        (unsigned long long)total.searchSamples,(unsigned long long)total.searchNs);
}
thread_local std::map<std::string,std::shared_ptr<rw::Texture>> textureCache;
thread_local std::map<std::weak_ptr<const ActorDffSource>,std::string,std::owner_less<>> digests;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
Json jsonResource(const std::string& path){auto f=gameResources.open(path);require(bool(f),"actorfx resource missing");const auto bytes=f.bytes(131072);return Json::parse(bytes);}
std::string digest(const std::shared_ptr<const ActorDffSource>& source){
    auto found=digests.find(source);if(found!=digests.end())return found->second;
    for(auto it=digests.begin();it!=digests.end();)if(it->first.expired())it=digests.erase(it);else ++it;
    integrity::DataSha256 h;h.Update(source->bytes.data(),source->bytes.size());auto result=h.Finish();digests.emplace(source,result);return result;
}
bool wants(const Context& context)noexcept{
    try{if(!context.source)return false;const auto hash=digest(context.source);
        for(const auto& entry:entries)if(entry.hash==hash)return true;
    }catch(const std::exception& e){std::fprintf(stderr,"actorfx identity rejected: %s\n",e.what());}
    return false;
}
std::shared_ptr<rw::Texture> loadMap(const std::string& path){
    if(path.empty())return {};
    if(const auto it=textureCache.find(path);it!=textureCache.end())return it->second;
    auto file=gameResources.open(path);if(!file)return {};auto bytes=file.bytes(128u<<20);
#ifdef __ANDROID__
    constexpr unsigned maxEdge=1024;
#else
    constexpr unsigned maxEdge=4096;
#endif
    auto value=portable::skin::load(std::as_bytes(std::span(bytes)),maxEdge);
    textureCache.emplace(path,value);return value;
}
const portable::skin::Material* material(const rw::Texture* texture)noexcept{
    ++fxCounters.materialCalls;
    SampleTime timer(fxCounters.materialSamples,fxCounters.materialNs,fxCounters.materialCalls%64==0);
    try{
        if(!texture || !portable::actorfx::current || !portable::actorfx::current->source)return nullptr;
        auto hash=digest(portable::actorfx::current->source);std::string name(texture->name);
        for(char& c:name)if(c>='A'&&c<='Z')c+=32;
        for(auto& e:entries)if(e.hash==hash){
            auto it=e.materials.find(name);if(it==e.materials.end())return nullptr;auto& m=it->second;
            if(!m.loaded){m.loaded=true;m.mapTexture=loadMap(m.map);m.zonesTexture=loadMap(m.zones);m.detailTexture=loadMap(m.detail);
                m.value.map=m.mapTexture.get();m.value.zones=m.zonesTexture.get();m.value.detail=m.detailTexture.get();}
            if(m.value.map){++fxCounters.materialHits;return &m.value;}
            return nullptr;
        }
    }catch(const std::exception& e){std::fprintf(stderr,"actorfx material rejected: %s\n",e.what());}
    return nullptr;
}
bool mayDeform(const Context& context,const char* texture,std::size_t count)noexcept{
    if(fxCounters.calls && (fxCounters.calls==256 || fxCounters.calls%1024==0))reportFx();
    ++fxCounters.calls;
    try{
        if(!context.source || !context.instance || !texture)return false;
        const auto hash=digest(context.source);
        for(const auto& entry:entries)if(entry.hash==hash)return entry.bank->hasPanel(texture,count);
        return false;
    }catch(...){return true;} // leave validation to the original adapter
}
bool deform(const Context& context,const char* texture,std::span<const std::array<float,4>> matrices,
            std::span<std::array<float,3>> vertices)noexcept{
    SampleTime timer(fxCounters.deformSamples,fxCounters.deformNs,fxCounters.panelHits%8==0);
    try{
        if(!context.source||!context.instance||!texture||matrices.empty()||matrices.size()%3)return false;
        const auto hash=digest(context.source);
        for(auto& entry:entries)if(entry.hash==hash){
            // Most atomics are body/face/other materials. They cannot match
            // a cloth cache panel: do not copy a complete palette for them.
            if(!entry.bank->hasPanel(texture,vertices.size()))return false;
            ++fxCounters.panelHits;
            Pose pose;pose.bones.resize(matrices.size()/3);
            for(std::size_t i=0;i<pose.bones.size();++i)for(unsigned row=0;row<3;++row)
                std::copy(matrices[i*3+row].begin(),matrices[i*3+row].end(),pose.bones[i].begin()+row*4);
            std::vector<std::array<float,3>> changed;
            if(!entry.bank->apply(pose,texture,vertices.size(),changed))return false;
            std::copy(changed.begin(),changed.end(),vertices.begin());++fxCounters.deformed;return true;
        }
    }catch(const std::exception& e){std::fprintf(stderr,"actorfx deformation rejected: %s\n",e.what());}
    return false;
}
}
static void ClearActorFx()noexcept{actorcost::active=false;actorcost::sample={};reportFx();fxCounters={};portable::actorfx::candidate=nullptr;portable::actorfx::apply=nullptr;portable::actorfx::want=nullptr;portable::skin::lookup=nullptr;entries.clear();textureCache.clear();digests.clear();}
static void RefreshActorFx(){
    const auto selected=SelectedContent("rules/actorfx/");
    if(selected.empty()){
        ClearActorFx();
        // Also sample ordinary replacement meshes. Inspect keys, not the
        // binary content: enumerating actor payloads would read the whole set.
        try{
            const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
            if(status.value("active",false)){
                const auto& resources=status.at("lock").at("resources");
                for(auto it=resources.begin();it!=resources.end();++it)
                    if(it.key().starts_with("actors/") || it.key().starts_with("rules/locomotion/")){
                        actorcost::active=true;break;
                    }
            }
        }catch(const std::exception&){/* optional diagnostics only */}
        return;
    }
    const auto status=Json::parse(DevRequest(R"({"op":"status"})"));const auto& lock=status.at("lock");
    std::vector<Entry> next;
    ResourceRegistry::ReadScope scope(gameResources);
    for(const auto& [key,content]:selected){
        const auto spec=Json::parse(content.text);require(spec.at("schema")==1,"actorfx schema");
        const auto body=spec.at("bodyResource").get<std::string>();const auto bodyOwner=spec.at("bodyOwner").get<std::string>();
        const auto charPath=spec.at("character").get<std::string>();const auto outfitPath=spec.at("outfit").get<std::string>();const auto cachePath=spec.at("cache").get<std::string>();
        const auto coreOwner=spec.at("coreOwner").get<std::string>();
        const auto& resources=lock.at("resources");
        require(resources.value(key,std::string{})==content.package && resources.value(body,std::string{})==bodyOwner &&
                resources.value("stream/"+charPath,std::string{})==coreOwner &&
                resources.value("stream/"+outfitPath,std::string{})==content.package &&
                resources.value("stream/"+cachePath,std::string{})==content.package,"actorfx owner mismatch");
        auto bank=std::make_unique<Bank>();bank->load(jsonResource(charPath),jsonResource(outfitPath),gameResources.open(cachePath));
        const auto expected=spec.at("bodySha256").get<std::string>();
        require(expected.size()==64&&expected.find_first_not_of("0123456789abcdef")==expected.npos&&bank->actor==spec.at("actor").get<std::string>(),"actorfx identity");
        for(const auto& previous:next)require(previous.hash!=expected,"actorfx duplicate model");
        Entry entry{expected,std::move(bank),{}};
        const auto skinOwner=spec.value("skinOwner",std::string{});
        const auto coreSkinOwner=spec.value("skinCoreOwner",skinOwner);
        const auto wearSkinOwner=spec.value("skinWearOwner",skinOwner);
        const auto skinProfile=spec.value("skinProfile",std::string{});
        if(!coreSkinOwner.empty() && !wearSkinOwner.empty() && !skinProfile.empty() && resources.value("stream/"+skinProfile,std::string{})==wearSkinOwner){
            auto checkedMap=[&](const std::string& base,const std::string& name,const std::string& owner){
                if(name.empty())return std::string{};
                const auto path=base+name;
                require(resources.value("stream/"+path,std::string{})==owner,"actorfx skin map owner mismatch");
                return path;
            };
            const auto coreBase=spec.at("skinCoreBase").get<std::string>();
            const auto wearBase=spec.at("skinWearBase").get<std::string>();
            const auto surfaceField=spec.at("surfaceField").get<std::string>();
            const auto profile=jsonResource(skinProfile);
            for(const auto& authored:profile.at("profiles")){
                if(authored.value("actor",std::string{})!=entry.bank->actor)continue;
                for(const auto& fabric:authored.at("fabrics")){
                    const auto name=fabric.at("texture").get<std::string>();
                    const auto overlay=fabric.value("overlay",std::string{});
                    if(!overlay.empty()&&overlay!="cornea"&&overlay!="fiber")continue;
                    MaterialEntry m;m.value.kind=overlay=="cornea"?portable::skin::Material::eye:
                                                  overlay=="fiber"?portable::skin::Material::hair:portable::skin::Material::cloth;
                    m.value.roughness=fabric.value("roughness",.46f);m.value.metallic=fabric.value("metallic",0.f);
                    m.value.sheen=fabric.value("sheen",.25f);m.value.normal=fabric.value("normal",.62f);
                    m.value.nacre=fabric.value("nacre",0.f);m.value.gilt=fabric.value("gilt",0.f);
                    m.value.coat=fabric.value("coat",0.f);m.value.studio=fabric.value("studio",1.f);
                    m.value.knit=fabric.value("knit",0.f);m.value.density=fabric.value("density",1.f);
                    m.map=checkedMap(wearBase,fabric.value("map",std::string{}),wearSkinOwner);
                    m.zones=checkedMap(wearBase,fabric.value("zones",std::string{}),wearSkinOwner);
                    if(!m.map.empty())require(entry.materials.emplace(name,std::move(m)).second,"actorfx duplicate material");
                }
            }
            const auto ch=jsonResource(charPath);const auto& materials=ch.at("material");
            if(materials.contains(surfaceField))for(const auto& [name,map]:materials.at(surfaceField).items()){
                MaterialEntry m;m.value.kind=portable::skin::Material::skin;
                m.map=checkedMap(coreBase,map.get<std::string>(),coreSkinOwner);
                require(entry.materials.emplace(name,std::move(m)).second,"actorfx duplicate skin surface");
            }
        }
        next.push_back(std::move(entry));
    }
    for(auto& entry:next)entry.bank->budget((16u<<20)/next.size());
    actorcost::sample={};actorcost::active=!next.empty();
    portable::actorfx::candidate=next.empty()?nullptr:&mayDeform;
    reportFx();fxCounters={};entries=std::move(next);textureCache.clear();digests.clear();portable::actorfx::apply=entries.empty()?nullptr:&deform;portable::actorfx::want=entries.empty()?nullptr:&wants;portable::skin::lookup=entries.empty()?nullptr:&material;
}

ActorFxSession::ActorFxSession(std::ostream& trace)
    : trace_(trace), revision_(contentRevision) {
    RefreshActorFx();
}

ActorFxSession::~ActorFxSession() { ClearActorFx(); }

void ActorFxSession::Sync() {
    if (revision_ == contentRevision) return;
    revision_ = contentRevision;
    try {
        RefreshActorFx();
    } catch (const std::exception& error) {
        // Previous textures refer to a different mount. Fail closed until the
        // next revision (including a rollback) rather than mix generations.
        ClearActorFx();
        trace_ << "actorfx reload rejected: " << error.what() << std::endl;
    }
}
}
