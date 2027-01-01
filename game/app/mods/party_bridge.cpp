#include "party_bridge.h"
#include "dev_provider.h"
#include "p0_bridge.h"
#include "core/mods/party.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <stdexcept>

namespace pal4::mods {
namespace {
thread_local Party defaults;
std::int32_t call(std::string_view owner, std::string_view method, std::int32_t value) {
    using J = nlohmann::json;
    const auto response = J::parse(DevRequest(J{{"op","service.call"},{"api","party.actions"},
        {"owner",owner},{"handler",method},{"value",value}}.dump()));
    if (response.contains("error")) throw std::runtime_error(response.at("error").dump());
    return response.at("result").get<std::int32_t>();
}
}

void RefreshParty() {
    auto& party = ActiveParty();
    try {
        std::vector<PartyContent> documents;
        for (auto& [key,content] : SelectedContent("party/")) {
            if (content.author.empty()) throw std::runtime_error("Missing party signer");
            documents.push_back({key,content.package,std::move(content.text),content.author});
        }
        if(documents.empty())defaults.clear();
        if (party.load(std::move(documents))) {
            const auto count = static_cast<std::int32_t>(party.scene().size());
            party.dispatch("load",count,call);
            defaults=party;
        }
    } catch (...) {
        party.clear();
        defaults.clear();
        throw;
    }
}
const Party& PartyDefaults(){return defaults;}
void CommitPartyProgress(){
    if(partyPort && partyPort->flush)partyPort->flush();
}
void SettleParty(const std::vector<PartyCharacter>& snapshot,const std::function<void()>& onVictory){
    auto& live=ActiveParty();
    if(!live.persistent().empty() && (!partyPort || !partyPort->flush))
        throw std::runtime_error("no active chapter for guest settlement");
    auto before=live;
    try{
        live.settle(snapshot);
        if(onVictory)onVictory();
        CommitPartyProgress();
    }catch(...){
        live=std::move(before);
        throw;
    }
}
std::string PartyCatalog(){return PartyRequest({},R"({"op":"list"})");}
std::string PartyRequest(std::string_view owner,std::string_view request){
    if(!partyPort || !partyPort->request)throw std::runtime_error("No live persistent party");
    return partyPort->request(owner,request);
}

bool DispatchPartyEvent(std::string_view event, std::int32_t value) noexcept {
    try {
        ActiveParty().dispatch(event,value,call);
        return true;
    } catch (const std::exception& e) {
        std::cerr << "party event " << event << " rejected: " << e.what() << '\n';
    } catch (...) {
        std::cerr << "party event rejected\n";
    }
    return false;
}
} // namespace pal4::mods
