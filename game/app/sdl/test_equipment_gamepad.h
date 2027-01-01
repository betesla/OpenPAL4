// A woven TU and a non-woven replay helper may reach separate physical
// copies of this header. Use a shared guard instead of path identity.
#ifndef PAL4_SDL_TEST_EQUIPMENT_GAMEPAD_H
#define PAL4_SDL_TEST_EQUIPMENT_GAMEPAD_H
#include <SDL.h>
#include <stdexcept>

namespace pal4::sdl_game {
// Private test device, attached to this SDL process only. Does not enumerate,
// close or inject input into any physical device or other process.
class TestEquipmentGamepad final {
public:
    TestEquipmentGamepad(){
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
        const auto index=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,6,15,0);
        if(index<0)throw std::runtime_error("test virtual gamepad attach failed");
        instance_=SDL_JoystickGetDeviceInstanceID(index);
        joystick_=SDL_JoystickOpen(index);
        if(!joystick_){SDL_JoystickDetachVirtual(index);throw std::runtime_error("test virtual gamepad open failed");}
        if(SDL_JoystickSetVirtualAxis(joystick_,4,-32768)!=0 || SDL_JoystickSetVirtualAxis(joystick_,5,-32768)!=0){
            SDL_JoystickClose(joystick_);joystick_=nullptr;SDL_JoystickDetachVirtual(index);
            throw std::runtime_error("test virtual gamepad trigger initialization failed");
        }
    }
    ~TestEquipmentGamepad(){
        if(joystick_)SDL_JoystickClose(joystick_);
        for(int i=0;i<SDL_NumJoysticks();++i)if(SDL_JoystickGetDeviceInstanceID(i)==instance_){SDL_JoystickDetachVirtual(i);break;}
    }
    SDL_JoystickID Instance()const noexcept{return instance_;}
    void Button(int button,bool down){if(SDL_JoystickSetVirtualButton(joystick_,button,down?1:0)!=0)throw std::runtime_error("test virtual gamepad button failed");}
    void LeftX(Sint16 value){
        if(SDL_JoystickSetVirtualAxis(joystick_,SDL_CONTROLLER_AXIS_LEFTX,value)!=0)
            throw std::runtime_error("virtual controller X failed");
    }
    void Trigger(int axis,bool down){if(SDL_JoystickSetVirtualAxis(joystick_,axis,down?32767:-32768)!=0)throw std::runtime_error("test virtual gamepad trigger failed");}
private:
    SDL_Joystick* joystick_{};SDL_JoystickID instance_{-1};
};
}
#endif
