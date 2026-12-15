#include "ending_tasks.h"
#include "combat_ending_window_port.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_player_model.h"
#include "media/audio/sound.h"
#include "core/combat/combat_console_element_factory.h"
#include "core/combat/combat_result_move.h"
#include "core/combat/combat_result_audio.h"
#include "core/combat/combat_result_experience_updater.h"
#include "core/combat/combat_result_sound_element.h"
#include "core/combat/combat_result_task_actions.h"
#include "core/session/game_data_role_database.h"
#include "core/tasks/gom_task_base.h"
#include "core/tasks/gom_task_container.h"
#include "core/combat/native_skill_numeric.h"
#include "core/combat/recovered_combat_entries.h"
#include <array>
#include <bit>
#include <map>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

struct ChapterCombatEndingTasks::Impl final:pal4::ICombatConsoleElementFactoryRuntime,
    pal4::ICombatResultElementDestructorRuntime,pal4::IGomTaskBaseRuntime,pal4::IGomTaskContainerRuntime,
    pal4::ICombatResultMoveRuntime,pal4::ICombatResultAudioRuntime,pal4::ICombatResultExperienceRuntime,
    pal4::ICombatTaskResultWordRuntime {
    struct Image{std::uint32_t vtable{};pal4::GomTaskContainerState container{};std::array<std::byte,24> tail{};};
    static_assert(sizeof(Image)==44u);
    struct ChildImage{pal4::GomTaskBaseState base;std::array<std::byte,40> tail{};};
    static_assert(sizeof(ChildImage)==100u);
    enum class Phase{cold,prepared,waiting,stopped};
    struct Parent{Image image;Phase phase{};bool result{};std::string name;};
    struct Child{ChildImage image;pal4::CombatEndingTaskType type{};std::uint32_t bytes{},parent{};};
    ICombatEndingWindowPort& window;pal4::portable::CombatStartOwner& start;pal4::portable::ChapterCombatSystemOwner& system;
    pal4::portable::SoundServices& sound;pal4::portable::ObjectMemory& memory;ChapterCombatEndingTaskServices services;
    std::vector<pal4::GameDataUpgradeRecordView> upgrades;std::map<std::uint32_t,std::unique_ptr<Parent>> parents;
    std::map<std::uint32_t,std::unique_ptr<Child>> children;pal4::GomTaskBase base{*this};pal4::GomTaskContainer gom{*this,base};
    bool busy{},closed{};std::uint32_t candidate{},updating_parent{};
    Impl(ICombatEndingWindowPort& w,pal4::portable::CombatStartOwner& s,pal4::portable::ChapterCombatSystemOwner& sys,
        pal4::portable::SoundServices& audio,std::span<const pal4::portable::UpgradeRecord> rows,ChapterCombatEndingTaskServices callbacks)
        :window(w),start(s),system(sys),sound(audio),memory(sys.Memory()),services(std::move(callbacks)){
        if(rows.empty() || !services.score_text || !services.rank_icon || !services.level_up || !services.finish)throw std::invalid_argument("Ending tasks require original data and real services");
        for(std::size_t i=0;i<rows.size();++i){const auto& r=rows[i];upgrades.push_back({static_cast<std::uint32_t>(i+1u),r.role_id,std::bit_cast<std::int32_t>(r.level),std::bit_cast<std::int32_t>(r.experience)});}
    }
    struct Scope{Impl& p;explicit Scope(Impl& v):p(v){if(p.closed || p.busy)throw std::logic_error("Ending task domain reentered or closed");p.busy=true;}~Scope(){p.busy=false;}};
    Parent& ParentAt(std::uint32_t a)const{return *parents.at(a);}Child& ChildAt(std::uint32_t a)const{return *children.at(a);}
    std::uint32_t AllocateMemory(std::uint32_t n)override{return memory.Allocate(n);}
    std::uint32_t FreeMemory(std::uint32_t a)override{return memory.Free(a);}
    std::uint32_t Allocate(std::uint32_t n)override{
        if(candidate || n>sizeof(ChildImage) || n<sizeof(pal4::GomTaskBaseState))throw std::invalid_argument("Ending child allocation");
        auto child=std::make_unique<Child>();child->bytes=n;const auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&child->image,1)));
        try{children.emplace(a,std::move(child));}catch(...){memory.UnmapBorrowed(a);throw;}return candidate=a;
    }
    void Free(std::uint32_t a)override{if(children.erase(a)!=1u)throw std::invalid_argument("Ending child release");memory.UnmapBorrowed(a);if(candidate==a)candidate=0u;}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a>=window.Address() && a-window.Address()<720u && !(a%4u))return window.PresentationWord(a-window.Address());
        if(a>=1192u && start.Registry().Contains(a-1192u))return start.Registry().Player(a-1192u).RoleData().words[4];
        return memory.ReadDword(a);
    }
    std::uint8_t ReadByte(std::uint32_t a){return memory.ReadByte(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{
        if(a>=window.Address() && a-window.Address()<720u && !(a%4u)){window.WritePresentationWord(a-window.Address(),v);return;}memory.WriteDword(a,v);
    }
    void WriteByte(std::uint32_t a,std::uint8_t v){memory.WriteByte(a,v);}
    void CopyCString(std::uint32_t a,const char* value,std::uint32_t n)override{for(std::uint32_t i=0;i<n;++i)memory.WriteByte(a+i,static_cast<std::uint8_t>(value[i]));}
    pal4::GomTaskBaseState& TaskAt(std::uint32_t a)override{return ChildAt(a).image.base;}
    void ConstructBase(std::uint32_t a)override{(void)base.Construct(TaskAt(a));}
    std::uint32_t DestroyBase(std::uint32_t a)override{return base.Destroy(TaskAt(a));}
    void DeleteTask(std::uint32_t a,std::uint32_t flags)override{if(flags!=1u)throw std::invalid_argument("Ending child delete");(void)pal4::CombatResultElementDestructor::Delete(a,1u,*this);}
    float GetYPosition(std::uint32_t w)override{return window.ControlY(w);}
    void SetYPosition(std::uint32_t w,float y)override{window.SetControlY(w,y);}
    void SetWindowText(std::uint32_t w,std::string_view text)override{window.SetControlText(w,text);}
    std::uint32_t PlaySound(std::string_view name,std::uint32_t mode)override{if(name.empty() || system.ReadByte(system.Token()+516u))return 0u;if(mode>1u || !name.ends_with(".wav"))throw std::invalid_argument("Ending sound name or mode");return sound.PlayEffectSample("gamedata\\PALSound\\"+std::string(name),mode!=0u);}
    void StopStoredHandle(std::uint32_t a)override{if(a<window.Address()+700u || a>window.Address()+712u || a%4u)throw std::invalid_argument("Ending sound handle");const auto v=ReadWord(a);if(v)sound.StopSample(v);}
    std::int32_t ReadInt(std::uint32_t a)override{return std::bit_cast<std::int32_t>(ReadWord(a));}
    float ReadFloat(std::uint32_t a)override{return std::bit_cast<float>(ReadWord(a));}
    void WriteInt(std::uint32_t a,std::int32_t v)override{WriteWord(a,std::bit_cast<std::uint32_t>(v));}
    void WriteFloat(std::uint32_t a,float v)override{WriteWord(a,std::bit_cast<std::uint32_t>(v));}
    std::int32_t ActorMetric(std::uint32_t a,std::uint32_t i)override{return start.Registry().Player(a).CurrentStat(i);}
    std::uint32_t ActorId(std::uint32_t a)override{return start.Registry().Player(a).RoleId();}
    std::int32_t NextLevelExperience(std::uint32_t role,std::int32_t level)override{return pal4::GameDataUpgradeSelector::NextValue(upgrades,role,level);}
    std::int32_t FloatToInt(double v)override{return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(pal4::TruncateSkillFloat(v)));}
    void ApplyLevelUp(std::uint32_t row,std::int32_t level,std::uint32_t actor,std::uint32_t hint,std::uint32_t record)override{services.level_up(row,level,actor,hint,record);}
    struct UiActions final:pal4::ICombatResultTaskRuntime,pal4::ICombatResultSoundRuntime {
        Impl& p;explicit UiActions(Impl& value):p(value){}
        std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}
        std::uint8_t ReadByte(std::uint32_t a)override{return p.ReadByte(a);}
        void WriteWord(std::uint32_t a,std::uint32_t v)override{p.WriteWord(a,v);}
        void PlaySound(std::string_view name,std::uint32_t mode)override{(void)p.PlaySound(name,mode);}
        void SetVisible(std::uint32_t w,bool v)override{p.window.SetControlVisible(w,v);}
        void EndCombatSequence(std::uint32_t result)override{p.services.finish(result);}
    };
    void ValidateOperands(std::uint32_t a){const auto& child=ChildAt(a);const auto field=ReadWord(a+60u);
        switch(child.type){
        case pal4::CombatEndingTaskType::Window:case pal4::CombatEndingTaskType::MoveDownWindow:window.ValidateControl(field);break;
        case pal4::CombatEndingTaskType::UpdateExperience:{
            if(field<window.Address()+116u || field>window.Address()+344u || (field-window.Address()-116u)%76u)throw std::invalid_argument("Ending experience row");
            const auto row=(field-window.Address()-116u)/76u;
            if(ReadWord(a+64u)!=window.Address()+420u || ReadWord(a+92u)!=window.Address()+700u+4u*row || ReadWord(a+96u)!=window.PresentationWord(684u+4u*row))throw std::invalid_argument("Ending experience owners");
            (void)start.Registry().Player(ReadWord(a+68u));break;}
        case pal4::CombatEndingTaskType::CloseSystem:break;
        default:if(field!=window.Address())throw std::invalid_argument("Ending child window");break;
        }
    }
    bool IsWaitComplete(std::uint32_t a)override{return base.IsWaitComplete(TaskAt(a));}
    void BeginRun(std::uint32_t a)override{ValidateOperands(a);UiActions ui(*this);
        switch(ChildAt(a).type){
        case pal4::CombatEndingTaskType::ScoreText:services.score_text();break;
        case pal4::CombatEndingTaskType::LevelText:services.rank_icon(a);break;
        case pal4::CombatEndingTaskType::Window:(void)pal4::CombatResultSoundElement::Show(a,ui);break;
        case pal4::CombatEndingTaskType::MoveDownWindow:(void)pal4::CombatResultAudio::PlayTransition(*this);break;
        case pal4::CombatEndingTaskType::UpdateExperience:(void)pal4::CombatResultAudio::PlayReward(a,*this);break;
        case pal4::CombatEndingTaskType::ShowStep:(void)pal4::CombatResultTaskActions::SetState(a,ui);break;
        case pal4::CombatEndingTaskType::PrizeProperty:(void)pal4::CombatResultTaskActions::ShowPanel(a,ui);break;
        case pal4::CombatEndingTaskType::CloseSystem:(void)pal4::CombatResultTaskActions::FinishCombat(a,ui);break;
        }
    }
    void Tick(std::uint32_t a,float dt)override{switch(ChildAt(a).type){
        case pal4::CombatEndingTaskType::MoveDownWindow:(void)pal4::CombatResultMove::Update(a,dt,*this);break;
        case pal4::CombatEndingTaskType::UpdateExperience:(void)pal4::CombatResultExperienceUpdater::Update(a,dt,*this);break;
        default:break;
    }}
    bool IsDurationComplete(std::uint32_t a)override{switch(ChildAt(a).type){
        case pal4::CombatEndingTaskType::MoveDownWindow:return pal4::CombatResultMove::Reached(a,*this);
        case pal4::CombatEndingTaskType::UpdateExperience:return pal4::CombatResultExperienceUpdater::Complete(a,*this)!=0u;
        default:return pal4::GomTaskBase::IsDurationComplete(TaskAt(a));
    }}
    void Finish(std::uint32_t a)override{if(ChildAt(a).type==pal4::CombatEndingTaskType::UpdateExperience)(void)pal4::CombatResultAudio::StopStored(a,*this);}
    void CancelParent(std::uint32_t a){auto& parent=ParentAt(a);(void)gom.Destroy(parent.image.container);memory.UnmapBorrowed(a);parents.erase(a);}
};
ChapterCombatEndingTasks::ChapterCombatEndingTasks(ICombatEndingWindowPort& w,pal4::portable::CombatStartOwner& s,
    pal4::portable::ChapterCombatSystemOwner& system,pal4::portable::SoundServices& audio,
    std::span<const pal4::portable::UpgradeRecord> rows,ChapterCombatEndingTaskServices callbacks)
    :impl_(std::make_unique<Impl>(w,s,system,audio,rows,std::move(callbacks))){}
