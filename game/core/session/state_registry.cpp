#include "core/session/state_registry.h"
#include "core/effects/frame_deferred.h"
#include "core/combat/combat_runtime_owner.h"
#include "core/session/pal_game_iv_state_registry.h"
#include "core/session/pal_game_iv_state_transition.h"
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>

namespace pal4::portable {
struct ChapterStateRegistry::Impl final : IPalGameIVStateRegistryRuntime,IPalGameIVStateRuntime {
    static constexpr std::uint32_t game=0x1000u,ui=0x2000u;
    struct Entry {std::shared_ptr<IChapterState> state;CombatStateOwnerGeneration generation;};
    IChapterStateHost& host;
    std::map<std::uint32_t,Entry> entries;
    std::map<std::uint32_t,std::uint32_t> words;
    PalGameIVStateLabels labels;
    std::uint32_t next_entry{0x10000u},next_node{0x10000000u},head{},current{};
    CombatStateOwnerGeneration next_generation{1};
    bool transitioning{},updating{},rendering{},closed{},faulted{},left{},current_active{};
    explicit Impl(IChapterStateHost& value):host(value){}
    Entry& Get(std::uint32_t token){return entries.at(token);}
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==game+0x188u)return head;
        if(address==game+0x18cu)return current;
        return words.at(address);
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        if(address==game+0x188u){head=value;return;}
        if(address==game+0x18cu){(void)Get(value);current=value;current_active=true;return;}
        words.at(address)=value;
    }
    std::uint32_t Allocate(std::uint32_t bytes) override {
        if(bytes!=8 || next_node>0xfffffff7u)throw std::overflow_error("state node handle space exhausted");
        const auto node=next_node;next_node+=8;words.emplace(node,0);try{words.emplace(node+4,0);}catch(...){words.erase(node);throw;}return node;
    }
    std::uint32_t Free(std::uint32_t node) override {if(words.erase(node)!=1 || words.erase(node+4)!=1)throw std::logic_error("invalid state node");return 0;}
    std::uint32_t StateId(std::uint32_t state) override{return Get(state).state->Id();}
    void DeleteState(std::uint32_t state,std::uint32_t flags) override {
        if(flags!=1 || entries.erase(state)!=1)throw std::logic_error("invalid registered state retirement");
    }
    std::uint32_t EmptyCleanupResult() override{return 0;}
    void RegisterAtExit(std::uint32_t callback) override{host.RegisterStateLabelCleanup(callback);}
    std::uint32_t FindEntry(std::uint32_t owner,std::uint32_t id) override{return PalGameIVStateRegistry::FindEntryById(owner,id,*this);}
    void Leave(std::uint32_t state,std::uint32_t next) override{left=true;Get(state).state->Leave(next);current_active=false;}
    std::uint32_t UiFrameManager() override{return ui;}
    void SetCursor(std::uint32_t slot,std::string_view resource) override{
        if(slot!=ui+0x114u || resource!="default.cur")throw std::logic_error("invalid state cursor request");host.SetDefaultCursor();
    }
    void LogExchange(std::string_view from,std::string_view to,std::uint32_t line) override{host.LogStateExchange(from,to,line);}
    bool Enter(std::uint32_t state,std::uint32_t previous,std::uint32_t argument) override{return Get(state).state->Enter(previous,argument);}
    std::uint32_t TimeGetTime() override{return host.TimeGetTime();}
    void WriteGameStateWord(std::uint32_t offset,std::uint32_t value) override{host.WriteGameStateWord(offset,value);}
};
ChapterStateRegistry::ChapterStateRegistry(IChapterStateHost& host):impl_(std::make_unique<Impl>(host)){}
ChapterStateRegistry::~ChapterStateRegistry(){try{Shutdown();}catch(...){std::terminate();}}
CombatStateOwnerGeneration ChapterStateRegistry::Register(std::shared_ptr<IChapterState> state){
    auto& p=*impl_;
    if(p.closed || p.faulted || p.transitioning || p.updating || p.rendering || !state || state->Id()>=13)
        throw std::logic_error("state registration unavailable");
    if(!p.next_generation || p.next_entry>=0x10000000u)throw std::overflow_error("state identity exhausted");
    const auto token=p.next_entry;p.next_entry+=4;const auto generation=p.next_generation++;
    p.entries.emplace(token,Impl::Entry{std::move(state),generation});
    try{if(!PalGameIVStateRegistry::AddEntry(Impl::game,token,p))throw std::logic_error("duplicate state ID");}
    catch(...){p.entries.erase(token);throw;}
    return generation;
}
bool ChapterStateRegistry::IsRegistered(std::uint32_t id,CombatStateOwnerGeneration generation) const {
    for(const auto& [token,entry]:impl_->entries){(void)token;if(entry.state->Id()==id && entry.generation==generation)return true;}return false;
}
bool ChapterStateRegistry::Matches(std::uint32_t id,CombatStateOwnerGeneration generation,const IChapterState* state) const {
    for(const auto& [token,entry]:impl_->entries){(void)token;if(entry.state.get()==state && entry.state->Id()==id && entry.generation==generation)return true;}return false;
}
std::optional<std::uint32_t> ChapterStateRegistry::CurrentStateId() const {
    return impl_->current?std::optional{impl_->entries.at(impl_->current).state->Id()}:std::nullopt;
}
bool ChapterStateRegistry::Faulted() const noexcept { return impl_->faulted; }
const IChapterState* ChapterStateRegistry::CurrentStateIdentity() const {
    return impl_->current ? impl_->entries.at(impl_->current).state.get() : nullptr;
}
bool ChapterStateRegistry::Transition(std::uint32_t id,std::uint32_t argument){
    auto& p=*impl_;
    if(p.closed || p.faulted || p.transitioning || p.rendering)throw std::logic_error("state transition unavailable");
    struct Guard{bool& value;~Guard(){value=false;}} guard{p.transitioning};p.transitioning=true;
    p.left=false;
    try{const auto result=PalGameIVStateTransition::Initialize(Impl::game,id,argument,p.labels,p);if(!result && p.left)p.faulted=true;return result;}
    catch(...){p.faulted=true;throw;}
}
std::uint32_t ChapterStateRegistry::Update(float elapsed){
    auto& p=*impl_;
    if(p.closed || p.faulted || !p.current || p.transitioning || p.updating || p.rendering || !std::isfinite(elapsed) || elapsed<0)
        throw std::logic_error("state update unavailable");
    struct Guard{bool& value;~Guard(){value=false;}} guard{p.updating};p.updating=true;
    try{return p.Get(p.current).state->Update(elapsed);}catch(...){p.faulted=true;throw;}
}
ChapterStateRegistry::FrameUpdate ChapterStateRegistry::UpdateFrame(float elapsed){
    const auto* const state=CurrentStateIdentity();
    const auto result=Update(elapsed);
    return {result,state==CurrentStateIdentity()};
}
void ChapterStateRegistry::Render(std::uint32_t frame){
    auto& p=*impl_;
    if(p.closed || p.faulted || !p.current || !frame || p.transitioning || p.updating || p.rendering)
        throw std::logic_error("state render unavailable");
    struct Guard{bool& value;~Guard(){value=false;}} guard{p.rendering};p.rendering=true;
    try{p.Get(p.current).state->Render(frame);}
    catch(const FrameDeferred&){throw;} // No display image acquired; keep the entered state.
    catch(...){p.faulted=true;throw;}
}
void ChapterStateRegistry::LeaveFaulted(std::uint32_t next){
    if(!impl_->faulted)throw std::logic_error("faulted state cleanup unavailable");
    LeaveForShutdown(next);
}
void ChapterStateRegistry::LeaveForShutdown(std::uint32_t next){
    auto& p=*impl_;
    if(p.closed || p.transitioning || p.updating || p.rendering)
        throw std::logic_error("state cleanup unavailable");
    struct Guard{bool& value;~Guard(){value=false;}} guard{p.transitioning};p.transitioning=true;
    if(p.current_active){
        auto& state=*p.Get(p.current).state;
        if(state.NeedsLeave())state.Leave(next);
        if(state.NeedsLeave())throw std::logic_error("state still needs Leave");
        p.current_active=false;
    }
}
std::shared_ptr<IChapterState> ChapterStateRegistry::TransferLogoForShutdown(const IChapterState& expected){
    auto& p=*impl_;
    if(p.closed || p.faulted || p.transitioning || p.updating || p.rendering || !p.current_active ||
       !p.current || expected.Id()!=0u || p.Get(p.current).state.get()!=&expected || !expected.NeedsLeave())
        throw std::logic_error("Logo transfer requires the expected active state and an idle chapter registry");
    for(const auto& [token,entry]:p.entries){
        if(token!=p.current && !entry.state->CanRetire())
            throw std::logic_error("Logo transfer requires all other state owners to retire");
    }
    auto logo=p.Get(p.current).state;
    (void)PalGameIVStateRegistry::Cleanup(Impl::game,p);
    PalGameIVStateTransition::Cleanup(p.labels);
    p.current=0;p.current_active=false;p.closed=true;
    return logo;
}
void ChapterStateRegistry::Shutdown(){
    auto& p=*impl_;if(p.closed)return;
    if(p.transitioning || p.updating || p.rendering)throw std::logic_error("state registry is dispatching");
    for(const auto& [token,entry]:p.entries){(void)token;if(!entry.state->CanRetire())throw std::logic_error("state owner is still active");}
    (void)PalGameIVStateRegistry::Cleanup(Impl::game,p);PalGameIVStateTransition::Cleanup(p.labels);
    p.current=0;p.closed=true;
}
ChapterCombatState::ChapterCombatState(ChapterStateRegistry& registry,IChapterStateHost& host):registry_(registry),host_(host){
    if(&registry.impl_->host!=&host)throw std::invalid_argument("Combat and PALGameIV hosts differ");
}
void ChapterCombatState::Prepare(CombatStateOwnerGeneration generation){
    if(generation_ || !registry_.Matches(3,generation,this))throw std::logic_error("invalid Combat state registration");
    host_.ValidateCombatServices();generation_=generation;
}
void ChapterCombatState::Bind(CombatStateOwnerGeneration generation,CombatRuntimeOwner& owner){
    ValidateRegisteredCombatOwner(generation,3);
    if(owner_ || owner.OwnerGeneration()!=generation || !owner.UsesReadiness(*this))
        throw std::logic_error("Combat state owner identity mismatch");
    owner_=&owner;
}
void ChapterCombatState::Unbind(){
    if(!CanRetire() || registry_.IsRegistered(3,generation_))throw std::logic_error("Combat state is still registered or active");
    if(owner_ && owner_->StatePhase()!=CombatStateLifecycleBridge::Phase::Retired)
        throw std::logic_error("Combat owner is not retired");
    owner_=nullptr;
}
void ChapterCombatState::AcknowledgeFaultCleanup(){
    if(!needs_fault_cleanup_ || entered_ || !owner_ || owner_->WorldLoaded())
        throw std::logic_error("Combat fault cleanup is incomplete");
    host_.ValidateCombatCleanup();needs_fault_cleanup_=false;
}
void ChapterCombatState::ValidateRegisteredCombatOwner(CombatStateOwnerGeneration generation,std::uint32_t state) const {
    if(state!=3 || generation!=generation_ || !registry_.Matches(state,generation,this))throw std::logic_error("Combat state registration mismatch");
    host_.ValidateCombatServices();
}
bool ChapterCombatState::IsRegisteredCombatOwner(CombatStateOwnerGeneration generation,std::uint32_t state) const {
    return state==3 && generation==generation_ && registry_.Matches(state,generation,this);
}
bool ChapterCombatState::Enter(std::uint32_t previous,std::uint32_t argument){
    if(!owner_)throw std::logic_error("Combat owner is unbound");
    try{entered_=owner_->Enter(generation_,previous,argument);if(!entered_)needs_fault_cleanup_=true;return entered_;}
    catch(...){needs_fault_cleanup_=true;throw;}
}
void ChapterCombatState::Leave(std::uint32_t next){
    if(!owner_)throw std::logic_error("Combat owner is unbound");
    try{owner_->Leave(generation_,next);entered_=false;}
    catch(...){
        if(owner_->StatePhase()==CombatStateLifecycleBridge::Phase::Ready)entered_=false;
        needs_fault_cleanup_=true;throw;
    }
}
std::uint32_t ChapterCombatState::Update(float elapsed){
    if(!owner_)throw std::logic_error("Combat owner is unbound");
    try{return owner_->Update(generation_,elapsed);}catch(...){needs_fault_cleanup_=true;throw;}
}
void ChapterCombatState::Render(std::uint32_t frame){
    if(!owner_)throw std::logic_error("Combat owner is unbound");
    try{owner_->Render(generation_,frame);}
    catch(const FrameDeferred&){throw;}
    catch(...){needs_fault_cleanup_=true;throw;}
}
bool ChapterCombatState::CanRetire() const noexcept {
    return !entered_ && !needs_fault_cleanup_ && (!owner_ || !owner_->WorldLoaded());
}
}
