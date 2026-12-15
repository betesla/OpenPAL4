#include "core/effects/effect_tasks.h"
#include "core/effects/effect_object_task_slot_resolver.h"
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace pal4;
using namespace pal4::portable;

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void Reject(F operation){bool rejected=false;try{operation();}catch(const std::exception&){rejected=true;}Check(rejected,"expected nested task binding rejection");}

BinaryXmlNode Config(std::string_view name,std::int32_t mode,float wait,float duration){
    BinaryXmlNode node;node.name=std::string(name);
    node.attributes={{"Attr_Class_Name",3,std::string(name)},
        {"Attr_Task_Wait_Mode",1,mode},{"Attr_Task_Wait_Time",2,wait},
        {"Attr_Task_Expect_Time",2,duration}};
    return node;
}

struct Nested final:EffectNestedTarget {
    static constexpr std::uint32_t object=0x710000u;
    bool message_capability{};
    unsigned starts{},pauses{},stops{},remaining_reads{},messages{};
    std::uint8_t loop_value{};
    std::int32_t message_id{};
    std::string_view message_text;
    std::uint32_t message_facet{};

    std::uint8_t Capabilities()const noexcept override{
        auto capabilities=static_cast<std::uint8_t>(EffectNestedCapability::Playback);
        if(message_capability)capabilities|=static_cast<std::uint8_t>(EffectNestedCapability::Message);
        return capabilities;
    }
    std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const override{
        Check(owner>0,"nested task owner is invalid");std::uint32_t facet{};
        Check(EffectObjectTaskSlotResolver::Resolve(object,task,facet),"original EffectObject task slot did not resolve");
        return facet;
    }
    void PlayEffect(std::uint32_t facet,std::uint8_t loop)override{
        Check(facet==object+36u,"PlayEffectTask did not use the original +36 facet");++starts;loop_value=loop;
    }
    float RemainingEffectTime(std::uint32_t facet)override{
        Check(facet==object+36u,"StopEffectTask did not use the original +36 facet");++remaining_reads;return 0.05f;
    }
    void StopEffect(std::uint32_t facet)override{
        Check(facet==object+36u,"StopEffectTask stop did not use the original +36 facet");++stops;
    }
    void PauseEffect(std::uint32_t facet)override{
        Check(facet==object+36u && starts==1 && stops==0,
              "PauseEffectTask did not dispatch to the live child playback facet");
        ++pauses;
    }
    std::int32_t ReadConfiguredId(std::uint32_t owner,std::string_view key,std::int32_t fallback)override{
        Check(owner>0&&key=="ID"&&fallback==-1,"MessageTask configured ID request changed");return 17;
    }
    void SendMessage(std::uint32_t facet,std::int32_t id,std::string_view text)override{
        Check(message_capability,"MessageTask bypassed its capability gate");message_facet=facet;message_id=id;message_text=text;++messages;
    }
};

EffectTaskBinding NestedBinding(BinaryXmlNode configuration,Nested& target){
    EffectTaskBinding binding;binding.configuration=std::move(configuration);binding.nested=&target;return binding;
}
}

int main(){try{
    Nested nested;nested.message_capability=true;
    auto play=Config("PlayEffectTask",2,0.0f,0.0f);
    play.attributes.push_back({"Attr_Task_PlayEffect_Loop",1,std::int32_t(0)});
    auto pause=Config("PauseEffectTask",2,0.05f,0.0f);
    auto stop=Config("StopEffectTask",1,0.0f,0.0f);
    stop.attributes.push_back({"Attr_Task_StopEffect_Smooth",1,std::int32_t(1)});
    auto message=Config("MessageTask",2,0.0f,0.0f);
    message.attributes.push_back({"Attr_Task_Message_What",3,std::string("ATK")});

    EffectTasks tasks({NestedBinding(std::move(play),nested),NestedBinding(std::move(pause),nested),
                       NestedBinding(std::move(stop),nested),NestedBinding(std::move(message),nested)});
    for(unsigned frame=0;frame<32&&!tasks.Finished();++frame)tasks.Advance(0.025f);
    Check(tasks.Finished(),"nested task sequence did not finish");
    Check(nested.starts==1&&nested.loop_value==0,"PlayEffectTask dispatch did not preserve loop config");
    Check(nested.pauses==1,"PauseEffectTask did not dispatch exactly once");
    Check(nested.remaining_reads==1&&nested.stops>0,"smooth StopEffectTask dispatch did not drain and stop playback");
    Check(nested.messages==1&&nested.message_id==17&&nested.message_text=="ATK", "MessageTask did not forward configured ID and text");
    Check(nested.message_facet==Nested::object+44u,"MessageTask did not use the original +44 facet");

    Nested first,second;
    first.message_capability=second.message_capability=true;
    auto first_message=Config("MessageTask",2,0.0f,0.0f);
    first_message.attributes.push_back({"Attr_Task_Message_What",3,std::string("FIRST")});
    auto second_message=Config("MessageTask",2,0.0f,0.0f);
    second_message.attributes.push_back({"Attr_Task_Message_What",3,std::string("SECOND")});
    // Both targets deliberately return the same local facet number.
    EffectTasks distinct({NestedBinding(Config("PlayEffectTask",2,0.0f,0.0f),first),
                          NestedBinding(Config("PlayEffectTask",2,0.0f,0.0f),second),
                          NestedBinding(std::move(first_message),first),
                          NestedBinding(std::move(second_message),second)});
    for(unsigned frame=0;frame<32&&!distinct.Finished();++frame)distinct.Advance(0.025f);
    Check(distinct.Finished()&&first.starts==1&&second.starts==1,"nested playback reached the wrong owner");
    Check(first.messages==1&&first.message_text=="FIRST"&&second.messages==1&&second.message_text=="SECOND",
          "nested message reached the wrong owner");

    Nested playback_only;
    Reject([&]{
        EffectTasks unavailable({NestedBinding(Config("MessageTask",2,0.0f,0.0f),playback_only)});
        unavailable.Advance(0.025f);
    });
    std::cout<<"nested PlayEffectTask, PauseEffectTask, StopEffectTask and MessageTask dispatch passed\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
