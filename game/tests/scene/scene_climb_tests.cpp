#include "core/scene/scene_climb.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool value){if(!value)throw std::runtime_error("scene climb contract");}
struct Motion final:ISceneClimbMotion {
    Point3 near_end{},far_end{};float heading{};std::uint32_t side{};unsigned calls{};
    void BeginClimb(Point3 a,Point3 b,float h,std::uint32_t s) override{near_end=a;far_end=b;heading=h;side=s;++calls;}
};
BinaryXmlConfig Config(bool with_climb){
    BinaryXmlNode root;root.name="PAL4-GameObject-Parameters";
    if(with_climb){BinaryXmlNode c;c.name="PAL4_GameObject-climb";
        c.attributes={{"PAL4_GameObject-climb-posXA",2,0.f},{"PAL4_GameObject-climb-posYA",2,0.f},{"PAL4_GameObject-climb-posZA",2,0.f},
            {"PAL4_GameObject-climb-posXB",2,0.f},{"PAL4_GameObject-climb-posYB",2,10.f},{"PAL4_GameObject-climb-posZB",2,10.f}};
        root.children.push_back(c);}
    const auto bytes=BinaryXmlConfig::Serialize(root);Check(bytes.has_value());
    BinaryXmlConfig config;Check(config.Parse(*bytes));return config;
}
}
int main(){try{
    const auto config=Config(true);Motion motion;
    Check(BeginSceneClimb(config,{0,0,0},{0,0,0},motion));
    Check(motion.calls==1 && motion.side==1 && motion.near_end==Point3{0,0,0} && motion.far_end==Point3{0,10,10});
    Check(std::abs(motion.heading)<.01f);
    Check(BeginSceneClimb(config,{0,0,0},{0,10,10},motion));
    Check(motion.calls==2 && motion.side==0 && motion.near_end==Point3{0,10,10} && motion.far_end==Point3{0,0,0});
    const auto empty=Config(false);
    Check(!BeginSceneClimb(empty,{0,0,0},{0,0,0},motion) && motion.calls==2);
    std::cout<<"scene climb configuration checks passed\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
