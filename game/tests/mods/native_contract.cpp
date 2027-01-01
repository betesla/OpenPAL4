#include "app/mods/native_bridge.h"
#include "core/mods/mods.h"
#include <thread>
#include <stdexcept>
#include <vector>

namespace {
using namespace pal4::mods;
constexpr auto id=std::uint64_t{0x123abc};
const std::string base="@engine/native::0000000000123abc.";
std::vector<std::string> events;
bool suppress=false,invalid=false;

void check(bool ok) {if(!ok)throw std::runtime_error("native callback contract failed");}

int sample(int value){
    weave::Frame f{id};
    f.argument(0,value);
    int replacement{};
    if(f.replace(replacement))return f.result(replacement);
    if(value<0)throw std::domain_error("negative");
    return f.result(value*3);
}

bool dispatch(const char* key,std::int32_t& value) noexcept {
    if(sample(5)!=15)std::terminate(); // no recursive dispatch
    const auto site=std::string(key).substr(base.size());
    if(site.starts_with("arg0(")){events.push_back("arg");++value;}
    else if(site.starts_with("replace(")){
        events.push_back("replace");
        value=invalid?300:11;
        return suppress;
    }
    else if(site.starts_with("result(")){events.push_back("result");value+=2;}
    else if(site.starts_with("enter("))events.push_back("enter");
    else if(site.starts_with("exit("))events.push_back(value?"unwind":"exit");
    else std::terminate();
    return true;
}
}

int main(){
    Json lock;
    for(const auto lane:{"enter","arg0","replace","result","exit"})
        lock["hooks"][base+lane+"(i32)->i32"]=Json::object();
    native::install(lock,dispatch);
    check(sample(5)==20);
    const std::vector<std::string> complete{"enter","arg","replace","result","exit"};
    check(events==complete);
    events.clear();suppress=true;
    check(sample(5)==13 && events==complete);
    events.clear();invalid=true;
    {
        weave::Frame f{id};
        std::uint8_t byte=255;
        f.argument(0,byte);
        check(byte==255 && !f.replace(byte) && byte==255);
        std::uint64_t wide=1ull<<42;
        f.argument(0,wide);
        check(wide==1ull<<42);
    }
    events.clear();suppress=false;
    try{sample(-3);check(false);}catch(const std::domain_error&){}
    check(events==std::vector<std::string>{"enter","arg","replace","unwind"});
    events.clear();
    std::thread worker([]{check(sample(5)==15);});
    worker.join();
    check(events.empty());
    native::clear();
    check(sample(5)==15 && events.empty());
    check(native_site(base+"arg64(i32)->i32").is_null());
    check(native_site("@engine/native::7fb20c031a359fe7.arg00(i32)->i32").is_null());
    check(native_site("@engine/native::7fb20c031a359fe7.result(i32)->i32").is_null());
    check(native_site("@engine/native::7fb20c031a359fe7.arg0(i32)->f32").is_null());
}
