#include "core/inventory/layer_ledger.h"
#include "core/inventory/inventory.h"
#include <algorithm>
#include <bit>
#include <limits>
#include <stdexcept>

namespace pal4::portable {
namespace {
void valid_name(std::string_view value) {
    if(value.empty() || value.size()>255 || value.find('\0')!=value.npos)
        throw std::invalid_argument("invalid layer identity");
}
std::int64_t add(std::int64_t a,std::int64_t b) {
    if((b>0 && a>std::numeric_limits<std::int64_t>::max()-b) ||
       (b<0 && a<std::numeric_limits<std::int64_t>::min()-b))
        throw std::overflow_error("layer delta overflow");
    return a+b;
}
void word(std::vector<std::byte>& out,std::uint64_t n,unsigned size) {
    for(unsigned i=0;i<size;++i)out.push_back(std::byte((n>>(8*i))&255));
}
void text(std::vector<std::byte>& out,std::string_view s) {
    valid_name(s);word(out,s.size(),4);for(unsigned char c:s)out.push_back(std::byte(c));
}
void optional_text(std::vector<std::byte>& out,std::string_view s) {
    if(s.size()>255 || s.find('\0')!=s.npos)throw std::invalid_argument("invalid audit text");
    word(out,s.size(),4);for(unsigned char c:s)out.push_back(std::byte(c));
}
struct Reader {
    std::span<const std::byte> bytes;std::size_t at{};
    std::uint64_t word(unsigned n){if(n>bytes.size()-at)throw std::invalid_argument("truncated layer");std::uint64_t x=0;for(unsigned i=0;i<n;++i)x|=std::uint64_t(std::to_integer<unsigned>(bytes[at++]))<<(i*8);return x;}
    std::string text(){const auto n=word(4);if(n==0 || n>255 || n>bytes.size()-at)throw std::invalid_argument("invalid layer string");std::string s;for(std::uint64_t i=0;i<n;++i)s.push_back(char(std::to_integer<unsigned>(bytes[at++])));valid_name(s);return s;}
    std::string optional_text(){const auto n=word(4);if(n>255 || n>bytes.size()-at)throw std::invalid_argument("invalid audit text");std::string s;for(std::uint64_t i=0;i<n;++i)s.push_back(char(std::to_integer<unsigned>(bytes[at++])));if(s.find('\0')!=s.npos)throw std::invalid_argument("invalid audit text");return s;}
};
}

LayerProjection LayerLedger::Project(const Inventory& base,const std::set<std::string>& active)const {
    auto allowed=active;std::set<std::string> blocked;
    for(;;){
    LayerProjection out;out.money=base.Money();
    for(const auto& item:base.Records())out.items[item.id]=item.count;
    for(const auto& [owner,records]:layers_){
        if(!allowed.contains(owner))continue;
        // Entire owner layer stays dormant if a required dependency or balance
        // fails; later layers cannot make an otherwise invalid layer valid.
        auto candidate=out;bool suspended=false;
        try {
            for(const auto& record:records){
                if(!std::includes(allowed.begin(),allowed.end(),record.dependencies.begin(),record.dependencies.end())){suspended=true;break;}
                candidate.money=add(candidate.money,record.delta.money);
                if(candidate.money<0 || candidate.money>INT32_MAX){suspended=true;break;}
                for(const auto& [id,delta]:record.delta.items){
                    if(!base.HasDefinition(id)){suspended=true;break;}
                    auto& count=candidate.items[id];count=add(count,delta);
                    if(count<0 || count>INT32_MAX){suspended=true;break;}
                }
                if(suspended)break;
            }
        } catch(const std::overflow_error&) {suspended=true;}
        if(suspended)out.suspended.insert(owner);else out=std::move(candidate);
    }
    if(out.suspended.empty()){out.suspended=std::move(blocked);return out;}
    for(const auto& owner:out.suspended){allowed.erase(owner);blocked.insert(owner);}
    }
}

bool LayerLedger::Commit(const Inventory& base,const LayerContext& context,const LayerDelta& delta,
                         const std::set<std::string>& active) {
    valid_name(context.owner);valid_name(context.operation);
    if(!active.contains(context.owner))throw std::invalid_argument("inactive owner");
    if(context.dependencies.size()>256 || delta.items.size()>4096)throw std::length_error("layer transaction too large");
    for(const auto& dependency:context.dependencies)valid_name(dependency);
    if(context.dependencies.contains(context.owner))throw std::invalid_argument("self dependency");
    for(const auto& [id,_]:delta.items)if(!id || !base.HasDefinition(id))throw std::invalid_argument("unknown item");
    const auto layer=layers_.find(context.owner);
    if(layer!=layers_.end()){
    const auto& records=layer->second;
    const auto found=std::find_if(records.begin(),records.end(),[&](const auto& r){return r.operation==context.operation;});
    if(found!=records.end()){
        if(found->dependencies!=context.dependencies || !(found->delta==delta) || found->world!=context.world || found->action!=context.action || found->generation!=context.generation)throw std::invalid_argument("operation identity collision");
        return false;
    }
    }
    const auto before=Project(base,active);
    auto candidate=*this;
    if(candidate.layers_[context.owner].size()>=100000)throw std::length_error("too many transactions");
    if(context.world.size()>255 || context.action.size()>255 || context.world.find('\0')!=context.world.npos || context.action.find('\0')!=context.action.npos)throw std::invalid_argument("invalid audit context");
    candidate.layers_[context.owner].push_back({context.operation,context.dependencies,delta,context.world,context.action,context.generation});
    const auto view=candidate.Project(base,active);
    if(view.suspended.contains(context.owner) ||
       !std::includes(before.suspended.begin(),before.suspended.end(),view.suspended.begin(),view.suspended.end()))
        throw std::runtime_error("layer transaction unavailable, insufficient balance or affects another layer");
    layers_=std::move(candidate.layers_);return true;
}

bool LayerLedger::HasReceipt(std::string_view owner, std::string_view operation,
                             std::string_view world, std::string_view action, const LayerDelta& delta) const {
    const auto found=layers_.find(std::string(owner));
    if(found==layers_.end())return false;
    return std::any_of(found->second.begin(),found->second.end(),[&](const Record& row){
        return row.operation==operation && row.world==world && row.action==action && row.delta==delta;
    });
}

std::vector<std::byte> LayerLedger::ExportLayer(std::string_view owner)const {
    valid_name(owner);std::vector<std::byte> out;word(out,0x324c3450u,4);text(out,owner);
    const auto found=layers_.find(std::string(owner));const auto count=found==layers_.end()?0u:found->second.size();
    if(count>100000)throw std::length_error("too many transactions");word(out,count,4);
    if(found!=layers_.end())for(const auto& r:found->second){text(out,r.operation);optional_text(out,r.world);optional_text(out,r.action);word(out,r.generation,8);word(out,r.dependencies.size(),4);for(const auto& d:r.dependencies)text(out,d);word(out,std::bit_cast<std::uint64_t>(r.delta.money),8);word(out,r.delta.items.size(),4);for(const auto& [id,v]:r.delta.items){word(out,id,4);word(out,std::bit_cast<std::uint64_t>(v),8);}}
    return out;
}
void LayerLedger::ImportLayer(std::string_view owner,std::span<const std::byte> bytes){
    valid_name(owner);if(bytes.size()>16u*1024u*1024u)throw std::length_error("layer too large");Reader r{bytes};
    if(r.word(4)!=0x324c3450u || r.text()!=owner)throw std::invalid_argument("layer identity mismatch");
    const auto count=r.word(4);if(count>100000)throw std::length_error("too many transactions");std::vector<Record> records;std::set<std::string> operations;
    for(std::uint64_t i=0;i<count;++i){Record item;item.operation=r.text();item.world=r.optional_text();item.action=r.optional_text();item.generation=r.word(8);if(!operations.insert(item.operation).second)throw std::invalid_argument("duplicate operation");const auto deps=r.word(4);if(deps>256)throw std::length_error("too many dependencies");for(std::uint64_t j=0;j<deps;++j){auto d=r.text();if(d==owner || !item.dependencies.insert(d).second)throw std::invalid_argument("invalid dependency");}item.delta.money=std::bit_cast<std::int64_t>(r.word(8));const auto items=r.word(4);if(items>4096)throw std::length_error("too many items");for(std::uint64_t j=0;j<items;++j){const auto id=static_cast<std::uint32_t>(r.word(4));const auto v=std::bit_cast<std::int64_t>(r.word(8));if(!id || !item.delta.items.emplace(id,v).second)throw std::invalid_argument("invalid item delta");}records.push_back(std::move(item));}
    if(r.at!=bytes.size())throw std::invalid_argument("trailing layer data");layers_[std::string(owner)]=std::move(records);
}
}
