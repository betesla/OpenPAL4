#include "core/mods/story_dialogue.h"
#include "core/scripting/story_choice.h"
#include <iostream>
int main(){
    using namespace pal4::portable;
    using namespace pal4::story;
    auto check=[](bool x){if(!x)throw std::runtime_error("choice test failed");};
    auto doc=Json::parse(R"({"op":"choice","question":"?","cancel":1,"options":[{"text":"a","to":"accept"},{"text":"b","to":"decline"}]})");
    ValidateChoice(doc);
    doc["cancel"]=2;
    bool rejected=false;
    try{ValidateChoice(doc);}catch(const std::invalid_argument&){rejected=true;}
    check(rejected);
    StoryChoice owner;
    std::uint64_t seq{};
    auto invoke=[&](int op,ScriptValue value){
        ScriptCall c{op,17,{value}};return owner.Invoke({{1,++seq},c});
    };
    invoke(162,std::string("original"));
    for(int answer:{0,1}){
        StoryChoiceView prior;
        owner.ExchangeInactive(prior);
        invoke(162,std::string("one"));invoke(162,std::string("two"));
        invoke(206,std::int32_t(1));
        check(invoke(307,std::string("question")).suspend);
        auto id=owner.View().id;
        check(!owner.Choose(id-1,0) && !owner.TakeCompletion());
        check(answer==0?owner.Choose(id,0):owner.CancelSelection(id));
        check(owner.TakeCompletion()==ScriptToken{1,seq} && !owner.TakeCompletion());
        check(owner.View().last_selection==answer);
        owner.ExchangeInactive(prior);
        check(owner.View().id==id && owner.View().last_selection==-1 && owner.View().options.at(0)=="original");
    }
    std::cout<<"story native choices ok\n";
}
