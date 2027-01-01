#pragma once
#include "core/mods/party.h"
#include "core/saves/layer_namespaces.h"

namespace pal4::mods::party_records {
inline const portable::records::Key key{"party"};
inline constexpr std::string_view baseline="party.1";
inline std::string account(const std::string& owner){return "party:"+owner;}
inline portable::LayerRegistry bindings(const Party& seed){
    portable::LayerRegistry ids;
    for(const auto& [id,author]:seed.persistent())
        ids[id]={author,1,[](std::string_view prev){return prev==baseline;},{}};
    return ids;
}

// The inventory debit and character payload are inseparable: projecting
// anything from one without validating its pair would mint unpaid items.
template<class Ledger>
void verify(const Party& party,const Ledger& ledger,const std::string& owner){
    auto alias=account(owner);
    const auto debits=party.charges(owner);
    // P9 remains debit-only. Each positive ledger delta must now match
    // exactly one validated sale of spent private stock.
    const auto hasSale=std::any_of(debits.begin(),debits.end(),[](const auto& row){return row.amount<0;});
    if(ledger.ReceiptCount(alias)!=debits.size() || (!hasSale && !ledger.DebitsOnly(alias,"pal4.base")))
        throw std::invalid_argument("unbalanced party account");
    for(const auto& row:debits)if(!ledger.HasReceipt(alias,row.ticket,"pal4.base",row.sku,{-row.amount,{}}))
        throw std::invalid_argument("party ledger mismatch");
}
template<class Ledger>
void write(portable::SaveLayers& candidate,const Party& party,const Ledger& ledger,const std::string& lock){
    using namespace portable;
    auto registry=bindings(party);
    for(const auto& [id,author]:party.persistent()){
        verify(party,ledger,id);
        const auto members=party.record(id);
        const auto debits=ledger.ExportAccount(account(id),id);
        layer_detail::Writer w;
        w.text("P4PTY001");w.blob(std::as_bytes(std::span(members)),1u<<20);w.blob(debits,layer_detail::maxPayload);
        records::Put(candidate,registry,key,{id,author,std::string(baseline),1,{},std::move(w.data)});
    }
    if(!registry.empty())candidate.lock=lock;
}
template<class Ledger>
void read(Party& party,Ledger& ledger,const portable::SaveLayer& row){
    using namespace portable;
    if(row.baseline!=baseline || row.schema!=1 || row.author!=party.persistent().at(row.package) ||
       !row.dependencies.empty())throw std::invalid_argument("party layer incompatible");
    layer_detail::Reader r{row.payload};
    if(r.text()!="P4PTY001")throw std::invalid_argument("unsupported party record");
    auto members=r.blob(1u<<20),debits=r.blob(layer_detail::maxPayload);
    if(!r.remaining.empty())throw std::invalid_argument("trailing party data");
    auto next=party;
    next.restore(row.package,{reinterpret_cast<const char*>(members.data()),members.size()});
    Ledger checked;
    checked.ImportAccount(account(row.package),row.package,debits);
    verify(next,checked,row.package);
    ledger.ImportAccount(account(row.package),row.package,debits);
    party=std::move(next);
}
} // namespace pal4::mods::party_records
