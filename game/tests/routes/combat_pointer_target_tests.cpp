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
 std::cout<<"Combat pointer target nearest/eligibility passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
