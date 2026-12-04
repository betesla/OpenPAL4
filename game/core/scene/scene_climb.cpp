#include "core/scene/scene_climb.h"
#include "core/scene/gob_climb.h"
#include "core/math/game_vector_math.h"
#include "core/math/angle_conversion.h"
#include <stdexcept>
#include <vector>
namespace pal4::portable {
namespace {
[[noreturn]] void Unsupported(){throw std::logic_error("climb operation is not available in this adapter");}
const pal4::GameMathTables& Tables(){static const auto t=[]{pal4::GameMathTables v;(void)v.CalculateSquareRootTable();return v;}();return t;}
class Runtime final:public pal4::IGobClimbRuntime,public pal4::IAngleConversionRuntime {
public:
    const pal4::BinaryXmlConfig& config;Point3 rotation;ISceneClimbMotion& motion;
    const pal4::BinaryXmlNode* parameters{};const pal4::BinaryXmlNode* climb{};
    std::vector<const pal4::BinaryXmlAttribute*> attributes;bool begun{};
    Runtime(const pal4::BinaryXmlConfig& c,Point3 r,ISceneClimbMotion& m):config(c),rotation(r),motion(m){}
    std::uint32_t Allocate(std::uint32_t) override{Unsupported();} void Free(std::uint32_t) override{Unsupported();}
    void ConstructBase(std::uint32_t) override{Unsupported();} void DestructBase(std::uint32_t) override{Unsupported();}
    void CleanupBeforeSceneLoad(std::uint32_t) override{Unsupported();} bool UsesObjectPackage(std::string_view) override{Unsupported();}
    bool UsesWeaponPackage(std::string_view) override{Unsupported();} void LoadObjectPackage() override{Unsupported();}
    void LoadWeaponPackage() override{Unsupported();} std::uint32_t CurrentScenePackage() override{Unsupported();}
    void LoadScenePackage(std::uint32_t) override{Unsupported();}
    std::uint32_t LoadBaseModel(std::uint32_t,std::uint32_t,std::string_view,std::uint32_t,std::uint32_t) override{Unsupported();}
    std::uint32_t FindXmlChild(std::uint32_t parent,std::string_view name) override {
        const pal4::BinaryXmlNode* node=parent==1?&config.Root():parent==2?parameters:nullptr;
        if(!node)throw std::logic_error("invalid climb XML parent");
        if(parent==1 && node->name==name){parameters=node;return 2;}
        for(const auto& child:node->children)if(child.name==name){if(parent==1){parameters=&child;return 2;}climb=&child;return 3;}
        return 0;
    }
    void RemoveXmlChild(std::uint32_t,std::uint32_t) override{Unsupported();}
    std::uint32_t CreateXmlChild(std::uint32_t,std::string_view) override{Unsupported();} void CleanupScriptPackages() override{Unsupported();}
    std::uint32_t ReadWord(std::uint32_t address) override{if(address!=0x1c0)throw std::logic_error("invalid climb document");return 1;}
    void WriteWord(std::uint32_t,std::uint32_t) override{Unsupported();}
    std::uint32_t FindXmlAttribute(std::uint32_t node,std::string_view name) override{
        if(node!=3 || !climb)throw std::logic_error("invalid climb XML node");
        const auto* a=climb->FindAttribute(name);if(!a)return 0;
        attributes.push_back(a);return static_cast<std::uint32_t>(attributes.size());
    }
    float XmlAttributeToFloat(std::uint32_t id,float fallback) override{return attributes.at(id-1)->ToFloat(fallback);}
    void NormalizeHorizontal(float& x,float& z) override{pal4::GameVector3 v{x,0,z};pal4::GameVectorMath::NormalizeAndClamp(v,Tables());x=v[0];z=v[2];}
    double AngleFromCosine(float cosine) override{return Tables().ApproximateArccosine(cosine);}
    float HeadingDegrees(float x,float z) override{return static_cast<float>(pal4::AngleConversion::ConvertToDegrees({x,0,z},*this));}
    float ClumpFacingDegrees(std::uint32_t) override{const auto m=InstanceMatrix({0,0,0},rotation);return static_cast<float>(pal4::AngleConversion::ConvertToDegrees({m[8],m[9],m[10]},*this));}
    std::uint32_t BeginActorMotion(const Position& a,const Position& b,float heading,std::uint32_t side) override{
        motion.BeginClimb({a.x,a.y,a.z},{b.x,b.y,b.z},heading,side);begun=true;return 0;
    }
    float InteractionThreshold(std::uint32_t) override{Unsupported();}
    std::string ReadCString(std::uint32_t) override{Unsupported();} void ConstructSnapshot(std::uint32_t) override{Unsupported();}
    void AssignSnapshotName(std::uint32_t,std::string_view) override{Unsupported();} std::uint32_t SnapshotType(std::uint32_t) override{Unsupported();}
    void SetBaseVisible(std::uint32_t,std::uint32_t) override{Unsupported();}
};
}
bool BeginSceneClimb(const pal4::BinaryXmlConfig& config,Point3 rotation,Point3 actor,ISceneClimbMotion& motion){
    Runtime runtime(config,rotation,motion);(void)pal4::GobClimb::BeginMotionFromConfig(0,{actor[0],actor[1],actor[2]},runtime);return runtime.begun;
}
}
