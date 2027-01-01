#pragma once
#include <functional>
#include <string>
#include <cstdint>
#include <utility>
namespace pal4::portable {struct ChapterHost;}
namespace pal4::mods::venue {
// Reservation is entirely ephemeral. A successful commit publishes the
// signed owner's normal LayerLedger payload, never a base Money() write.
struct Wallet {
    portable::ChapterHost* host{};
    std::uint64_t revision{};
    bool scripted{};
    std::string owner,operation,ticket;
    std::string lastOwner,lastReceipt;
    int held{};
    std::function<int()> balance;
    std::function<bool(const std::string&,const std::string&,int,bool)> charge;
    void release() noexcept { held=0;owner.clear();operation.clear();ticket.clear(); }
    // A stable caller key denotes *one* purchase across retries/reloads.
    // An empty key intentionally denotes a fresh, repeatable user action.
    bool reserve(const std::string& id,const std::string& op,int amount,std::string key={}){
        if(held)return owner==id && operation==op && held==amount && ticket==key;
        if(amount<=0 || id.empty() || op.empty() || op.size()>255 || op.find('\0')!=op.npos ||
           key.size()>220 || key.find('\0')!=key.npos || !charge)return false;
        try{
            ticket=std::move(key);
            if(!charge(id,op,amount,false)){release();return false;}
            owner=id;operation=op;held=amount;
        }catch(...){release();throw;}
        return true;
    }
    bool confirm(){
        if(!held)return false;
        // Consume even if a host preflight/publication failed. The caller
        // must explicitly reserve again and may reuse the same stable key.
        try{
            const bool ok=charge(owner,operation,held,true);
            release();
            return ok;
        }catch(...){release();throw;}
    }
};
inline thread_local Wallet* live{};
}
