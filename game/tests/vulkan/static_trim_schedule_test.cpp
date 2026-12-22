#include "../../render/vulkan/static_trim_schedule.h"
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
