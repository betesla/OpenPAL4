#pragma once
#include "core/effects/particle_frame_algorithms.h"
#include <stdexcept>
#include <span>

namespace pal4::portable {
// A PTank has no intermediate consumer during the synchronous 500 updates in
// RtkPrtStdAtomicObject::Update. Emission, random draws, age, deaths and slot
// reuse stay in their original order. Only carry step counts across emissions:
// allocating a new slot can relocate the pointer array and replace curves.
template<class Access>
struct PrerollFrame final:Access {
    std::span<std::uint16_t> steps;
    double delta;

    template<class Owner>
    PrerollFrame(Owner& owner,std::span<std::uint16_t> pending,double dt,bool collect=true)
        :Access(owner,collect),steps(pending),delta(dt){}

    void Defer(unsigned index){
        if(index>=steps.size())throw std::logic_error("invalid live particle index");
        ++steps[index];
    }
    template<class Record,class State>
    void Resolve(unsigned index,Record& record,State& state){
        const auto frame=state.template Word<44u>();
        particle_frame_detail::IntegrateLiveParticle(state,record,delta,*this,frame,
            this->ObjectTransform(frame),steps[index]);
        steps[index]=0;
    }
    template<class Record,class State>
    void Retire(unsigned index,Record& record,float previous,State& state){
        // Dead slots only clear color during packing. Their other attributes
        // must be those of the last live step. Never overwrite an old pose
        // if a recycled particle did not even survive its first step.
        if(index>=steps.size())throw std::logic_error("invalid retired particle index");
        if(!steps[index])return;
        const float age=record.ReadFloat(4u);
        record.WriteFloat(4u,previous);
        Resolve(index,record,state);
        auto& visual=this->owner.state;
        const auto tank=visual.ReadWord(40u);
        const auto slot=[&](unsigned stream){
            auto out=this->Lock(tank,stream,0x40000000u);
            out.data+=index*out.stride;
            out.address+=index*out.stride;
            return out;
        };
        auto p=slot(1),c=slot(2),s=slot(4),uv=slot(128),a=slot(32);
        particle_frame_detail::PackLiveParticle(visual,*this,record,p,c,s,uv,a);
        this->Unlock(tank);
        record.WriteFloat(4u,age);
    }
    template<class State>
    void Finish(State& state){
        const auto begin=state.template Word<160u>();
        for(unsigned i=0;i<steps.size();++i){
            if(!steps[i])continue;
            auto record=this->OpenParticleRecord(this->ReadWord(begin+i*4u));
            Resolve(i,record,state);
        }
    }
};
} // namespace pal4::portable
