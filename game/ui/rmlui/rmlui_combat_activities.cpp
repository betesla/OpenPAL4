#include "rmlui_combat_activities.h"

#include "ui_frame_manager.h"
#include <stdexcept>
#include <utility>
#include <vector>

namespace pal4::sdl_game {
struct RmlCombatActivities::Impl {
    ::ChapterUiFrameManager frames;
    std::array<std::uint32_t,4> handlers{};
    std::vector<std::uint32_t> stack;
    bool bound{};

    explicit Impl(::ChapterUiInputServices& input):frames(input){stack.reserve(handlers.size());}
};

RmlCombatActivities::RmlCombatActivities(::ChapterUiInputServices& input):impl_(std::make_unique<Impl>(input)){}
RmlCombatActivities::~RmlCombatActivities(){try{Unbind();}catch(...){std::terminate();}}
void RmlCombatActivities::EnableFrameManager(){impl_->frames.SetEnabled(true);}
::ChapterUiFrameManager& RmlCombatActivities::Manager() noexcept{return impl_->frames;}

void RmlCombatActivities::Bind(Keys keys) {
    auto& p=*impl_;
    if(p.bound)throw std::logic_error("Combat activity input already bound");
    if(!keys[0] || !keys[1] || !keys[3] || keys[2])
        throw std::invalid_argument("Combat requires Main, Action and Ending keyboard activities");
    // Both original consoles (541BD0 and 54DA20) send repeat_action and
    // re_substitute. Only Main owns those live bindings here. Share exactly
    // those keys while Action is on top, never general navigation/confirm.
    keys[1]=[&p,main=keys[0],action=std::move(keys[1])](std::uint32_t key){
        if((key==19u || (key>=59u && key<=61u)) && !p.stack.empty() && p.stack.front()==p.handlers[0])
            return main(key);
        return action(key);
    };
    p.bound=true;
    try {
        for(std::size_t i=0;i<keys.size();++i) {
            if(!keys[i])continue;
            ::ChapterUiFrameManager::Handler handler;
            handler.on_push=handler.on_resume=handler.on_update=[] {return 1u;};
            handler.contains_top=handler.contains=[](std::uint32_t){return std::uint8_t{0};};
            handler.key=[&p,key=std::move(keys[i])](std::uint32_t event){
                return static_cast<std::uint8_t>(key(p.frames.Memory().ReadDword(event+16u)));
            };
            p.handlers[i]=p.frames.Register(std::move(handler));
        }
    } catch(...) {Unbind();throw;}
}
void RmlCombatActivities::Sync(const std::array<bool,4>& visible) {
    auto& p=*impl_;
    if(!p.bound)throw std::logic_error("Combat activity input is not bound");
    std::array<std::uint32_t,4> desired{};
    std::size_t count=0;
    for(std::size_t i=0;i<visible.size();++i)
        if(visible[i] && p.handlers[i])desired[count++]=p.handlers[i];

    std::size_t prefix=0;
    while(prefix<count && prefix<p.stack.size() && desired[prefix]==p.stack[prefix])++prefix;
    // Original Remove truncates at the handler. Remove from the top so a
    // surviving activity can be restored in order.
    while(p.stack.size()>prefix){(void)p.frames.Remove(p.stack.back());p.stack.pop_back();}
    for(auto i=prefix;i<count;++i){(void)p.frames.Push(desired[i]);p.stack.push_back(desired[i]);}
}
void RmlCombatActivities::Unbind() {
    auto& p=*impl_;
    if(!p.bound)return;
    Sync({});
    for(auto& id:p.handlers)if(id){p.frames.Unregister(id);id=0;}
    p.bound=false;
}
bool RmlCombatActivities::DispatchKey(std::uint32_t key) {
    auto& p=*impl_;
    return p.bound && p.frames.Enabled() && p.frames.DispatchKey(key);
}
void RmlCombatActivities::Advance(float elapsed){impl_->frames.Advance(elapsed);}
}
