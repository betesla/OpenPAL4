#include "core/session/pal_object_owner.h"

#include <bit>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace pal4::portable;
void Check(bool value) { if(!value) throw std::runtime_error("PalObject contract"); }
template<class F> void Reject(F f) { bool rejected{};try{f();}catch(const std::exception&){rejected=true;}Check(rejected); }
struct Object final : IChapterPalObject {
    std::uint32_t id; std::vector<std::string>& calls; ChapterPalObjectOwner* manager{}; bool fail{};
    Object(std::uint32_t value,std::vector<std::string>& events):id(value),calls(events) {}
    std::uint32_t Identity() const noexcept override{return id;}
    void Render(std::uint32_t camera) override {
        Check(camera==77);calls.push_back(std::to_string(id));
        if(manager) Reject([&]{manager->Remove("alpha");});
        if(fail)throw std::runtime_error("render failure");
    }
    void Update(float delta) override {Check(std::bit_cast<std::uint32_t>(delta)==0x3e000000u);calls.push_back("u"+std::to_string(id));}
};
}
int main(){try{
    std::vector<std::string> calls;ChapterPalObjectOwner owner;
    Check(owner.Identity()!=0 && owner.Size()==0);
    auto z=std::make_unique<Object>(2,calls);auto* later=z.get();
    Check(owner.Register("Zulu",std::move(z)));
    auto a=std::make_unique<Object>(1,calls);a->manager=&owner;
    Check(owner.Register("alpha",std::move(a)));
    Check(!owner.Register("ALPHA",std::make_unique<Object>(3,calls)));
    Reject([&]{(void)owner.Register("other",std::make_unique<Object>(1,calls));});
    Check(owner.Find("AlPhA")==1 && owner.Size()==2);
    owner.Render(77);Check(calls==std::vector<std::string>({"1","2"}));calls.clear();
    owner.Update(0.125f);Check(calls==std::vector<std::string>({"u1","u2"}));calls.clear();
    later->fail=true;Reject([&]{owner.Render(77);});later->fail=false;
    calls.clear();owner.Render(77);Check(calls==std::vector<std::string>({"1","2"}));
    Check(owner.Remove("ALPHA") && !owner.Remove("alpha") && owner.Size()==1);
    owner.Close();owner.Close();Reject([&]{owner.Render(77);});
    return 0;
}catch(...){return 1;}}
