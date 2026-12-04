#include "ui_event_tree.h"
#include "core/objects/object_memory.h"
#include "ui/game/ui_event_tree.h"
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

struct ChapterUiEventTree::Impl final:pal4::IUiEventTreeRuntime {
    pal4::portable::ObjectMemory& memory;std::uint32_t tree,nil{},references{},next_key{1u};
    std::map<std::string,std::uint32_t,std::less<>> keys;
    std::map<std::uint32_t,Handler> handlers;
    Impl(pal4::portable::ObjectMemory& m,std::uint32_t manager):memory(m),tree(manager+260u){
        if(!manager)throw std::invalid_argument("UI event tree manager missing");
        (void)pal4::UiEventTree::Construct(tree,*this);
    }
    ~Impl() override{(void)pal4::UiEventTree::ClearAndRelease(tree,*this);if(!handlers.empty())std::terminate();}
    std::uint32_t Allocate(std::uint32_t bytes)override{return memory.Allocate(bytes);}
    std::uint32_t Free(std::uint32_t address)override{return memory.Free(address);}
    std::uint32_t ReadWord(std::uint32_t address)override{return memory.ReadDword(address);}
    void WriteWord(std::uint32_t address,std::uint32_t value)override{memory.WriteDword(address,value);}
    void WriteByte(std::uint32_t address,std::uint8_t value)override{memory.WriteByte(address,value);}
    std::uint8_t ReadByte(std::uint32_t address)override{return memory.ReadByte(address);}
    std::uint32_t SharedNil()override{return nil;}
    void SetSharedNil(std::uint32_t value)override{nil=value;}
    std::uint32_t ReferenceCount()override{return references;}
    void SetReferenceCount(std::uint32_t value)override{references=value;}
    std::uint32_t FirstElement(std::uint32_t t)override{if(t!=tree)throw std::invalid_argument("foreign UI event tree");return memory.ReadDword(memory.ReadDword(tree+4u));}
    std::uint32_t NewHandler(Handler handler){const auto token=memory.Allocate(4u);try{handlers.emplace(token,std::move(handler));}catch(...){(void)memory.Free(token);throw;}return token;}
    std::uint32_t CloneHandler(std::uint32_t handler)override{return handler?NewHandler(handlers.at(handler)):0u;}
    std::uint32_t CreateNode(std::uint32_t parent)override{const auto node=memory.Allocate(24u);memory.WriteDword(node+4u,parent);memory.WriteDword(node+20u,0u);return node;}
    std::uint32_t DeleteHandler(std::uint32_t token,std::uint32_t flags)override{
        if(flags!=1u || handlers.erase(token)!=1u)throw std::invalid_argument("foreign UI event handler");
        return memory.Free(token);
    }
    std::uint8_t InvokeHandler(std::uint32_t token,std::uint32_t argument)override{
        const auto handler=handlers.at(token);const std::array payload{memory.ReadDword(argument),memory.ReadDword(argument+4u)};return handler(payload);
    }
    std::uint32_t Key(std::string_view name){
        if(name.empty())throw std::invalid_argument("empty UI event key");
        const auto found=keys.find(name);if(found!=keys.end())return found->second;
        if(!next_key)throw std::overflow_error("UI event keys exhausted");
        const auto token=next_key++;keys.emplace(name,token);return token;
    }
    std::uint32_t Word(std::uint32_t value){const auto token=memory.Allocate(4u);memory.WriteDword(token,value);return token;}
};
ChapterUiEventTree::ChapterUiEventTree(pal4::portable::ObjectMemory& memory,std::uint32_t manager):impl_(std::make_unique<Impl>(memory,manager)){}
ChapterUiEventTree::~ChapterUiEventTree()=default;
void ChapterUiEventTree::Register(std::string_view name,Handler handler){
    auto& p=*impl_;if(!handler)throw std::invalid_argument("UI event handler missing");
    struct Guard{Impl& p;std::uint32_t key{},handler{},slot{};~Guard(){if(handler)(void)p.DeleteHandler(handler,1u);if(slot)(void)p.memory.Free(slot);if(key)(void)p.memory.Free(key);}} guard{p};
    guard.key=p.Word(p.Key(name));guard.handler=p.NewHandler(std::move(handler));guard.slot=p.Word(guard.handler);
    (void)pal4::UiEventTree::InsertOrReplace(p.tree,guard.key,guard.slot,p);
}
bool ChapterUiEventTree::Remove(std::string_view name){
    auto& p=*impl_;const auto it=p.keys.find(name);if(it==p.keys.end())return false;
    const auto node=pal4::UiEventTree::FindNode(p.tree,it->second,p);const auto head=p.memory.ReadDword(p.tree+4u);
    if(node==head || p.memory.ReadDword(node+12u)!=it->second)return false;
    (void)pal4::UiEventTree::Erase(p.tree,node,p);return true;
}
std::uint8_t ChapterUiEventTree::Dispatch(std::string_view name,const std::array<std::uint32_t,2>& payload){
    auto& p=*impl_;const auto found=p.keys.find(name);if(found==p.keys.end())return 0u;
    struct Guard{Impl& p;std::uint32_t key{},args{};~Guard(){if(args)(void)p.memory.Free(args);if(key)(void)p.memory.Free(key);}} guard{p};
    guard.key=p.Word(found->second);guard.args=p.memory.Allocate(8u);p.memory.WriteDword(guard.args,payload[0]);p.memory.WriteDword(guard.args+4u,payload[1]);
    return pal4::UiEventTree::Process(p.tree,guard.key,guard.args,p);
}
