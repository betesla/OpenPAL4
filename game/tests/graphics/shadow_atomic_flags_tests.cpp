#include "core/effects/shadow_atomic_flags.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
using namespace pal4::portable;
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
}
int main(int argc,char** argv)try{
    if(argc!=3)throw std::runtime_error("usage: shadow-flags-test gamedata scratch-directory");
    const std::filesystem::path output=argv[2];std::filesystem::create_directories(output);
    ShadowHookNames names;Check(names.Load(std::filesystem::path(argv[1])/"Common/rpHookNameTable.hnt"),"original HNT load failed");
    Check(names.Count()==2,"original HNT name count");
    for(auto name:{"LHandWeapon","lHaNdWeApOnBlade","RHandWeapon_Mesh"})Check(names.Matches(name),"original HNT prefix/case match failed");
    for(auto name:{"prefixLHandWeapon","HandWeapon","LHand"})Check(!names.Matches(name),"HNT substring/exact-match confusion");
    const auto allocations=names.LiveLogicalRecords();
    for(unsigned i=0;i<1000;++i)Check(names.Matches("RHandWeaponMesh"),"repeated name lookup");
    Check(names.LiveLogicalRecords()==allocations,"query record leak");
    Check(!names.Load(output/"not-present.hnt") && names.Count()==2 && names.Matches("LHandWeaponMesh"),"missing load erased names");
    {std::ofstream empty(output/"empty.hnt");empty<<"// no entries\n";}
    Check(!names.Load(output/"empty.hnt") && names.Count()==2,"empty load erased names");
    Check(names.Load(std::filesystem::path(argv[1])/"Common/rpHookNameTable.hnt") && names.Count()==4,"successful repeat must append");
    Actor actor;auto& b=actor.render_bindings.emplace();b.geometry_flags.assign(5,0x75);b.geometry_materials.resize(5);b.geometry_user_data.emplace(5);
    b.atomics={{0,4},{1,4},{2,4},{3,4},{4,4},{1,4}};
    (*b.geometry_user_data)[1]={{"ignored-name",3,{}, {"lHandWeaponExtra"}}};
    (*b.geometry_user_data)[2]={{"ignored-name",3,{}, {"prefixLHandWeapon"}}};
    (*b.geometry_user_data)[3]={{"numeric",1,{7},{}},{"string",3,{}, {"unmatched","rHandWeaponExtra"}}};
    (*b.geometry_user_data)[4]={{"other",3,{}, {"body"}}};
    ShadowHookNames compareNames;Check(compareNames.Load(std::filesystem::path(argv[1])/"Common/rpHookNameTable.hnt"),"comparison hooks missing");
    Actor reference=actor, reusable=actor;
    ActorShadowFlags retained(reusable,compareNames);
    for(unsigned frame=0;frame<20;++frame){
        if(frame==10){
            std::ofstream added(output/"added.hnt");added<<"{Body$body}\n";added.close();
            Check(compareNames.Load(output/"added.hnt"),"dynamic hook load failed");
        }
        for(std::size_t i=0;i<b.geometry_flags.size();++i){
            const auto value=static_cast<std::uint32_t>(frame*37+i*11);
            reference.render_bindings->geometry_flags[i]=value;
            reusable.render_bindings->geometry_flags[i]=value;
        }
        for(bool after:{false,true}){
            UpdateActorShadowFlags(reference,compareNames,after);retained.Update(after);
            Check(reference.render_bindings->geometry_flags==reusable.render_bindings->geometry_flags,"reused shadow callback differs from fresh callback");
        }
    }
    Actor broken=actor, brokenReference=actor;
    (*broken.render_bindings->geometry_user_data)[2][0].strings.clear();
    (*brokenReference.render_bindings->geometry_user_data)[2][0].strings.clear();
    ActorShadowFlags brokenRetained(broken,names);
    for(unsigned attempt=0;attempt<2;++attempt){
        bool freshFailed=false,reusedFailed=false;
        try{UpdateActorShadowFlags(brokenReference,names,false);}catch(const std::out_of_range&){freshFailed=true;}
        try{brokenRetained.Update(false);}catch(const std::out_of_range&){reusedFailed=true;}
        Check(freshFailed&&reusedFailed&&brokenReference.render_bindings->geometry_flags==broken.render_bindings->geometry_flags,"reused callback exception or partial writes differ");
    }
    (*broken.render_bindings->geometry_user_data)[2][0].strings={"prefixLHandWeapon"};
    (*brokenReference.render_bindings->geometry_user_data)[2][0].strings={"prefixLHandWeapon"};
    UpdateActorShadowFlags(brokenReference,names,true);brokenRetained.Update(true);
    Check(brokenReference.render_bindings->geometry_flags==broken.render_bindings->geometry_flags,"callback retry after exception differs");
    UpdateActorShadowFlags(actor,names,false);Check(b.geometry_flags==std::vector<std::uint32_t>({0x15,0x75,0x15,0x75,0x15}),"pre callback/HNT exception or userdata element index differs");
    b.geometry_flags[0]=5;b.geometry_flags[1]=0x35;
    UpdateActorShadowFlags(actor,names,true);Check(b.geometry_flags==std::vector<std::uint32_t>({0x65,0x35,0x75,0x75,0x75}),"post must set bits, not restore a saved image");
    bool rejected=false;try{Actor legacy;UpdateActorShadowFlags(legacy,names,false);}catch(const std::invalid_argument&){rejected=true;}Check(rejected,"missing original metadata accepted");
    std::cout<<"Original HNT load/append/failure, prefix/case, repeated lookup, pre/post flags and indexed userdata passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
