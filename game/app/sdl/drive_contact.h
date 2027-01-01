#pragma once
namespace pal4::sdl_game {
// TouchControls keeps the contact and pinch lifetime, while its normal tap
// remains available when no director accepted the centre contact.
struct DriveContact {
    static inline thread_local DriveContact* active{};
    virtual bool begin(float x,float y,float width,float height)=0;
    virtual void touch(float delta,bool up)=0;
    virtual void revoke()noexcept=0;
    virtual ~DriveContact(){if(active==this)active=nullptr;}
};
}
