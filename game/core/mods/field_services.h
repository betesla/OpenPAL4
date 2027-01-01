#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <string>
#include <set>
#include <map>
#include <utility>
#include <vector>

namespace pal4::mods::field {
using Key = std::pair<unsigned,unsigned>; // goods type, database ID
enum class Stock { Table, Additions, Sale };
struct Offer {
    Key key;
    unsigned main{}, slot{}, minimum{};
    std::string dependency;
    bool unknownFlag{};
    template<class Get>
    bool eligible(bool full,const Get& get,const std::set<std::string>& active) const {
        if(!dependency.empty() && !active.contains(dependency))return false;
        return full || (!unknownFlag && get(0)>=static_cast<int>(main) && get(slot)>=static_cast<int>(minimum));
    }
};
struct Mode {std::string title;unsigned digit{};bool full{};};
struct Page {std::string title;Stock source{};unsigned group{};bool fullOnly{};std::vector<Offer> offers;};
// Resolve after filtering invalid or inaccessible definitions. A batch is a
// bounded trade window; category pages inside that window are still native.
struct OfferBatch {
    std::size_t index{},count{1};
    std::size_t adjacent(bool next)const{
        if(count<2)return 0;
        return next?(index+1)%count:(index?index-1:count-1);
    }
    void slice(std::vector<unsigned>& ids,std::size_t limit,std::size_t request){
        if(!limit){ids.clear();index=0;count=1;return;}
        count=ids.empty()?1:1+(ids.size()-1)/limit;
        index=std::min(request,count-1);
        const auto offset=index*limit;
        ids.erase(ids.begin(),ids.begin()+offset);
        if(ids.size()>limit)ids.resize(limit);
    }
};
struct Catalog {
    std::vector<Mode> modes;
    std::vector<Page> pages;
    std::string close,empty;
    std::map<std::string,unsigned> flags;
    std::set<std::string> active;
    std::map<Key,Offer> additions;
    std::set<Key> covered;
    bool automatic{};
    unsigned extraLimit{1024};
    bool physicalShopBaseline{};
    std::string previousBatch,nextBatch;
    bool batches()const{return !nextBatch.empty() && !previousBatch.empty();}
    template<class Get>
    std::vector<unsigned> select(const Page& page,bool full,const Get& get,const std::set<Key>& discovered) const {
        std::vector<unsigned> out;
        if(page.fullOnly && !full)return out;
        const auto accept=[&](const Offer& o){
            if(o.key.first==page.group && o.eligible(full,get,active))out.push_back(o.key.second);
        };
        if(page.source==Stock::Table)for(auto& o:page.offers)accept(o);
        if(page.source==Stock::Additions){
            for(auto& [_,o]:additions)accept(o);
            if(automatic)for(auto key:discovered)
                if(key.first==page.group && !covered.contains(key) && !additions.contains(key))
                    out.push_back(key.second);
        }
        return out;
    }
};
struct Respec {
    unsigned schools{};
    std::string title,prompt,success,failure;
    std::array<float,2> position{};
    bool ledgerOnly{};
};
struct Policy { Catalog catalog;Respec respec;std::set<unsigned> lessons; };
Policy Mounted();
// Shared with the native skill page only on the player's UI thread.
inline thread_local Policy current;
inline thread_local std::uint64_t epoch{};
} // namespace pal4::mods::field
