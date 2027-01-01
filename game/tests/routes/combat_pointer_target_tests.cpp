#include "../../app/combat/combat_pointer_target.h"
#include <limits>
#include <stdexcept>
#include <iostream>
using namespace pal4::sdl_game;
using pal4::portable::ClumpCollisionHit;
int main()try{
 const std::vector<std::uint32_t> candidates{1,2,3,4,5};unsigned queries{};
 const auto result=PickCombatPointerTarget(candidates,[](auto id){return id!=2;},[&](auto id)->std::optional<ClumpCollisionHit>{++queries;if(id==1)return ClumpCollisionHit{0,0,.7f,{}};if(id==3)return ClumpCollisionHit{0,0,.3f,{}};if(id==4)return ClumpCollisionHit{0,0,.3f,{}};return ClumpCollisionHit{0,0,std::numeric_limits<float>::quiet_NaN(),{}};});
 if(!result||*result!=3||queries!=4)throw std::runtime_error("nearest eligible target or tie failed");
 const auto none=PickCombatPointerTarget(candidates,[](auto){return false;},[](auto)->std::optional<ClumpCollisionHit>{throw std::runtime_error("invalid candidate queried");});
 if(none)throw std::runtime_error("invalid actor selected");
 struct Selection {
     std::uint32_t current{3},confirmed{},selections{};
     std::uint32_t CurrentTarget()const{return current;}
     bool IsValidTarget(std::uint32_t id)const{return id!=2;}
     void Select(std::uint32_t id){current=id;++selections;}
     void Confirm(){confirmed=current;}
 } targets;
 const auto enemy=[](auto id){return id==2 || id==3;};
 if(!ConfirmCombatPointerTarget(targets,none,true,enemy) || targets.confirmed!=3 || targets.selections)
     throw std::runtime_error("desktop miss did not keep current enemy");
 targets.confirmed=0;
 if(ConfirmCombatPointerTarget(targets,none,false,enemy) || targets.confirmed)
     throw std::runtime_error("touch miss confirmed an attack");
 for(const auto id:{0u,1u,2u}){
     targets.current=id;
     if(ConfirmCombatPointerTarget(targets,none,true,enemy) || targets.confirmed)
         throw std::runtime_error("empty click confirmed a missing, friendly or invalid target");
 }
 targets.current=3;
 if(!ConfirmCombatPointerTarget(targets,4u,true,enemy) || targets.confirmed!=4 || targets.selections!=1)
     throw std::runtime_error("direct hit failed to override the current enemy");
 if(!ConfirmCombatPointerTarget(targets,1u,false,enemy) || targets.confirmed!=1 || targets.selections!=2)
     throw std::runtime_error("touch hit failed to select an ally");
 std::cout<<"Combat pointer target nearest/eligibility passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
