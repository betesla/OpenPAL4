#include "core/combat/combat_property_terminal.h"
#include "core/resources/original_database.h"
#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>
namespace pal4::portable {
namespace {constexpr std::uint32_t property=0x20000000u,cursor=0x30000000u;
std::size_t Column(const OriginalTable& t,const char* name){auto i=std::find_if(t.fields.begin(),t.fields.end(),[&](const auto& f){return f.name==name;});if(i==t.fields.end())throw std::invalid_argument(std::string("missing Property field ")+name);return std::size_t(i-t.fields.begin());}
std::uint32_t Number(const std::vector<RoleValue>& row,std::size_t i){if(i>=row.size() || !std::holds_alternative<std::uint32_t>(row[i]))throw std::invalid_argument("invalid Property integer field");return std::get<std::uint32_t>(row[i]);}}
CombatPropertyCatalog::CombatPropertyCatalog(const OriginalDatabaseCatalogs& db){const auto& t=db.property_table;auto id=Column(t,"ID"),target=Column(t,"TARGET"),skill=Column(t,"PA_ATTACHED_SKILL"),ai=Column(t,"AI_CMD_TYPE");for(const auto& row:t.rows){if(row.size()!=t.fields.size())throw std::invalid_argument("invalid Property row width");CombatPropertyRecord r{Number(row,id),Number(row,target),Number(row,skill),Number(row,ai)};if(!r.id || !records_.emplace(r.id,r).second)throw std::invalid_argument("duplicate Property ID");}}
const CombatPropertyRecord* CombatPropertyCatalog::Find(std::uint32_t id)const noexcept{auto i=records_.find(id);return i==records_.end()?nullptr:&i->second;}
CombatPropertyTerminal::CombatPropertyTerminal(CombatPropertyRecord r,std::uint32_t s,std::uint32_t t,CombatPropertyServices svc):record_(r),source_(s),target_(t),services_(std::move(svc)){if(!r.id || !s || !t || !services_.use || !services_.receive || !services_.skill || !services_.consume || !services_.available || !services_.eligible || !services_.actor_kind || !services_.group || !services_.scale || !services_.create_effect || !services_.release_effect || !services_.scale_effect || !services_.wounded || !services_.effect_busy)throw std::invalid_argument("incomplete Property task services");task_[0]=pal4::UsePropertyTask::kVtable;task_[15]=s;task_[16]=t;task_[17]=property;}
void CombatPropertyTerminal::Process(){(void)pal4::UsePropertyTask::Process(base_,*this);}
pal4::IUsePropertyTaskRuntime& CombatPropertyTerminal::EmbeddedRuntime(std::uint32_t address){if(!address || address>0xffffffafu || (processed_ && address!=base_))throw std::invalid_argument("invalid embedded Property address");base_=address;return *this;}
bool CombatPropertyTerminal::Complete(){return pal4::UsePropertyTask::CheckStatus(base_,*this);}
std::uint32_t CombatPropertyTerminal::ReadWord(std::uint32_t a){if(a>=base_ && a<base_+80u && (a-base_)%4u==0)return task_[(a-base_)/4u];if(a==property)return record_.id;if(a==property+148u)return record_.skill;if(a>=804u)return services_.actor_kind(a-804u);throw std::out_of_range("Property task word");}
void CombatPropertyTerminal::WriteWord(std::uint32_t a,std::uint32_t v){if(a!=base_+72u && a!=base_+76u)throw std::out_of_range("Property task write");task_[(a-base_)/4u]=v;}
void CombatPropertyTerminal::UseProperty(std::uint32_t s,std::uint32_t r,std::uint32_t t){if(s!=source_ || r!=property || t!=target_)throw std::logic_error("Property use operands");if(processed_)throw std::logic_error("Property terminal already processed");processed_=true;services_.use(s,record_.id,t);}
void CombatPropertyTerminal::ConsumeProperty(std::uint32_t s,std::uint32_t id,std::int32_t amount){if(s!=source_ || id!=record_.id || amount!=-1)throw std::logic_error("Property consumption operands");services_.consume(id);}
std::uint32_t CombatPropertyTerminal::TargetProperty(std::uint32_t a,std::uint32_t mode){if(mode!=4)throw std::logic_error("Property target mode");return services_.available(a);}
std::uint32_t CombatPropertyTerminal::PropertyKind(std::uint32_t r){if(r!=property)throw std::logic_error("Property record token");return record_.target;}
std::uint32_t CombatPropertyTerminal::TargetIterator(std::uint32_t a){if(cursor_open_)throw std::logic_error("Property iterator reentry");group_=services_.group(a);cursor_=0;cursor_open_=true;return cursor;}
bool CombatPropertyTerminal::IteratorAtEnd(std::uint32_t c){if(c!=cursor || !cursor_open_)throw std::logic_error("Property iterator");return cursor_==group_.size();}
std::uint32_t CombatPropertyTerminal::IteratorCurrent(std::uint32_t c){if(IteratorAtEnd(c))throw std::out_of_range("Property iterator end");return group_[cursor_];}
void CombatPropertyTerminal::IteratorNext(std::uint32_t c){if(IteratorAtEnd(c))throw std::out_of_range("Property iterator end");++cursor_;}
void CombatPropertyTerminal::DestroyIterator(std::uint32_t c){if(c!=cursor || !cursor_open_)throw std::logic_error("Property iterator");group_.clear();cursor_open_=false;}
bool CombatPropertyTerminal::CandidateEligible(std::uint32_t a){return services_.eligible(a);}
void CombatPropertyTerminal::ApplyToTarget(std::uint32_t a,std::uint32_t s,std::uint32_t r){if(s!=source_ || r!=property)throw std::logic_error("Property recipient operands");services_.receive(a,s,record_.id);}
void CombatPropertyTerminal::NotifySource(std::uint32_t s,std::uint32_t skill,std::uint32_t t){if(s!=source_ || skill!=record_.skill)throw std::logic_error("Property skill operands");services_.skill(s,skill,t);}
std::array<float,3> CombatPropertyTerminal::ActorScale(std::uint32_t a){return services_.scale(a);}
pal4::PropertyTaskEffectHandle CombatPropertyTerminal::CreateChestEffect(std::uint32_t a,std::string_view n,std::string_view h){if(n!="EFF14" || h!="hook_ef_chest")throw std::logic_error("Property effect identity");return services_.create_effect(a);}
void CombatPropertyTerminal::ResetTemporaryEffect(pal4::PropertyTaskEffectHandle& h){services_.release_effect(h);}
void CombatPropertyTerminal::SetEffectScale(std::uint32_t a,const std::array<float,3>& s,std::uint8_t mode){if(a!=base_+72u || mode)throw std::logic_error("Property effect scale");services_.scale_effect({task_[18],task_[19]},s);}
void CombatPropertyTerminal::NotifyTarget(std::uint32_t a,std::uint32_t s){services_.wounded(a,s);}
bool CombatPropertyTerminal::NeedsUpdate(std::uint32_t a){if(a!=base_+72u)throw std::logic_error("Property effect completion");return services_.effect_busy({task_[18],task_[19]});}
}
