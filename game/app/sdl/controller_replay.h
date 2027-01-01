#pragma once
#include "test_equipment_gamepad.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <ostream>
#include <string>

namespace pal4::sdl_game {
// Lab-only input: never synthesize UI/host calls. Every transition is observed
// from the active equipment page before dispatching the next SDL sample.
class ControllerReplay {
    std::unique_ptr<TestEquipmentGamepad> device;
    enum class State { wait, opening, neutral, holding, done };
    State state=State::wait;
    int stable{}, test{}, emitted{}, before{}, origin{};
    bool pending{};
    std::uint32_t first{};
    static constexpr const char* names[]{"dpad","stick","trigger"};
    void press(bool held) {
        switch(test) {
            case 0:device->Button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT,held);break;
            case 1:device->LeftX(held ? -26000 : 0);break;
            case 2:device->Trigger(SDL_CONTROLLER_AXIS_TRIGGERRIGHT,held);break;
            default:throw std::logic_error("bad virtual controller step");
        }
    }
public:
    template<class Options> explicit ControllerReplay(const Options& o) {
        if(!o.hidden || o.start || o.test_seconds<=0 || o.load_slot!=0 ||
           o.save_root.parent_path().filename()!="vk-routes" ||
           o.logs!=o.save_root/"logs" || !o.route_plan.empty() ||
           o.test_open_system || o.test_combat_inputs)return;
        const auto id=o.save_root.filename().string();
        const auto path=o.save_root/"pad.input";
        if(id.size()!=32 || id.find_first_not_of("0123456789abcdef")!=std::string::npos ||
           !std::filesystem::is_regular_file(path) || std::filesystem::is_symlink(path))return;
        std::ifstream in(path,std::ios::binary);
        std::string ticket;
        if(std::filesystem::file_size(path)!=39 || !std::getline(in,ticket) || ticket!="pad-v1:"+id)
            throw std::runtime_error("bad virtual controller marker");
        device=std::make_unique<TestEquipmentGamepad>();
    }
    bool active()const{return bool(device);}
    bool complete()const{return state==State::done;}
    SDL_JoystickID id()const{return device->Instance();}
    template<class Frame,class View>
    bool tick(const Frame& pad,const View& view,bool ready,bool system,bool mounted,
              const std::array<bool,4>& prior,std::uint32_t now,std::ostream& out) {
        const auto& menu=view.equipment;
        if(state==State::wait) {
            if(!ready || system)stable=0;
            else if(++stable==4){
                out<<"pad proof open dpad_right instance="<<id()<<std::endl;
                press(true);
                state=State::opening;
            }
            return false;
        }
        if(state==State::opening) {
            if(!system || view.selected!=3 || !menu.open)return false;
            if(!mounted)throw std::runtime_error("controller provider not active");
            origin=int(menu.role);
            out<<"pad proof equipment selected="<<view.selected<<" role="<<origin
               <<" category="<<int(menu.category)<<std::endl;
            press(false);
            stable=0;
            state=State::neutral;
            return false;
        }
        if(!mounted || !system || view.selected!=3 || !menu.open || menu.popup || menu.slot_mode)
            throw std::runtime_error("controller replay left expected equipment page");
        if(state==State::neutral) {
            if(pad.right || pad.left || pad.next_category.held || std::abs(pad.x)>.2f)stable=0;
            else if(++stable==3) {
                if(test==3) {
                    if(int(menu.role)!=origin)throw std::runtime_error("did not restore equipment role");
                    state=State::done;
                    out<<"pad proof complete selected=3 role="<<origin<<std::endl;
                    return true;
                }
                press(true);
                state=State::holding;
                emitted=0;
            }
            return false;
        }
        const int value=test==2 ? int(menu.category) : int(menu.role);
        if(pending) {
            if(value==before)throw std::runtime_error("equipment did not respond to controller");
            out<<"pad proof effect kind="<<names[test]<<" n="<<emitted
               <<" from="<<before<<" to="<<value<<std::endl;
            pending=false;
            if(emitted==2){
                ++test;
                stable=0;
                state=State::neutral;
                return false;
            }
        }
        const bool edge=test==0 ? pad.right && !prior[3] :
                        test==1 ? pad.left && !prior[2] && pad.x<-.5f : pad.next_category.pressed;
        if(!edge) {
            if(emitted && !(test==0 ? pad.right : test==1 ? pad.x<-.5f : pad.next_category.held))
                throw std::runtime_error("controller hold interrupted");
            return false;
        }
        if(!emitted)first=now;
        else if(now-first<300u)throw std::runtime_error("premature controller repeat");
        out<<"pad proof edge kind="<<names[test]<<" n="<<++emitted
           <<" heldMs="<<(now-first)<<std::endl;
        before=value;
        pending=true;
        if(emitted==2)press(false);
        return false;
    }
};
} // namespace pal4::sdl_game
