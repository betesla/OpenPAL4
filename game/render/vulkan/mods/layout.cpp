#include "compiler.h"
#include <spirv-tools/libspirv.h>
#include <spirv/unified1/spirv.hpp>
#include <array>
#include <map>
#include <stdexcept>

namespace pal4::vkmods {
namespace {
using Id=std::uint32_t;
using Words=std::span<const Id>;
[[noreturn]] void Reject(const std::string& reason){throw std::runtime_error("render.layout: "+reason);}
struct Variable {Id type,id,storage;};
struct Reflection {
    std::map<Id,Words> types;
    std::map<std::pair<Id,Id>,Id> attributes,offsets;
    std::vector<Variable> variables;
    std::vector<Id> booleans;
    unsigned fragments{},specializations{};
    Words Type(Id id,spv::Op op) const {
        const auto item=types.find(id);
        if(item==types.end() || (item->second[0]&0xffffu)!=op)Reject("unexpected type "+std::to_string(id));
        return item->second;
    }
    Id Attribute(Id id,spv::Decoration key) const {
        auto it=attributes.find({id,key});
        if(it==attributes.end())Reject("missing binding or location");
        return it->second;
    }
    void Float(Id id) const {if(Type(id,spv::OpTypeFloat)[2]!=32)Reject("expected f32");}
    void Scan(Words words){
        while(!words.empty()){
            const auto count=words.front()>>16;
            if(!count || count>words.size())Reject("bad instruction length");
            const auto instruction=words.first(count);
            switch(instruction[0]&0xffffu){
            case spv::OpCapability:
                // Atomic-v1 has no optional logical-device feature contract.
                // A valid SPIR-V module requesting e.g. Float64 is not proof
                // that the game enabled that feature on this VkDevice.
                if(instruction[1]!=spv::CapabilityShader && instruction[1]!=spv::CapabilityImageQuery &&
                   instruction[1]!=spv::CapabilityDerivativeControl)
                    Reject("unsupported device capability "+std::to_string(instruction[1]));
                break;
            case spv::OpExecutionMode:
                if(instruction[2]!=spv::ExecutionModeOriginUpperLeft)
                    Reject("unexpected fragment execution mode "+std::to_string(instruction[2]));
                break;
            case spv::OpEntryPoint:
                if(instruction[1]!=spv::ExecutionModelFragment || instruction[3]!=0x6e69616du ||
                   count<5 || instruction[4]!=0)Reject("expected fragment main");
                ++fragments;break;
            case spv::OpTypePointer:case spv::OpTypeFloat:case spv::OpTypeInt:
            case spv::OpTypeStruct:case spv::OpTypeVector:case spv::OpTypeSampledImage:case spv::OpTypeImage:
                types.emplace(instruction[1],instruction);break;
            case spv::OpVariable:variables.push_back({instruction[1],instruction[2],instruction[3]});break;
            case spv::OpDecorate:
                if(instruction[2]==spv::DecorationSpecId)++specializations;
                if((instruction[2]==spv::DecorationComponent || instruction[2]==spv::DecorationIndex) &&
                   count>=4 && instruction[3]!=0)Reject("unexpected component or output index");
                if(count>=4)attributes[{instruction[1],instruction[2]}]=instruction[3];
                break;
            case spv::OpMemberDecorate:
                if(instruction[3]==spv::DecorationOffset)offsets[{instruction[1],instruction[2]}]=instruction[4];
                break;
            case spv::OpSpecConstantFalse:booleans.push_back(instruction[2]);break;
            default:break;
            }
            words=words.subspan(count);
        }
    }
    void Check() const {
        if(fragments!=1 || specializations!=1 || booleans.size()!=1 || Attribute(booleans.front(),spv::DecorationSpecId))
            Reject("shadow specialization must be bool id 0");
        unsigned descriptors=0,inputs=0,outputs=0,push=0;
        for(const auto& variable:variables){
            const auto id=variable.id;
            const auto pointer=Type(variable.type,spv::OpTypePointer);
            const auto type=pointer[3];
            switch(variable.storage){
            case spv::StorageClassInput:case spv::StorageClassOutput:{
                const bool input=variable.storage==spv::StorageClassInput;
                if(attributes.contains({id,spv::DecorationBuiltIn})){
                    if(!input || Attribute(id,spv::DecorationBuiltIn)!=spv::BuiltInFragCoord)
                        Reject("unexpected built-in");
                    break;
                }
                const auto location=Attribute(id,spv::DecorationLocation);
                if(location>(input?3u:0u))Reject("location "+std::to_string(location));
                const auto vector=Type(type,spv::OpTypeVector);
                Float(vector[2]);
                if(vector[3]!=(location==1 || location==2?2u:4u))Reject("varying width");
                auto& mask=input?inputs:outputs;
                if(mask&(1u<<location))Reject("duplicate location");
                mask|=1u<<location;
                break;
            }
            case spv::StorageClassUniformConstant:{
                const auto set=Attribute(id,spv::DecorationDescriptorSet);
                const auto binding=Attribute(id,spv::DecorationBinding);
                if(set>1 || binding!=0 || (descriptors&(1u<<set)))
                    Reject("unexpected descriptor set="+std::to_string(set)+" binding="+std::to_string(binding));
                const auto image=Type(Type(type,spv::OpTypeSampledImage)[2],spv::OpTypeImage);
                Float(image[2]);
                if(image[3]!=spv::Dim2D || image[4] || image[5] || image[6] || image[7]!=1)
                    Reject("expected sampler2D");
                descriptors|=1u<<set;
                break;
            }
            case spv::StorageClassPushConstant:{
                const auto fields=Type(type,spv::OpTypeStruct);
                if(fields.size()!=14 || ++push!=1)Reject("expected 12 fragment push fields");
                for(unsigned i=0;i<12;++i){
                    const auto it=offsets.find({type,i});
                    if(it==offsets.end() || it->second!=80u+i*4u)Reject("push offset "+std::to_string(i));
                    if(i<9)Float(fields[2+i]);
                    else {
                        const auto word=Type(fields[2+i],spv::OpTypeInt);
                        if(word[2]!=32 || word[3]!=1)Reject("expected signed flag word");
                    }
                }
                break;
            }
            case spv::StorageClassFunction:case spv::StorageClassPrivate:break;
            default:Reject("unexpected storage class "+std::to_string(variable.storage));
            }
        }
        if(inputs!=15 || outputs!=1 || descriptors!=3 || push!=1)Reject("incomplete atomic interface");
    }
};
}

void ValidateAtomic(std::span<const std::uint32_t> words){
    if(words.size()<5 || words.size()>1024*1024 || words[0]!=spv::MagicNumber || words[3]>1024*1024)
        Reject("invalid SPIR-V envelope");
    const auto context=spvContextCreate(SPV_ENV_VULKAN_1_0);
    if(!context)Reject("SPIRV-Tools unavailable");
    spv_diagnostic diagnostic=nullptr;
    const auto valid=spvValidateBinary(context,words.data(),words.size(),&diagnostic);
    const auto message=diagnostic?std::string(diagnostic->error):std::string{};
    spvDiagnosticDestroy(diagnostic);
    spvContextDestroy(context);
    if(valid!=SPV_SUCCESS)Reject("invalid SPIR-V "+message);
    Reflection reflection;
    reflection.Scan(words.subspan(5));
    reflection.Check();
}
} // namespace pal4::vkmods
