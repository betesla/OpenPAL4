#include "core/mods/quality_contract.h"
#include "core/session/display_report.h"
#include <stdexcept>
using namespace pal4::mods::quality;
void check(bool good){if(!good)throw std::runtime_error("quality policy check failed");}
template<class F> void reject(F f){
    try{f();}catch(const std::exception&){return;}
    throw std::runtime_error("bad quality policy accepted");
}
int main(){
    namespace q=pal4::portable::quality;
    check(q::active==nullptr&&q::farPlane(37.f)==37.f&&q::objectMultiplier(7)==7);
    Policy p;
    Json d={{"format",1},{"objects","o"},{"far","f"}};
    auto apply=[&](std::string objects,std::string farScale){
        parse(p,"render/quality/distance",d,{{"o",objects},{"f",farScale}},"org.a",Json::object());
    };
    reject([&]{apply("0","1");});reject([&]{apply("1e4","1");});
    reject([&]{apply("6.01","1");});reject([&]{apply("1","3.1");});
    apply("4.125","2.5");
    Json output={{"format",1},{"samples","s"},{"filter","a"},{"video","v"}};
    Json values={{"s","8x"},{"a","16x"},{"v","fill_width_crop"}};
    auto set=[&](Json resources=Json::object()){parse(p,"render/quality/output",output,values,"org.b",resources);};
    reject([&]{set({{"render/display","old"}});});
    set();
    check(p.samples==8&&p.filter==16&&p.crop);
    check(pal4::portable::VideoBounds(1600,900,800,600,true,p.crop).y==-150);
    values["a"]="off";values["s"]="off";values["v"]="fit";set();
    check(p.samples==1&&p.filter==1&&!p.crop);
    values["s"]="16x";reject([&]{set();});
    const auto doc=Json::parse(R"({"format":1,"items":[["imagesets/x.png",[1,2,3,4],"ui-atlas/guest/1.png",[2,4,6,8]]]})");
    auto load=[&](Json copy,std::string owner){
        parse(p,"render/quality/atlas",copy,Json::object(),"guest",{{"stream/ui-atlas/guest/1.png",owner}});
    };
    reject([&]{load(doc,"foreign");});
    auto bad=doc;bad["items"][0][3][0]=4095;reject([&]{load(bad,"guest");});
    load(doc,"guest");
    {
        q::Bind bind(&p);
        check(q::farPlane(100.f)==250.f&&q::objectMultiplier(2)==4.125f);
        const auto* tile=q::find("Imagesets/X.png",{1,2,3,4,1});
        check(tile&&tile->rect[2]==6&&!q::find("imagesets/x.png",{1,2,3,3,0}));
    }
    check(!q::active&&q::farPlane(100.f)==100.f);
}
