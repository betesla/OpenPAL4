#include "core/effects/effect_playback.h"
#include "core/effects/effect_clump.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool b,const char* message){if(!b)throw std::runtime_error(message);}
struct Random final:ParticleRandom{std::mt19937 r;unsigned Time()override{return 1234;}void Seed(unsigned v)override{r.seed(v);}int Next15()override{return int(r()&32767);}};
}
int main(int argc,char** argv)try{
 Check(argc==2,"usage: om03-original ORIGINAL-gamedata");
 std::ifstream input(ResolveOriginalPath(std::filesystem::path(argv[1])/"effect.cpk"),std::ios::binary);Check(bool(input),"effect archive missing");PackageReader package(input);
 const EffectMemberReader read=[&](auto name)->std::optional<std::vector<std::uint8_t>>{return package.ReadIfPresent(name);};EffectDocuments documents(read);EffectTextures textures(read);Random random;ParticleCounts particles;EffectObjectCounts objects;
 EffectPlayback effects([&](auto name){return ReadEffectPlan(*documents.Load(name));},textures,random,particles,objects);
 auto issue=effects.SupportIssue("OM03");if(!issue.empty())throw std::runtime_error(issue);
 auto handle=effects.CreateAt("OM03",{0,0,0},1,false);Check(effects.Contains(handle),"OM03 start failed");
 std::vector<Matrix> first,last;unsigned observed{};
 for(unsigned frame=0;frame<120&&effects.Contains(handle);++frame){effects.Advance(1.f/60.f);effects.Visit([&](unsigned,const EffectDialog& d){const auto& s=d.Sequence();for(std::size_t i=0;i<s.ObjectCount();++i)if(const auto* c=s.Clump(i);c&&!c->Frames().empty()){if(first.empty())first=c->Frames();last=c->Frames();++observed;}});}
 Check(observed>1&&!first.empty()&&last!=first,"OM03 animation did not advance");effects.Clear();
 std::cout<<"OM03 original animated ClumpObject frames observed="<<observed<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
