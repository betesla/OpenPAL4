#include "../../render/vulkan/static_trim_schedule.h"
#include "../../render/vulkan/static_buffer_pages.h"
#include "../../render/vulkan/scene_texture_budget.h"
#include <cstdint>
#include <map>
#include <memory>
#include <stdexcept>
#include <vector>
using namespace pal4::vulkan;
namespace {
struct Entry {std::weak_ptr<void> lease;std::uint64_t last{};bool prepared{};};
using Entries=std::map<int,Entry>;
void Check(bool b){if(!b)throw std::runtime_error("scheduled static trim differs from linear scan");}
void CheckAgeIndex(){
 std::array<int,512> keys{};
 std::map<const void*,Entry> entries;
 StaticAgeIndex index;
 for(unsigned i=0;i<keys.size();++i){
  entries[&keys[i]].prepared=i>=4;
  if(i<4)index.Add(&keys[i]);
 }
 unsigned visits=0;
 const auto remove=[&](auto it){index.Remove(it->first);entries.erase(it);};
 const auto count=[&](auto){++visits;};
 index.Scan(entries,false,[&](auto it){
  Check(!it->second.prepared);++visits;
  if(it->first!=&keys[1])remove(it);
 });
 Check(visits==4 && entries.size()==509);
 // Promote, remove under pressure, then admit a new entry at a reused key.
 entries.at(&keys[1]).prepared=true;index.Remove(&keys[1]);
 entries[&keys[0]].prepared=false;index.Add(&keys[0]);remove(entries.find(&keys[0]));
 entries[&keys[0]].prepared=false;index.Add(&keys[0]);
 visits=0;index.Scan(entries,false,count);Check(visits==1);
 const auto eligible=[](const Entry& item){return item.last<10;};
 entries.at(&keys[0]).last=10;
 Check(!index.MayEvict(entries,eligible));
 entries.at(&keys[0]).last=9;
 Check(index.MayEvict(entries,eligible));
 visits=0;index.Scan(entries,true,count);Check(visits==entries.size());
 visits=0;index.Scan(entries,false,count);Check(visits==1);
 for(unsigned i=4;i<144;++i){entries.at(&keys[i]).prepared=false;index.Add(&keys[i]);}
 Check(index.MayEvict(entries,[](const Entry&){return false;}));
 visits=0;
 const auto before=entries.size();
 index.Scan(entries,false,[&](auto it){++visits;if(!it->second.prepared && it->first!=&keys[0])remove(it);});
 Check(visits==before); // overflow must include every entry
 index.Scan(entries,true,count);
 visits=0;index.Scan(entries,false,count);Check(visits==1);
 StaticTrimSchedule s;
 auto owner=std::make_shared<int>();
 s.Added(owner,false,1);Check(!s.NeedsScan(121));Check(s.NeedsScan(122) && !s.BeginScan());
 s.Added(owner,true,122);owner.reset();Check(s.NeedsScan(123) && s.BeginScan());
 Check(s.NeedsScan(0) && s.BeginScan());
}
std::vector<int> Trim(Entries& entries,std::uint64_t frame,bool pressure,StaticTrimSchedule* schedule){
 std::vector<int> removed;
 if(!schedule || schedule->NeedsScan(frame)){
  if(schedule)schedule->BeginScan();
  for(auto it=entries.begin();it!=entries.end();){
   const auto age=frame-it->second.last;
   if(age>1u && (it->second.lease.expired() || (!it->second.prepared && age>120u))){removed.push_back(it->first);it=entries.erase(it);}
   else {if(schedule)schedule->Kept(it->second.lease,it->second.prepared,it->second.last,frame);++it;}
  }
 }
 // The pressure loop is intentionally always executed, just as production.
 if(pressure){while(entries.size()>3){auto oldest=entries.end();
  for(auto it=entries.begin();it!=entries.end();++it)if(!it->second.prepared && (oldest==entries.end() || it->second.last<oldest->second.last))oldest=it;
  if(oldest==entries.end() || frame-oldest->second.last<=1u)break;
  removed.push_back(oldest->first);entries.erase(oldest);
 }}
 return removed;
}
}
int main(){
 CheckAgeIndex();
 {
  // The other submitted slot can still read the old span after its CPU
  // owner disappears. Fresh coherent uploads must not alias it. Exercise
  // a span crossing a bitmap word and the full-page retry after retirement.
  StaticPageBlocks page(128);
  const auto first=page.Allocate(65);
  Check(first && *first==0);
  auto owner=std::make_shared<int>(1);
  Entries live{{1,{owner,7,false}}};
  StaticTrimSchedule schedule;
  schedule.Added(owner,false,7);
  owner.reset();
  Check(Trim(live,8,false,&schedule).empty());
  const auto second=page.Allocate(63);
  Check(second && *second==65 && !page.Allocate(1));
  Check(Trim(live,9,false,&schedule)==std::vector<int>{1});
  page.Free(*first,65);
  Check(!page.Allocate(66));
  Check(page.Allocate(65)==first);
  page.Free(*second,63);
  page.Free(*first,65);
  Check(page.Empty());
 }
 {
  using Budget=pal4::vulkan::SceneTextureBudget;
  static_assert(Budget::Admit(1023,124*Budget::MiB,4*Budget::MiB));
  static_assert(!Budget::Admit(1024,0,4));
  static_assert(!Budget::Admit(1,124*Budget::MiB+1,4*Budget::MiB));
  static_assert(!Budget::Admit(1,0,4*Budget::MiB+1));
  static_assert(!Budget::Admit(1,0,0));
  static_assert(!Budget::Admit(1,~std::uint64_t{},4));
  static_assert(Budget::Lifetime(true,true)==8 && Budget::Lifetime(false,false)==120);
  static_assert(Budget::Lifetime(false,true)>20*30);
  constexpr auto policy=pal4::performance::policy;
  static_assert(Budget::Lifetime(false,false,true,policy.warmTextureBytes)==
                (policy.warmTextureBytes?policy.warmTextureFrames:120u));
  static_assert(Budget::Lifetime(false,false,true,policy.warmTextureBytes+1)==120);
  static_assert(Budget::Lifetime(false,false,false,1024)==120);
  static_assert(Budget::Lifetime(true,false,true,1024)==8);
  static_assert(Budget::Lifetime(false,true,false,Budget::limit)==900);
 }
 {
  StaticTrimSchedule queued;
  auto owner=std::make_shared<int>(1);
  std::weak_ptr<void> lease=owner;
  queued.Added(lease,true,10);
  owner.reset();
  for(unsigned frame=11;frame<=14;++frame){
   Check(queued.NeedsScan(frame));
   queued.BeginScan();
   if(frame<14)queued.Kept(lease,true,10,frame,4);
  }
  Check(!queued.NeedsScan(15));
 }
 Entries reference,scheduled;StaticTrimSchedule schedule;
 auto a=std::make_shared<int>(1),b=std::make_shared<int>(2),c=std::make_shared<int>(3);
 const auto add=[&](int key,const std::shared_ptr<int>& owner,bool prepared,std::uint64_t frame){
  const Entry entry{owner,frame,prepared};Check(reference.emplace(key,entry).second);Check(scheduled.emplace(key,entry).second);schedule.Added(entry.lease,prepared,frame);
 };
 const auto compare=[&](std::uint64_t frame,bool pressure=false){
  Check(Trim(reference,frame,pressure,nullptr)==Trim(scheduled,frame,pressure,&schedule));
  Check(reference.size()==scheduled.size());auto i=reference.begin(),j=scheduled.begin();
  for(;i!=reference.end();++i,++j)Check(i->first==j->first && i->second.last==j->second.last && i->second.prepared==j->second.prepared);
 };
 add(0,a,true,0);add(1,a,false,0);add(2,b,false,0);compare(1);
 // Expired owner with age 1 is retained and must be reconsidered next frame.
 add(3,c,true,1);c.reset();compare(2);compare(3);
 // Touching an entry postpones expiry; an old deadline may cause a harmless
 // early scan but must not evict the recently used mesh.
 reference.at(1).last=scheduled.at(1).last=119;compare(120);compare(121);
 compare(122);compare(239);compare(240);
 // Expired prepared entries are also released, and a reused pointer/key
 // belonging to another owner is not erased as collateral.
 a.reset();compare(241);auto replacement=std::make_shared<int>(4);add(0,replacement,false,241);compare(242);
 add(4,b,false,242);add(5,b,false,242);add(6,b,false,242);add(7,b,false,242);
 compare(243,true);compare(244,true);b.reset();compare(245);compare(246);
}
