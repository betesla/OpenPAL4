#include "graph.h"
#include <algorithm>
#include <bit>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>

namespace pal4::vkmods {
namespace {
struct Producer {
    Resource resource;
    std::optional<std::size_t> pass;
};
[[noreturn]] void Invalid(std::string message){throw std::invalid_argument("render.graph."+message);}
bool Compatible(const Resource& a,const Resource& b){
    return a.format==b.format && a.samples==b.samples;
}
}
Graph LegacyForward(){
    // Version the output, not its allocation: the four sub-stages draw in
    // order into the same target and require no G-buffer or extra dispatch.
    Resource opaque{"opaque","rgba8",1,true},transparent{"transparent","rgba8",1,true};
    Resource effects{"effects","rgba8",1,true},display{"display","rgba8",1,true};
    return {{},{{"forward.opaque",{},{opaque},{}},
                {"forward.transparent",{opaque},{transparent},{}},
                {"forward.effects",{transparent},{effects},{}},
                {"forward.ui",{effects},{display},{}}},{"display"}};
}

Plan Schedule(const Graph& graph){
    if(graph.passes.size()>512 || graph.outputs.empty() || graph.outputs.size()>512 ||
       graph.external.size()>512)Invalid("size-or-output");
    std::map<std::string,Producer> producers;
    std::map<std::string,std::size_t> index;
    const auto define=[&](const Resource& r,std::optional<std::size_t> p){
        if(r.name.empty() || r.format.empty() || !std::has_single_bit(r.samples) || r.samples>64)
            Invalid("resource: "+r.name);
        const auto [it,ok]=producers.emplace(r.name,Producer{r,p});
        if(!ok){
            const auto name=[&](auto id){return id?graph.passes[*id].name:"external";};
            Invalid("multiple-writers: "+r.name+" "+name(it->second.pass)+" / "+name(p));
        }
    };
    for(const auto& r:graph.external)define(r,{});
    for(std::size_t i=0;i<graph.passes.size();++i){
        const auto& pass=graph.passes[i];
        if(pass.name.empty() || !index.emplace(pass.name,i).second)Invalid("duplicate-pass: "+pass.name);
        if(pass.reads.size()>512 || pass.writes.size()>512 || pass.after.size()>512)Invalid("pass-size: "+pass.name);
        if(std::count_if(pass.writes.begin(),pass.writes.end(),[](const auto& r){return r.mainAttachment;})>1)
            Invalid("multiple-main-writes: "+pass.name);
        for(const auto& r:pass.writes)define(r,i);
    }
    // Each dependency remembers its resource so a cycle names the real edge.
    struct Edge {std::size_t predecessor;std::string resource;};
    std::vector<std::vector<Edge>> dependencies(graph.passes.size());
    for(std::size_t i=0;i<graph.passes.size();++i){
        const auto& pass=graph.passes[i];
        std::set<std::string> reads,orders;
        for(const auto& r:pass.reads){
            if(!reads.insert(r.name).second)Invalid("duplicate-input: "+pass.name+" <- "+r.name);
            const auto it=producers.find(r.name);
            if(it==producers.end())Invalid("missing-input: "+pass.name+" <- "+r.name);
            if(!Compatible(r,it->second.resource))Invalid("format-or-samples: "+pass.name+" <- "+r.name);
            if(it->second.pass)dependencies[i].push_back({*it->second.pass,r.name});
        }
        for(const auto& after:pass.after){
            if(!orders.insert(after).second)Invalid("duplicate-order: "+pass.name+" after "+after);
            if(!index.contains(after))Invalid("missing-pass: "+pass.name+" after "+after);
            dependencies[i].push_back({index.at(after),"after"});
        }
    }

    Plan plan;
    std::vector<unsigned> marks(graph.passes.size());
    std::vector<std::size_t> sorted;
    std::function<void(std::size_t)> visit=[&](std::size_t i){
        if(marks[i]==2)return;
        marks[i]=1;
        for(const auto& edge:dependencies[i]){
            if(marks[edge.predecessor]==1)
                Invalid("cycle: "+graph.passes[i].name+" <- "+edge.resource+" <- "+graph.passes[edge.predecessor].name);
            visit(edge.predecessor);
        }
        marks[i]=2;
        sorted.push_back(i);
    };
    std::set<std::string> uniqueOutputs;
    for(const auto& name:graph.outputs){
        if(!uniqueOutputs.insert(name).second)Invalid("duplicate-output: "+name);
        auto it=producers.find(name);
        if(it==producers.end() || !it->second.pass)Invalid("missing-output: "+name);
        visit(*it->second.pass);
    }
    for(std::size_t i=0;i<graph.passes.size();++i)if(graph.passes[i].required)visit(i);
    // Diagnose malformed dead branches as well, without executing them.
    const auto live=sorted.size();
    for(std::size_t i=0;i<graph.passes.size();++i)visit(i);
    sorted.resize(live);
    std::map<std::string,std::size_t> last;
    // Main-color revisions share one physical image. A later pass cannot
    // sample an overwritten revision or branch into two independent chains
    // without requesting another attachment.
    const Resource* color=nullptr;
    for(std::size_t i=0;i<sorted.size();++i){
        const auto& pass=graph.passes[sorted[i]];
        plan.order.push_back(pass.name);
        for(const auto& read:pass.reads){
            const auto& writer=producers.at(read.name);
            if(writer.resource.mainAttachment && color && color->name!=read.name)
                Invalid("stale-main: "+pass.name+" <- "+read.name+" replaced by "+color->name);
            last[read.name]=i;
            if(writer.pass && !writer.resource.mainAttachment)
                plan.barriers.push_back({read.name,graph.passes[*writer.pass].name,pass.name});
        }
        for(const auto& write:pass.writes)if(write.mainAttachment){
            if(color){
                if(!Compatible(*color,write))Invalid("main-format: "+pass.name+" writes "+write.name);
                if(std::none_of(pass.reads.begin(),pass.reads.end(),[&](const auto& r){return r.name==color->name;}))
                    Invalid("main-branch: "+pass.name+" missing "+color->name);
            }
            color=&write;
        }
    }
    for(const auto& name:graph.outputs){
        if(producers.at(name).resource.mainAttachment && color && color->name!=name)
            Invalid("stale-output: "+name+" replaced by "+color->name);
        last[name]=sorted.size();
    }
    std::vector<Lifetime> slots;
    for(std::size_t i=0;i<sorted.size();++i){
        for(const auto& r:graph.passes[sorted[i]].writes){
            if(r.mainAttachment)continue;
            const auto free=std::find_if(slots.begin(),slots.end(),
                [&](const Lifetime& l){return l.last<i && Compatible(l.resource,r);});
            Lifetime item{r,i,last.contains(r.name)?last.at(r.name):i,static_cast<std::size_t>(free-slots.begin())};
            if(free==slots.end())slots.push_back(item);else *free=item;
            plan.temporaries.push_back(item);
        }
    }
    plan.slots=slots.size();
    return plan;
}
} // namespace pal4::vkmods
