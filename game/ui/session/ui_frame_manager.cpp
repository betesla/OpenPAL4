#include "ui_frame_manager.h"
#include "ui_event_tree.h"
#include "core/scripting/event_handler_array.h"
#include <cmath>
#include <map>
#include <stdexcept>
#include <utility>

struct ChapterUiFrameManager::Impl final : pal4::IEventHandlerArrayRuntime,pal4::IGlobalKeyDownRuntime {
    pal4::portable::ObjectMemory memory;
    std::uint32_t manager{},event{};
    std::unique_ptr<pal4::portable::TimedCallbackOwner> timer;
    std::unique_ptr<ChapterUiEventTree> events;
    ChapterUiInputServices& services;
    std::map<std::uint32_t,Handler> handlers;
    bool dispatching{};
    explicit Impl(ChapterUiInputServices& s):services(s){
        manager=memory.Allocate(548);event=memory.Allocate(20);
        timer=std::make_unique<pal4::portable::TimedCallbackOwner>(memory,manager+416u);
        events=std::make_unique<ChapterUiEventTree>(memory,manager);
    }
    ~Impl(){
        events.reset();timer.reset();
        (void)memory.Free(memory.ReadDword(manager+312u));
        for(const auto& [id,handler]:handlers){(void)handler;(void)memory.Free(id);}
        (void)memory.Free(event);(void)memory.Free(manager);
    }
    std::uint32_t ReadWord(std::uint32_t a)override{return memory.ReadDword(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{memory.WriteDword(a,v);}
    std::uint32_t Allocate(std::uint32_t n)override{return memory.Allocate(n);}
    void Free(std::uint32_t a)override{(void)memory.Free(a);}
    std::uint32_t InvokeVirtual(std::uint32_t id,std::uint32_t slot)override{
        auto& h=handlers.at(id);auto f=slot==12?h.on_push:slot==16?h.on_resume:slot==20?h.on_update:std::function<std::uint32_t()>{};
        if(!f)throw std::logic_error("unbound UI activity virtual");
        return f();
    }
    std::uint8_t InvokePredicate(std::uint32_t id,std::uint32_t slot,std::uint32_t e)override{
        auto& h=handlers.at(id);auto f=slot==0?h.key:slot==4?h.contains_top:slot==8?h.contains:std::function<std::uint8_t(std::uint32_t)>{};
        if(!f)throw std::logic_error("unbound UI activity predicate");
        return f(e);
    }
    std::uint32_t CurrentModeObject()override{return services.CurrentModeObject();}
    std::uint32_t QueryMode(std::uint32_t v)override{return services.QueryMode(v);}
    std::uint32_t UiManager()override{return manager;}
    std::uint32_t BinkPlayer()override{return services.BinkPlayer();}
    bool BinkIsPlaying(std::uint32_t v)override{return services.BinkIsPlaying(v);}
    void CloseVideo(std::uint32_t v)override{services.CloseVideo(v);}
    std::uint8_t InvokeLastHandler(std::uint32_t h,std::uint32_t e)override{return InvokePredicate(h,0,e);}
    void CaptureScreenshot()override{services.CaptureScreenshot();}
    bool IsTimerFrameVisible(std::uint32_t m)override{return services.IsTimerFrameVisible(m);}
    void DispatchTimerEvent(std::uint32_t m,std::uint32_t k,std::uint32_t a,std::uint32_t f)override{services.DispatchTimerEvent(m,k,a,f);}
    std::uint32_t FindFrame(std::uint32_t m,std::uint32_t k)override{return services.FindFrame(m,k);}
    std::uint32_t CreateDocument()override{return services.CreateDocument();}
    std::uint32_t FindAttribute(std::uint32_t d,std::string_view n)override{return services.FindAttribute(d,n);}
    void SetAttributeInt(std::uint32_t a,std::uint32_t v)override{services.SetAttributeInt(a,v);}
    void AddAttributeInt(std::uint32_t d,std::string_view n,std::uint32_t v)override{services.AddAttributeInt(d,n,v);}
    void ChangeGameState(std::uint32_t s,std::uint32_t d)override{services.ChangeGameState(s,d);}
    void DestroyDocument(std::uint32_t d)override{services.DestroyDocument(d);}
};
ChapterUiFrameManager::ChapterUiFrameManager(ChapterUiInputServices& s):impl_(std::make_unique<Impl>(s)){}
ChapterUiFrameManager::~ChapterUiFrameManager()=default;
pal4::portable::ObjectMemory& ChapterUiFrameManager::Memory()noexcept{return impl_->memory;}
pal4::portable::TimedCallbackOwner& ChapterUiFrameManager::Timer()noexcept{return *impl_->timer;}
ChapterUiEventTree& ChapterUiFrameManager::Events()noexcept{return *impl_->events;}
std::uint32_t ChapterUiFrameManager::Address()const noexcept{return impl_->manager;}
void ChapterUiFrameManager::SetEnabled(bool v){impl_->memory.WriteByte(impl_->manager+545u,v?1:0);}
bool ChapterUiFrameManager::Enabled()const{return impl_->memory.ReadByte(impl_->manager+545u)!=0;}
std::uint32_t ChapterUiFrameManager::Register(Handler handler){
    if(!handler.on_push||!handler.on_resume||!handler.on_update||!handler.key||!handler.contains_top||!handler.contains)
        throw std::invalid_argument("UI activity requires all actual handler callbacks");
    auto& s=*impl_;const auto id=s.memory.Allocate(4);try{s.handlers.emplace(id,std::move(handler));}
    catch(...){(void)s.memory.Free(id);throw;}
    return id;
}
std::uint32_t ChapterUiFrameManager::Push(std::uint32_t id){auto& s=*impl_;if(!s.handlers.contains(id))throw std::invalid_argument("foreign UI activity");return pal4::EventHandlerArray::Insert(s.manager+308u,id,s);}
std::uint32_t ChapterUiFrameManager::Remove(std::uint32_t id){auto& s=*impl_;if(!s.handlers.contains(id))throw std::invalid_argument("foreign UI activity");return pal4::EventHandlerArray::Remove(s.manager+308u,id,s);}
std::uint32_t ChapterUiFrameManager::NotifyActiveHandlers(){auto& s=*impl_;return pal4::EventHandlerArray::ForEach(s.manager+308u,s);}
void ChapterUiFrameManager::Unregister(std::uint32_t id){
    auto& s=*impl_;const auto begin=s.memory.ReadDword(s.manager+312u),end=s.memory.ReadDword(s.manager+316u);
    for(auto cursor=begin;cursor!=end;cursor+=4u)if(s.memory.ReadDword(cursor)==id)throw std::logic_error("active UI activity cannot be retired");
    if(!s.handlers.erase(id))throw std::invalid_argument("foreign UI activity");
    (void)s.memory.Free(id);
}
std::uint32_t ChapterUiFrameManager::Active()const{auto& s=*impl_;return pal4::EventHandlerArray::GetLast(s.manager+308u,s);}
bool ChapterUiFrameManager::DispatchKey(std::uint32_t key){
    auto& s=*impl_;if(s.dispatching)throw std::logic_error("UI key dispatch reentered");
    s.memory.WriteDword(s.event+16u,key);s.dispatching=true;
    struct Guard{bool& active;~Guard(){active=false;}} guard{s.dispatching};
    return pal4::GlobalKeyDownHandler::Process(s.manager+308u,s.event,s)!=0;
}
bool ChapterUiFrameManager::DispatchKeyUp(std::uint32_t key){
    auto& s=*impl_;if(s.dispatching)throw std::logic_error("UI key dispatch reentered");
    s.memory.WriteDword(s.event+16u,key);s.dispatching=true;
    struct Guard{bool& active;~Guard(){active=false;}} guard{s.dispatching};
    return pal4::EventHandlerArray::Contains(s.manager+308u,s.event,s);
}
void ChapterUiFrameManager::Advance(float elapsed){
    if(!std::isfinite(elapsed)||elapsed<0)throw std::invalid_argument("invalid UI frame time");
    impl_->timer->Update(elapsed);
}
