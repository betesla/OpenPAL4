#pragma once
#include "core/session/native_temperature_manager_owner.h"
#include "ui/game/native_temperature_window.h"
#include "ui/game/control_page_view.h"
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <filesystem>
#include <stdexcept>
#include <string>
namespace pal4::rmlui::test {
template<class Script,class Floor,class Tick,class Stats,class Capture>
void VerifyNativeTemperature(NativeTemperatureManagerOwner& manager,NativeTemperatureWindow& window,
    portable::ControlPageView& view,const std::filesystem::path& output,Script script,Floor floor,Tick tick,Stats stats,Capture capture){
    const auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
    const auto value=[&](unsigned offset){return std::bit_cast<float>(*reinterpret_cast<const unsigned*>(manager.Address()+offset));};
    const auto before=stats();bool changed{};
    std::ofstream trace(output/"temperature-trace.jsonl");trace<<std::setprecision(9);
    for(unsigned kind=0;kind<4;++kind){
        script(true);check(manager.Enabled()==1&&window.Visible()&&value(24u)==.5f,"actual SDK enable resets and presents temperature");
        check(!view.IsEnabled("Root"),"source temperature root is noninteractive");
        floor(kind);check(manager.State()==kind,"actual floor callback classifies temperature");
        for(unsigned frame=0;frame<240;++frame){tick(1.f/60.f);
            const auto rect=view.Rectangle("ImgPointer");const auto temperature=value(24u);
            check(std::abs(rect[0]-(242.f+33.f+235.f*temperature))<.02f&&std::abs(rect[1]-493.f)<.02f,"source temperature pointer geometry");
            trace<<"{\"floor\":"<<kind<<",\"frame\":"<<frame<<",\"temperature\":"<<temperature<<",\"pointer_x\":"<<rect[0]<<",\"stats\":[";bool first=true;for(auto n:stats()){if(!first)trace<<',';first=false;trace<<n;}trace<<"]}\n";
        }
        const float expected=kind<2?.25f:kind==2?0.f:1.f;check(std::abs(value(24u)-expected)<.0001f,"original temperature rate and clamp");
        capture(output/("temperature-floor-"+std::to_string(kind)+".rgba"));
        changed=changed||stats()!=before;
        script(false);check(!manager.Enabled()&&!window.Visible(),"actual SDK disable hides temperature");
        const auto frozen=stats();const auto position=value(24u);for(unsigned f=0;f<30;++f)tick(1.f/60.f);
        check(stats()==frozen&&value(24u)==position,"disabled temperature freezes actual rule owner");
    }
    check(changed,"original temperature player attribute ticks executed");
    script(true);check(window.Visible()&&value(24u)==.5f,"temperature reopened with reset state");
    // Leave the original owner enabled for the ordinary world-frame suffix.
    std::ofstream result(output/"gameplay.json");result<<"{\"status\":\"passed\",\"scope\":\"actual SDK temperature owner and ordinary source view\",\"floor_cases\":4,\"source_pointer_geometry_verified\":true,\"sdk_enable_disable\":true,\"reopened\":true,\"player_attribute_ticks\":true,\"floor_colour_fixture\":true,\"natural_story_entry\":false,\"all_ui_migrated\":false}";
    check(bool(result)&&bool(trace),"temperature evidence written");
}
}