ChapterCombatEndingTasks::~ChapterCombatEndingTasks(){if(!impl_->closed && (!impl_->parents.empty() || !impl_->children.empty()))std::terminate();}
std::uint32_t ChapterCombatEndingTasks::CreateSequence(){auto& p=*impl_;Impl::Scope scope(p);auto parent=std::make_unique<Impl::Parent>();
    const auto a=p.memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&parent->image,1)));
    try{p.parents.emplace(a,std::move(parent));auto& root=p.ParentAt(a);(void)p.gom.Initialize(root.image.container,0u);root.name="EndTask";root.image.vtable=pal4::CombatEndingTaskSequence::kContainerVtable;p.memory.WriteByte(a+40u,1u);}
    catch(...){const auto found=p.parents.find(a);if(found!=p.parents.end() && found->second->image.container.sentinel)(void)p.gom.Destroy(found->second->image.container);p.memory.UnmapBorrowed(a);p.parents.erase(a);throw;}return a;
}
std::uint32_t ChapterCombatEndingTasks::CreateChild(pal4::CombatEndingTaskType type){auto& p=*impl_;Impl::Scope scope(p);std::uint32_t a{};
    try{switch(type){
        case pal4::CombatEndingTaskType::ScoreText:a=pal4::CombatConsoleElementFactory::Create(p);break;
        case pal4::CombatEndingTaskType::LevelText:a=pal4::CombatResultIconFactory::Create(p);break;
        case pal4::CombatEndingTaskType::Window:a=pal4::CombatResultSoundFactory::Create(p);break;
        case pal4::CombatEndingTaskType::MoveDownWindow:a=pal4::CombatResultMoveFactory::Create(p);break;
        case pal4::CombatEndingTaskType::UpdateExperience:a=pal4::CombatResultAudioFactory::Create(p);break;
        case pal4::CombatEndingTaskType::ShowStep:a=pal4::CombatResultStateFactory::Create(p);break;
        case pal4::CombatEndingTaskType::PrizeProperty:a=pal4::CombatResultPanelFactory::Create(p);break;
        case pal4::CombatEndingTaskType::CloseSystem:a=pal4::CombatResultEndFactory::Create(p);break;
        default:throw std::invalid_argument("Ending child type");}
        p.ChildAt(a).type=type;p.candidate=0u;return a;
    }catch(...){if(p.candidate)p.Free(p.candidate);throw;}
}
void ChapterCombatEndingTasks::ConfigureWord(std::uint32_t a,std::size_t offset,std::uint32_t v){auto& p=*impl_;Impl::Scope scope(p);auto& c=p.ChildAt(a);if(offset<60u || offset+4u>c.bytes || offset%4u || c.image.base.phase)throw std::invalid_argument("Ending child word");p.WriteWord(a+static_cast<std::uint32_t>(offset),v);}
void ChapterCombatEndingTasks::ConfigureByte(std::uint32_t a,std::size_t offset,std::uint8_t v){auto& p=*impl_;Impl::Scope scope(p);auto& c=p.ChildAt(a);if(c.type!=pal4::CombatEndingTaskType::Window || (offset!=64u && offset!=65u) || c.image.base.phase)throw std::invalid_argument("Ending child byte");p.WriteByte(a+static_cast<std::uint32_t>(offset),v);}
std::uint32_t ChapterCombatEndingTasks::Word(std::uint32_t a,std::size_t offset)const{auto& p=*impl_;const auto size=p.parents.contains(a)?44u:p.children.contains(a)?p.ChildAt(a).bytes:0u;if(!size || offset+4u>size || offset%4u)throw std::invalid_argument("Ending task word");return p.ReadWord(a+static_cast<std::uint32_t>(offset));}
void ChapterCombatEndingTasks::Add(std::uint32_t a,std::uint32_t child,std::string_view name,float time){auto& p=*impl_;Impl::Scope scope(p);auto& parent=p.ParentAt(a);auto& c=p.ChildAt(child);if(parent.phase!=Impl::Phase::cold || c.parent || name.empty())throw std::logic_error("Ending task append");const std::string label(name);(void)p.gom.AddTaskAndInitialize(parent.image.container,a+4u,c.image.base,child,label.c_str(),{2u,time,0.f});c.parent=a;}
void ChapterCombatEndingTasks::DestroyChild(std::uint32_t a){auto& p=*impl_;Impl::Scope scope(p);if(p.ChildAt(a).parent)throw std::logic_error("Ending child is linked");p.DeleteTask(a,1u);}
bool ChapterCombatEndingTasks::Owns(std::uint32_t a)const noexcept{return impl_->parents.contains(a);}
bool ChapterCombatEndingTasks::Ready(std::uint32_t a)const{return impl_->ParentAt(a).image.container.ready!=0u;}
bool ChapterCombatEndingTasks::Enabled(std::uint32_t a)const{(void)impl_->ParentAt(a);return impl_->ReadByte(a+40u)!=0u;}
void ChapterCombatEndingTasks::SetEnabled(std::uint32_t a,bool v){auto& p=*impl_;Impl::Scope scope(p);(void)p.ParentAt(a);p.WriteByte(a+40u,v?1u:0u);}
void ChapterCombatEndingTasks::DisableForReset(std::uint32_t a){auto& p=*impl_;(void)p.ParentAt(a);if(p.busy && p.updating_parent!=a)throw std::logic_error("Ending reset outside active update");p.WriteByte(a+40u,0u);}
std::uint32_t ChapterCombatEndingTasks::Identity(std::uint32_t a)const{(void)impl_->ParentAt(a);return 0u;}
bool ChapterCombatEndingTasks::Processed(std::uint32_t a)const{(void)impl_->ParentAt(a);return false;}
void ChapterCombatEndingTasks::Prepare(std::uint32_t a){auto& p=*impl_;Impl::Scope scope(p);auto& root=p.ParentAt(a);if(root.phase!=Impl::Phase::cold)throw std::logic_error("Ending parent already prepared");root.phase=Impl::Phase::prepared;}
void ChapterCombatEndingTasks::BeginWaiting(std::uint32_t a){auto& p=*impl_;Impl::Scope scope(p);auto& root=p.ParentAt(a);if(root.phase!=Impl::Phase::prepared)throw std::logic_error("Ending parent not prepared");(void)p.gom.BeginWaiting(root.image.container);root.phase=Impl::Phase::waiting;}
void ChapterCombatEndingTasks::Update(std::uint32_t a,float dt){auto& p=*impl_;Impl::Scope scope(p);auto& root=p.ParentAt(a);if(root.phase!=Impl::Phase::waiting)throw std::logic_error("Ending parent not waiting");p.updating_parent=a;struct Guard{std::uint32_t& value;~Guard(){value=0u;}} guard{p.updating_parent};(void)p.gom.Update(root.image.container,dt);}
void ChapterCombatEndingTasks::Stop(std::uint32_t a){auto& p=*impl_;Impl::Scope scope(p);auto& root=p.ParentAt(a);if(root.phase!=Impl::Phase::waiting || !root.image.container.ready)throw std::logic_error("Ending parent not ready");root.phase=Impl::Phase::stopped;}
std::uint32_t ChapterCombatEndingTasks::ResultEvent(std::uint32_t a){auto& p=*impl_;Impl::Scope scope(p);auto& root=p.ParentAt(a);if(root.phase!=Impl::Phase::stopped || root.result)throw std::logic_error("Ending result unavailable");root.result=true;return pal4::CombatEndingScoreElement::ResultWord(a,p);}
void ChapterCombatEndingTasks::Cancel(std::uint32_t a){auto& p=*impl_;Impl::Scope scope(p);p.CancelParent(a);}
void ChapterCombatEndingTasks::Close(){auto& p=*impl_;if(p.closed)return;Impl::Scope scope(p);if(!p.parents.empty() || !p.children.empty() || p.candidate)throw std::logic_error("Ending tasks still owned");p.closed=true;}
bool ChapterCombatEndingTasks::UsesWindow(const ICombatEndingWindowPort& window)const noexcept{return &impl_->window==&window;}
