#include "core/scripting/csb_execution.h"
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
void Check(bool value){if(!value)throw std::runtime_error("script failure diagnostic contract");}
int main(){try{
    auto module=std::make_shared<CsbModule>();CsbFunction parent,child;
    parent.name="func2000";parent.id=2000;parent.result.token=69;
    parent.instructions={{0,0,12,5,1},{5,5,13,1,0}};
    child.name="func2006";child.id=2006;child.result.token=69;
    for(unsigned i=0;i<77;++i)child.instructions.push_back({i,i,0,1,0});
    child.instructions.push_back({77,77,255,1,0});module->functions={parent,child};
    ScriptGlobals globals{};struct Services:IScriptServices {unsigned calls{};ScriptResponse Invoke(const ScriptCall&)override{++calls;return {};}} services;
    CsbExecution execution(module,"func2000",globals,services);
    Check(execution.Execute()==ScriptState::failed);
    Check(execution.Error().find("func2006 at instruction 77: legacy opcode not yet supported: 255")!=std::string::npos);
    const auto frames=execution.DebugFrames();Check(frames.size()==2);
    Check(frames[0].function=="func2000" && frames[1].function_id==2006);
    Check(frames[1].instruction==77 && frames[1].bytecode_offset==77 && frames[1].opcode==255);
    Check(execution.DebugFrames().size()==2 && services.calls==0);
    for(auto value:globals)Check(value==0);
    std::cout<<"nested CSB failure function/instruction/opcode survive cleanup without executing services\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
