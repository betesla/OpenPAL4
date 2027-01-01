#pragma once
#include "app/mods/p0_bridge.h"
#include "render/initial_light.h"
#include <ostream>

namespace pal4::mods::lighting {
portable::DirectionalLight Mounted();

class Policy {
    std::uint64_t revision_=contentRevision;
    std::ostream& trace_;
    portable::DirectionalLight Read(){
        const auto light=Mounted();
        if(light.enabled())trace_<<"directional requested="
            <<(light.mode==portable::DirectionalLight::Mode::query?"query":"raster")
            <<" strength="<<light.strength<<" audit="<<light.audit<<std::endl;
        return light;
    }
public:
    explicit Policy(std::ostream& trace):trace_(trace){}
    portable::InitialLight Boot(){return portable::InitialLight(Read());}
    template<class Host> void Sync(Host& host){
        if(revision_==contentRevision)return;
        revision_=contentRevision;
        try{
            auto candidate=Read();
            if(!host.SetDirectionalLight(candidate) && candidate.enabled())
                trace_<<"directional host unavailable"<<std::endl;
        }catch(const std::exception& e){
            trace_<<"directional reload rejected: "<<e.what()<<std::endl;
        }
    }
};
}
