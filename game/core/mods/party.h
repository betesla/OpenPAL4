#pragma once
#include "party_effects.h"
#include "core/mods/recruit.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::mods {

struct PartyContent {
    std::string key, owner, text, author;
    bool operator==(const PartyContent&) const = default;
};

struct PartyAction {
    std::string owner, event, handler;
    std::int32_t result{};
    std::string commands;
};

struct PartyCharacter {
    std::string id, owner, name, model;
    std::int32_t hp{}, max_hp{}, mp{}, max_mp{}, attack{}, defense{}, speed{};
    std::vector<std::string> skills;
    std::map<std::string, std::string> equipment;
    std::uint64_t revision{};
    bool operator==(const PartyCharacter&) const = default;
};

struct PartyCharge {
    std::string ticket, sku;
    std::int32_t amount{};
    bool repeated{};
};

struct PartyDose {
    std::string owner,target,sku;
    int hp{},mp{};
    PartyBoost boost;
};

// A game-thread overlay, deliberately independent of PlayerRoster's four
// persistent slots. References use "package:character", never slot indices.
class Party {
  public:
    // Trusted adapter input only: use LoadParty or RefreshParty for real content.
    // All selected documents are assembled atomically, in resource-key order.
    bool load(std::vector<PartyContent> documents);
    void clear();
    void beginChapter() { touch(); }
    std::vector<PartyCharacter> scene() const;
    std::vector<PartyCharacter> battle() const;
    std::optional<PartyCharacter> find(std::string_view id) const;
    std::string describe() const;
    std::uint64_t revision() const noexcept { return revision_; }

    void join(std::string_view id);
    void leave(std::string_view id);
    void move(std::string_view id, std::size_t position);
    void update(std::string_view id, std::int32_t hp, std::int32_t mp);
    void equip(std::string_view id, std::string_view slot, std::string_view item);
    void learn(std::string_view id, std::string_view skill);
    // Only HP and MP may be changed on the exact roster returned by battle().
    // A stale or invalid result is rejected without partially updating the party.
    void settle(const std::vector<PartyCharacter>& snapshot);
    // Apply a JSON array of ordered join/leave/move/update/equip/learn operations.
    void apply(std::string_view operations);
    const std::vector<PartyAction>& actions() const noexcept { return actions_; }
    using Handler = std::function<std::int32_t(std::string_view owner, std::string_view method,
                                              std::int32_t value)>;
    void dispatch(std::string_view event, std::int32_t value, const Handler& handler);
    void receipt(std::string_view owner, std::string_view method, std::int32_t result);

    // A persistent owner opts in explicitly. Signed definitions are never
    // deserialized from a save: only state keyed by qualified identities.
    const std::map<std::string,std::string>& persistent() const noexcept { return signers_; }
    std::string record(const std::string& owner) const;
    void restore(const std::string& owner,std::string_view record);
    void suspend(const std::string& owner);
    std::string catalog(std::int32_t story) const;
    std::vector<PartyCharge> charges(const std::string& owner) const;
    bool hasItem(const std::string& owner,const std::string& sku) const;
    bool grant(const std::string& owner,const std::string& ticket,const std::map<std::string,int>& items);
    PartyBoost equipment(std::uint32_t role) const;
    std::vector<PartyDose> prepared() const;
    void consumeBattle(const PartyDose& dose);
    const Companion* companion(std::string_view id) const;
    const Companion* invitation(unsigned item) const;
    void bindLevel(unsigned role,unsigned level,const CompanionLevel&);
    bool invite(unsigned item,unsigned highestLevel);
    void earn(const std::string& id,unsigned gain,unsigned rage);
    void dressInstance(const std::string& id,unsigned slot,unsigned definition,const CompanionForge* forge);
    void dress(const std::string& id,unsigned slot,unsigned definition);
    bool needsEquipment(unsigned role) const;
    void bindEquipment(unsigned role,std::shared_ptr<const CompanionStock> stock);
    void configureCompanion(const std::string& id,unsigned limit,unsigned slot,bool lead);
    // Mutates this copy only. The chapter adopts it together with the
    // debit ledger once the combined DAT is durable.
    PartyCharge transact(const std::string& owner,std::string_view command,
                         std::int32_t story,std::int64_t balance);

  private:
    struct Gear {
        std::int32_t attack{}, defense{}, speed{};
        std::vector<std::string> skills;
    };
    std::map<std::string, Gear> gear_;
    std::map<std::string, PartyCharacter, std::less<>> characters_;
    std::vector<std::string> members_;
    std::vector<PartyContent> documents_;
    std::vector<PartyAction> actions_;
    struct Market {
        std::map<std::string,Companion> companions;
        std::map<std::string,std::string> offers,receipts;
        std::map<std::string,int> bought,used;
        std::map<std::string,std::map<std::string,std::string>> worn;
        std::map<std::string,std::string> items,recipes,prepared;
        std::map<std::string,std::map<std::string,int>> grants;
        std::map<std::string,int> made;
    };
    std::map<std::string,std::string> signers_;
    std::map<std::string,Market> markets_;
    std::map<std::string,int> restored_positions_;
    int available(const Market&,const std::string& sku) const;
    void registerCompanions(const std::string& owner,std::string_view raw);
    void addOffer(const std::string& owner,std::string_view offer,bool content=false);
    void loadContent(const std::string& owner,std::string_view declaration);
    void recipe(const std::string& owner,std::string_view row);
    void craft(Market&,const std::string& recipe,int quantity,bool restore) const;
    void fit(const Market&) const;
    void restoreContent(const std::string& owner,std::string_view text);
    void validateOrder(const std::string& owner,std::string_view command) const;
    PartyCharge execute(const std::string& owner,std::string_view command,
                        std::int32_t story,std::int64_t balance);
    std::uint64_t revision_{};
    PartyCharacter& character(std::string_view id);
    PartyCharacter projected(const PartyCharacter& base) const;
    void touch();
};

Party& ActiveParty();
using PartyTradeHandler=std::function<void(const std::string&,std::string_view)>;
inline thread_local PartyTradeHandler* livePartyTrade{};

} // namespace pal4::mods
