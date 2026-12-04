#include "diagnostics/comparison_movement_trace.h"
#include <string>
int main(int argc,char** argv){
    if(argc!=2)return 1;
    const std::filesystem::path root(argv[1]);std::filesystem::create_directories(root);
    const auto file=root/("movement-"+std::to_string(_getpid())+".jsonl");std::filesystem::remove(file);
    _putenv_s("PAL4_COMPARE_MOVEMENT_TRACE_DIR",root.string().c_str());
    _putenv_s("PAL4_COMPARE_MOVEMENT_TRACE_IDS","7,9");
    std::array<std::uint32_t,56> helper{};helper[0]=0x842ae8u;helper[22]=7;
    const auto address=reinterpret_cast<std::uint32_t>(helper.data());
    if(!pal4::MovementTraceSelected(address))return 2;
    helper[22]=8;if(pal4::MovementTraceSelected(address))return 3;helper[22]=7;
    std::array<std::uint32_t,5> sphere{1,2,3,4,5};const auto saved=sphere;
    const std::uint32_t candidate=reinterpret_cast<std::uint32_t>(sphere.data());
    std::array<std::uint32_t,3> output{1,2,3};
    {
        pal4::ComparisonMovementTraceScope outer(address,"update",.017f,{&candidate,1},false);
        {
            pal4::ComparisonMovementTraceScope inner(address,"collision",3.f,{},true,output.data());
            helper[1]=123;output[0]=4;
        }
        if(pal4::movement_trace_parent!=1 || helper[1]!=123 || sphere!=saved)return 4;
    }
    if(pal4::movement_trace_parent)return 5;
    try{
        pal4::ComparisonMovementTraceScope aborted(address,"aborted",0.f,{},false);
        throw std::runtime_error("test");
    }catch(const std::runtime_error&){}
    if(pal4::movement_trace_parent)return 6;
    std::ifstream in(file);std::string first,second,third;
    std::getline(in,first);std::getline(in,second);std::getline(in,third);
    if(first.find("\"parent\":1")==std::string::npos || first.find("\"output\":[4,2,3]")==std::string::npos ||
       second.find("\"before\":[8661736,0,")==std::string::npos ||
       second.find("\"candidate_count\":1,\"captured\":1")==std::string::npos ||
       third.find("\"aborted\":1")==std::string::npos)return 7;
    _putenv_s("PAL4_COMPARE_MOVEMENT_TRACE_DIR","");
    pal4::ComparisonMovementTraceScope disabled(0,"disabled",0.f,{},false);
    return 0;
}
