#include "render/actor_pose.h"
#include "core/mods/cpvk.h"
#include <stdexcept>
#include "core/mods/actorfx_contract.h"
using namespace pal4::portable;
using namespace pal4::portable::actorfx;
struct Memory final:ResourceMount {
 std::vector<std::uint8_t> bytes;
 bool lookup(const char*,std::uint64_t& n) const override{n=bytes.size();return true;}
 void read(const char*,std::uint64_t p,std::span<std::uint8_t> out) const override{std::copy_n(bytes.data()+p,out.size(),out.data());}
};
void put32(std::vector<std::uint8_t>& b,std::uint32_t x){for(int i=0;i<4;++i)b.push_back((x>>(8*i))&255);}
void putfloat(std::vector<std::uint8_t>& b,float x){std::uint32_t v;std::memcpy(&v,&x,4);put32(b,v);}
void check(bool v){if(!v)throw std::runtime_error("cpvk test failed");}
static void bindings(){
 using pal4::mods::actorfx::Bindings;
 Json spec={{"schema",1},{"bodyResource","actors/body"},{"bodyOwner","look"},
            {"bodySha256",std::string(64,'1')},{"coreOwner","core"},{"character","bone"},
            {"outfit","suit"},{"cache","poses"},{"skinOwner","look"},{"skinProfile","skin"}};
 Json lock={{"actors/body","look"},{"stream/bone","core"},{"stream/suit","look"},
            {"stream/poses","look"},{"stream/skin","look"}};
 Json caps={"vk.actorfx.cloth@1","vk.actorfx.skin@1"};
 Bindings bound;
 bound.add(lock,"look",caps,spec);
 auto rejected=[&](auto test){
     try{test();}catch(const std::invalid_argument&){return;}
     throw std::logic_error("accepted invalid actor binding");
 };
 rejected([&]{bound.add(lock,"look",caps,spec);});
 rejected([&]{Bindings{}.add(lock,"look",Json::array({"vk.actorfx.cloth@1"}),spec);});
 lock["stream/poses"]="unrelated";
 rejected([&]{Bindings{}.add(lock,"look",caps,spec);});
}
int main(){
 bindings();
 // The same render resource can be nested by a receiver/other draw. A
 // deferred command may carry a pose newer than the live sparse palette.
 {
    using namespace pal4::actorpose;
    int actor=0,other=0,mesh=0,shadow=0;
    std::array<Frame,3> current{},queued{};
    current[2][12]=3;queued[2][12]=19;
    std::array<std::uint32_t,2> order{0,2};
    check(!Binding::forAtomic(&mesh));
    Source outer(&actor,current);
    Binding directDraw(&actor,&mesh,order);
    check(Binding::forAtomic(&mesh)==&directDraw && directDraw.covers(2));
    check(!directDraw.covers(3) && !Binding::forAtomic(&shadow));
    {
        Source frozen(&actor,queued);
        Binding queuedDraw(&actor,&mesh,order);
        check(Binding::forAtomic(&mesh)==&queuedDraw && queuedDraw.at(1)[12]==19);
        {
            Binding unrelated(&other,&shadow,order);
            check(!Binding::forAtomic(&mesh) && !Binding::forAtomic(&shadow));
        }
        check(Binding::forAtomic(&mesh)==&queuedDraw);
        order[1]=3;check(!queuedDraw.covers(2));order[1]=2;
    }
    check(Binding::forAtomic(&mesh)==&directDraw && directDraw.at(1)[12]==3);
 }

 auto m=std::make_shared<Memory>();auto& bytes=m->bytes;const char* magic="CPVK0001";bytes.insert(bytes.end(),magic,magic+8);put32(bytes,2);put32(bytes,1);put32(bytes,1);
 for(int frame=0;frame<2;++frame)for(int i=0;i<12;++i)putfloat(bytes,i==0?float(frame):0.f);
 for(int i=0;i<16;++i)putfloat(bytes,i==8?1.f:0.f);
 // Two q10 frames: x = 1 and 2; y=z=0, delta-coded, transposed by component.
 const unsigned char page[]={120,156,99,96,97,96,97,96,128,0,0,0,92,0,9};
 put32(bytes,sizeof(page));bytes.insert(bytes.end(),page,page+sizeof(page));
 Json character={{"schema",1},{"actor","a"},{"rig","r"},{"bones",1}};
 Json outfit={{"schema",1},{"actor","a"},{"rig","r"},{"features",{0}},{"threshold",1.0},
   {"batches",Json::array({{{"texture","cloth"},{"vertices",1}}})},
   {"clips",Json::array({{{"name","C01"},{"frames",2},{"storage","q10"}}})}};
 Bank b;b.load(character,outfit,{m,"test",bytes.size()});check(b.hasPanel("cloth",1));check(!b.hasPanel("cloth",2));check(!b.hasPanel(nullptr,1));Pose pose;pose.bones.resize(1);pose.bones[0][0]=.5f;
 check(b.sample(pose));check(std::abs(b.alpha-.5f)<.001f);check(std::abs(b.delta[0][0]-1.f)<.001f);check(std::abs(b.delta[1][0]-2.f)<.001f);
 std::vector<std::array<float,3>> result;check(b.apply(pose,"cloth",1,result));check(result.size()==1&&std::abs(result[0][0]-1.5f)<.001f);
 auto saved=result;check(!b.apply(pose,"other",1,result));check(result==saved);
 pose.bones[0][0]=0;check(b.sample(pose));check(b.stats.sameFrameCopies==1);check(b.delta[0]==b.delta[1]);check(b.apply(pose,"cloth",1,result));check(std::abs(result[0][0]-1.f)<.001f);saved=result;
 pose.bones[0][0]=5;check(!b.sample(pose));check(!b.apply(pose,"cloth",1,result));check(result==saved);
 bool rejected=false;try{Bank bad;auto broken=outfit;broken["rig"]="wrong";bad.load(character,broken,{m,"test",bytes.size()});}catch(const std::exception&){rejected=true;}check(rejected);
 // A second two-frame clip lives on a distinct compressed page; alternating
 // between them used to invoke the signed stream and inflate for each choice.
 auto two=std::make_shared<Memory>();
 auto& pair=two->bytes;pair.insert(pair.end(),magic,magic+8);
 put32(pair,4);put32(pair,1);put32(pair,1);
 for(int frame=0;frame<4;++frame)for(int i=0;i<12;++i)putfloat(pair,i==0?float(frame):0.f);
 for(int i=0;i<16;++i)putfloat(pair,i==8?1.f:0.f);
 for(int i=0;i<2;++i){put32(pair,sizeof(page));pair.insert(pair.end(),page,page+sizeof(page));}
 auto twice=outfit;
 twice["clips"].push_back(Json{{"name","C02"},{"frames",2},{"storage","q10"}});
 auto mount=[&](Bank& target){target.load(character,twice,{two,"two",pair.size()});};
 Bank plain,cached;mount(plain);mount(cached);
 cached.budget(4096);
 for(float input:{0.f,3.f,.25f,2.75f,0.f,10.f,3.f,.75f}){
     pose.bones[0][0]=input;
     std::vector<std::array<float,3>> a{{-1,-1,-1}},c=a;
     const auto ok=plain.apply(pose,"cloth",1,a);
     check(cached.apply(pose,"cloth",1,c)==ok && a==c);
     check(plain.alpha==cached.alpha && plain.best==cached.best && plain.error==cached.error);
     check(plain.delta[0]==cached.delta[0] && plain.delta[1]==cached.delta[1]);
 }
 check(cached.stats.pageLoads==2 && cached.stats.pageHits && cached.stats.frameHits);
 check(plain.stats.pageLoads>cached.stats.pageLoads && plain.stats.frameDecodes>cached.stats.frameDecodes);
 check(cached.recent.size()<=cached.frameLimit && cached.previousBytes.capacity()<=cached.pageBudget);
 cached.budget(0);
 check(cached.recent.empty() && cached.previousBytes.empty());
 const auto before=cached.stats.frameDecodes;
 check(cached.fetch(0,3) && cached.fetch(1,1) && cached.stats.frameDecodes==before+2);
 Bank tiny;mount(tiny);tiny.budget(24); // 12-byte victim and one decoded frame
 check(tiny.fetch(0,0) && tiny.fetch(1,2) && tiny.fetch(0,1));
 check(tiny.recent.size()==1 && tiny.stats.frameHits==0 && tiny.stats.pageHits==1);
 check(tiny.delta[0][0]==2.f && tiny.delta[1][0]==1.f);
 // A new mount must not share a cached page by frame number. Corrupt
 // payload after the header/length check and require a real decoder error.
 Bank broken;mount(broken);broken.budget(4096);
 pair.back()^=1;
 bool failed=false;
 try{(void)broken.fetch(0,3);}catch(const std::runtime_error&){failed=true;}
 check(failed && broken.recent.empty());
 pair.back()^=1;
 check(broken.fetch(0,3) && broken.delta[0][0]==2.f);

}
