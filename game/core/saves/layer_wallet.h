#pragma once
#include "core/saves/layer_namespaces.h"
#include "core/inventory/layer_ledger.h"

namespace pal4::portable::wallet_records {
inline constexpr std::string_view magic="P4VEN002";
inline constexpr std::uint32_t version=2;

// Version 2 binds the ordinal to the complete debit-only history. API keys
// are stored in the ledger's operation field, not a second mutable index.
inline std::vector<std::byte> Export(const LayerLedger& ledger,const std::string& owner) {
    using namespace layer_detail;
    Check(ledger.DebitsOnly(owner,"pal4.base"),"invalid wallet operation");
    Writer w;
    w.append(std::as_bytes(std::span(magic)));
    w.number(static_cast<std::uint32_t>(ledger.ReceiptCount(owner)));
    const auto bytes=ledger.ExportLayer(owner);
    w.blob(bytes,maxPayload);
    Check(w.data.size()<=maxPayload,"oversized wallet");
    return std::move(w.data);
}
inline void Import(LayerLedger& ledger,const std::string& owner,std::span<const std::byte> bytes){
    using namespace layer_detail;
    Reader r{bytes};
    Check(!std::memcmp(r.take(magic.size()).data(),magic.data(),magic.size()),"invalid venue wallet");
    const auto count=r.number();
    auto payload=r.blob(maxPayload);
    LayerLedger checked;
    checked.ImportLayer(owner,payload);
    Check(r.remaining.empty() && checked.ReceiptCount(owner)==count &&
          checked.DebitsOnly(owner,"pal4.base"),"invalid wallet history");
    ledger.ImportLayer(owner,payload);
}
inline LayerBinding Bind(std::string owner,std::string author) {
    return {std::move(author),version,[](std::string_view old){return old=="venue.1";},
        [owner=std::move(owner)](std::uint32_t from,std::span<const std::byte> bytes){
            if(from!=1)throw std::invalid_argument("unsupported wallet source");
            LayerLedger old;
            old.ImportLayer(owner,bytes);
            return Export(old,owner);
        }};
}

struct Debit {
    std::string owner,operation,receipt;
    int amount{};
    Debit(const LayerLedger& ledger,const std::string& id,const std::string& op,int price,const std::string& key)
        :owner(id),operation(op),receipt(key.empty()?"venue."+std::to_string(ledger.ReceiptCount(id)+1):
                                               "ticket."+key),amount(price){}
    bool repeated(const LayerLedger& ledger) const {
        return ledger.HasReceipt(owner,receipt,"pal4.base",operation,{-amount,{}});
    }
    bool payable(const LayerLedger& ledger,const LayerProjection& before) const {
        return amount>0 && before.money>=amount && !before.suspended.contains(owner) &&
               !ledger.HasOperation(owner,receipt);
    }
};
}
