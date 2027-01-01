#pragma once
// Exercise the engine side of the wire protocol with real, generated reflection.
// The signed probes below this layer exercise the actual guest interpreters.
#include "app/mods/frame_bridge.h"
#include "core/resources/package.h"
#include <stdexcept>
#include <iostream>

namespace frame_checks {
using namespace pal4::mods::v2;
using Json=nlohmann::json;
inline int stage{};
inline bool verified{};
inline void require(bool ok){if(!ok)throw std::runtime_error("frame transport contract");}

inline bool receive(const char*,Pal4FrameV2& api) noexcept {
    try{
        auto send=[&](const Json& req){
            const auto msg=req.dump();
            std::size_t n=0;
            const auto* data=api.request(api.context,msg.data(),msg.size(),&n);
            require(data!=nullptr);
            return Json::parse(data,data+n);
        };
        const auto owner=send({{"op","self"}});
        require(!enabled(1) && !enabled(2));
        if(stage==1){
            require(send({{"op","get"},{"index",0}})==2.25);
            send({{"op","set"},{"index",0},{"value",7.125}});
            auto data=send({{"op","get"},{"index",1}});
            require(data.at("name")=="old");
            data["name"]="新";
            send({{"op","set"},{"index",1},{"value",data}});
            send({{"op","original"}});
            require(send({{"op","result"}})==7.625);
            send({{"op","return"},{"value",8.5}});
        }else if(stage==2){
            send({{"op","write"},{"handle",owner},{"field","offset"},{"value",42}});
            auto object=send({{"op","create"},{"handle",owner}});
            send({{"op","write"},{"handle",object},{"field","offset"},{"value",33}});
            require(send({{"op","read"},{"handle",object},{"field","offset"}})==33);
            send({{"op","destroy"},{"handle",object}});
            try{send({{"op","read"},{"handle",object},{"field","offset"}});return false;}
            catch(const std::runtime_error&){}
        }else if(stage==3){
            send({{"op","original"}});
            send({{"op","return"},{"value",99.0}});
            try{send({{"op","original"}});return false;}
            catch(const std::runtime_error&){}
        }else if(stage==4){
            try{send({{"op","original"}});return false;}
            catch(const std::runtime_error&){}
        }else if(stage==5){
            send({{"op","return"},{"value",{{"name","new"},{"hash",3},{"parent_hash",1},{"directory",false}}}});
        }else if(stage==6){
            send({{"op","write"},{"handle",owner},{"field","codec"},{"value",6}});
        }
        verified=true;
        return stage==1 || stage>=5;
    }catch(...){return false;}
}

template<class Record=pal4::portable::PackageMember>
void run(){
    if constexpr(requires(Record& r,Visitor& v){r.pal4ReflectV2(v);}){
        Json lock={{"hooks",{{"@engine/native::0000000000000001.frame(i32)->i32",{}},
                              {"@engine/native::0000000000000002.frame(i32)->i32",{}}}}};
        install(lock,receive);
        Record record{};
        for(stage=1;stage<=4;++stage){
            verified=false;
            unsigned calls=0;
            double x=2.25;
            pal4::portable::PackageEntryInfo data{0,0,"old",false};
            Slot args[]={pal4::mods::v2::bind(x),pal4::mods::v2::bind(data)};
            auto body=[&]{
                ++calls;
                require(!enabled(1) && enabled(2));
                require(data.name==(stage==1?"新":"old"));
                if(stage==4)throw 17;
                return x+.5;
            };
            try{
                auto value=invoke<double>(1,self(&record),args,2,body);
                require(stage!=4 && value==(stage==1?8.5:2.75));
            }catch(int code){require(stage==4 && code==17);}
            require(verified && calls==1 && record.offset==0);
        }
        auto forbidden=[]()->pal4::portable::PackageEntryInfo{throw std::logic_error("bad replacement");};
        require(invoke<pal4::portable::PackageEntryInfo>(1,self(&record),nullptr,0,forbidden).name=="new");
        stage=6;
        {Constructed observe{1,self(&record)};require(record.codec==0);}
        require(record.codec==6);
        record.codec=0;
        lifecycle(1,self(&record));
        require(record.codec==6);
        clear();
        require(!enabled(1));
        std::cout<<"PASS frame factory destroy struct string double lifecycle nested guard rollback once throw\n";
    }
}
} // namespace frame_checks
