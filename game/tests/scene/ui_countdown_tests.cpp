#include "core/session/ui_countdown.h"
#include "core/session/game_services.h"
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
}
int main() try {
    unsigned expired{};
    ChapterUiCountdown timer([&](std::string_view callback){
        Check(callback=="func2004","wrong original callback");++expired;
    });
    std::ostringstream trace;
    GameServices services(trace);
    services.ui_countdown=&timer;
    std::int32_t saved{};
    services.saved_ui_countdown=[&]{return saved;};
    const auto call=[&](int id,std::vector<ScriptValue> args={}){
        const ScriptCall call{id,61002,std::move(args)};return services.Invoke({{},call});
    };
    call(203,{std::int32_t{3000},std::string("func2004")});
    Check(timer.Text()=="3000" && timer.Remaining()==2999,"original start did not execute immediately");
    timer.Advance(.75f);
    call(233);
    timer.Advance(5.f);
    Check(timer.Text()=="3000" && timer.Remaining()==2999,"pause changed the portrait");
    saved=static_cast<std::int32_t>(timer.Remaining());
    Check(std::get<std::int32_t>(call(236).value)==2999,"entry70 restore did not read saved time");
    call(234);timer.Advance(.5f);timer.Advance(.25f);
    Check(timer.Text()=="3000","resume retained elapsed time from the discarded queue entry");
    timer.Advance(.5f);
    Check(timer.Text()=="2999" && timer.Remaining()==2998,"resumed timer did not tick");
    call(232);call(234);timer.Advance(2.f);
    Check(timer.Text().empty() && timer.Remaining()==0 && expired==0,"clear left a resumable callback");
    call(203,{saved,std::string("func2004")});
    Check(timer.Text()=="2999" && timer.Remaining()==2998,"cold restore did not start from saved duration");
    call(203,{std::int32_t{3},std::string("func2004")});
    call(233);timer.Advance(.1f);
    call(234);call(234);
    timer.Advance(1.25f);
    Check(timer.Text()=="1" && timer.Remaining()==0,"parallel resumed entries were incorrectly deduplicated");
    timer.Advance(1.25f);timer.Advance(2.f);
    Check(expired==1 && timer.Text().empty() && timer.Remaining()==0xffffffffu,
          "expiration did not retire both entries or preserve the native timer word");
    std::cout<<"portrait countdown start, pause, resume, clear, restore and expiry passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
