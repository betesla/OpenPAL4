#include "party.h"
#include "paths.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <set>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>

namespace pal4::mods {
namespace {
using J = nlohmann::json;
constexpr auto max_stat = 1'000'000;
constexpr std::size_t max_characters = 1024;
constexpr std::size_t max_actions = 256;

[[noreturn]] void reject(const std::string& why) {
    throw std::runtime_error("party: " + why);
}

J parse(std::string_view bytes) {
    if (bytes.empty() || bytes.size() > (1u << 20)) reject("document size");
    std::vector<std::set<std::string>> keys;
    auto check = [&](int depth, J::parse_event_t event, J& value) {
        using E = J::parse_event_t;
        if (depth > 12) reject("document too deep");
        if (event == E::object_start) keys.emplace_back();
        if (event == E::key && !keys.back().insert(value.get<std::string>()).second)
            reject("duplicate member");
        if (event == E::object_end) keys.pop_back();
        return true;
    };
    return J::parse(bytes, check);
}

void fields(const J& object, std::initializer_list<std::string_view> allowed) {
    if (!object.is_object()) reject("expected object");
    for (const auto& [key, _] : object.items())
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) reject("unknown field " + key);
}

const J& list(const J& object, const char* key, std::size_t limit) {
    static const J empty = J::array();
    if (!object.contains(key)) return empty;
    const auto& entries = object.at(key);
    if (!entries.is_array() || entries.size() > limit) reject(std::string("expected bounded array: ") + key);
    return entries;
}

std::int32_t number(const J& obj, const char* key, std::int32_t low = 0, std::int32_t high = max_stat) {
    const auto& n = obj.at(key);
    if (!n.is_number_integer() || (n.is_number_unsigned() && n.get<std::uint64_t>() > INT32_MAX) ||
        n.get<std::int64_t>() < low || n.get<std::int64_t>() > high)
        reject(std::string("integer out of range: ") + key);
    return n.get<std::int32_t>();
}

bool token(std::string_view value) {
    return !value.empty() && value.size() <= 96 && value.front() != '.' && value.back() != '.' &&
        value.find("..") == value.npos &&
        value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == value.npos;
}

void asset(std::string_view value) {
    // Opaque identifiers, not filesystem paths. Allow package:namespace/key.
    const auto sep = value.find(':');
    if (sep != value.npos) {
        if (!token(value.substr(0, sep))) reject("invalid namespace");
        value.remove_prefix(sep + 1);
    }
    if (!portable_path(value)) reject("invalid skill or equipment");
}

std::string qualify(std::string id, const std::string& owner) {
    if (id.find(':') == id.npos && !owner.empty()) id = owner + ":" + id;
    return id;
}

PartyCharacter definition(const J& item, const std::string& owner) {
    fields(item, {"id","name","model","hp","maxHp","mp","maxMp","attack","defense","speed","skills","equipment"});
    const auto local = item.at("id").get<std::string>();
    if (!token(local)) reject("expected local character id");
    PartyCharacter c;
    c.id = owner + ":" + local;
    c.owner = owner;
    c.name = item.at("name").get<std::string>();
    c.model = item.at("model").get<std::string>();
    if (c.name.empty() || c.name.size() > 192 ||
        std::any_of(c.name.begin(), c.name.end(), [](unsigned char x){return x < 0x20;}) ||
        !portable_path(c.model)) reject("invalid name or logical model");
    c.hp = number(item,"hp");
    c.max_hp = item.contains("maxHp") ? number(item,"maxHp",1) : c.hp;
    c.mp = item.contains("mp") ? number(item,"mp") : 0;
    c.max_mp = item.contains("maxMp") ? number(item,"maxMp") : c.mp;
    if (c.max_hp <= 0 || c.hp > c.max_hp || c.mp > c.max_mp) reject("invalid health or mana");
    c.attack = number(item,"attack");
    c.defense = number(item,"defense");
    c.speed = number(item,"speed",1);
    for (const auto& skill : list(item,"skills",256)) {
        auto name = skill.get<std::string>();
        asset(name);
        if (std::find(c.skills.begin(),c.skills.end(),name) != c.skills.end()) reject("duplicate skill");
        c.skills.emplace_back(std::move(name));
    }
    if (item.contains("equipment")) {
        const auto& equipment = item.at("equipment");
        if (!equipment.is_object() || equipment.size() > 64) reject("invalid equipment map");
        for (const auto& [slot,value] : equipment.items()) {
            if (!token(slot)) reject("invalid equipment slot");
            const auto& name = value.get_ref<const std::string&>();
            asset(name);
            c.equipment.emplace(slot,name);
        }
    }
    return c;
}

template<class Catalog>
void commands(J& rows, const std::string& owner, const Catalog& catalog, Party* target) {
    if (!rows.is_array() || rows.empty() || rows.size() > 128) reject("expected 1..128 commands");
    for (auto& command : rows) {
        const auto op = command.at("op").get<std::string>();
        const auto id = qualify(command.at("id").get<std::string>(),owner);
        const auto it = catalog.find(id);
        if (it == catalog.end()) reject("unknown character " + id);
        command["id"] = id;
        if (op == "join" || op == "leave") {
            fields(command,{"op","id"});
            if (target) {
                if (op == "join") target->join(id);
                else target->leave(id);
            }
        } else if (op == "move") {
            fields(command,{"op","id","position"});
            const auto pos = number(command,"position",0,static_cast<std::int32_t>(catalog.size()) - 1);
            if (target) target->move(id,static_cast<std::size_t>(pos));
        } else if (op == "update") {
            fields(command,{"op","id","hp","mp"});
            const auto hp = number(command,"hp",0,it->second.max_hp);
            const auto mp = number(command,"mp",0,it->second.max_mp);
            if (target) target->update(id,hp,mp);
        } else if (op == "learn") {
            fields(command,{"op","id","skill"});
            const auto skill = command.at("skill").get<std::string>();
            asset(skill);
            if (target) target->learn(id,skill);
        } else if (op == "equip") {
            fields(command,{"op","id","slot","item"});
            const auto slot = command.at("slot").get<std::string>();
            const auto name = command.at("item").get<std::string>();
            if (!token(slot)) reject("invalid equipment slot");
            if (!name.empty()) asset(name);
            if (target) target->equip(id,slot,name);
        } else reject("unknown command " + op);
    }
}
} // namespace

#include "core/mods/party_recruit.inc"

Party& ActiveParty() {
    static thread_local Party active;
    return active;
}

void Party::touch() {
    // A reused player ID in a later generation must not accept an old settlement.
    static thread_local std::uint64_t serial{};
    revision_ = ++serial;
}

void Party::clear() {
    *this = Party{};
    touch();
}

bool Party::load(std::vector<PartyContent> documents) {
    if (documents.size() > 128) reject("too many selected party resources");
    std::sort(documents.begin(),documents.end(),[](const auto& a,const auto& b){return a.key < b.key;});
    if (documents_ == documents) return false;
    Party next;
    std::vector<J> specs;
    std::size_t bytes = 0;
    for (const auto& doc : documents) {
        if (!doc.key.starts_with("party/") || !portable_path(doc.key) || fold(doc.key) != doc.key ||
            !token(doc.owner) || (!specs.empty() && doc.key == documents[specs.size()-1].key))
            reject("invalid or duplicate resource key");
        if (doc.text.size() > (4u << 20) - bytes) reject("party definitions exceed 4 MiB");
        bytes += doc.text.size();
        auto spec = parse(doc.text);
        fields(spec,{"schema","characters","members","actions","gear","persist","market","content","companions"});
        number(spec,"schema",1,1);
        if(spec.contains("persist")){
            number(spec,"persist",1,1);
            if(doc.author.empty())reject("persistent party must have a signer");
            if(next.signers_.emplace(doc.owner,doc.author).first->second!=doc.author)
                reject("conflicting persistent party signers");
            next.markets_.try_emplace(doc.owner);
        }
        if((spec.contains("market") || spec.contains("content")) && !spec.contains("persist"))reject("market requires persist:1");
        if (spec.contains("gear")) {
            if (!spec.at("gear").is_object()) reject("expected gear map");
            for (const auto& [local,item] : spec.at("gear").items()) {
                if (!portable_path(local) || next.gear_.size() >= 4096) reject("invalid or excessive gear");
                fields(item,{"attack","defense","speed","skills"});
                Gear gear;
                if (item.contains("attack")) gear.attack = number(item,"attack",-max_stat);
                if (item.contains("defense")) gear.defense = number(item,"defense",-max_stat);
                if (item.contains("speed")) gear.speed = number(item,"speed",-max_stat);
                for (const auto& value : list(item,"skills",16)) {
                    const auto skill = value.get<std::string>();
                    asset(skill);
                    gear.skills.push_back(skill);
                }
                if (!next.gear_.emplace(doc.owner + ":" + local,std::move(gear)).second)
                    reject("duplicate gear definition");
            }
        }
        for (const auto& item : list(spec,"characters",max_characters)) {
            auto c = definition(item,doc.owner);
            const auto id = c.id;
            if (next.characters_.size() >= max_characters ||
                !next.characters_.emplace(id,std::move(c)).second) reject("duplicate or excessive character " + id);
        }
        specs.emplace_back(std::move(spec));
    }
    std::set<std::tuple<std::string,std::string,std::string,std::int32_t>> bindings;
    for (std::size_t index = 0; index < specs.size(); ++index) {
        const auto& spec = specs[index];
        const auto& owner = documents[index].owner;
        if(auto it=next.signers_.find(owner);it!=next.signers_.end() && it->second!=documents[index].author)
            reject("conflicting owner signer");
        if(spec.contains("companions"))next.registerCompanions(owner,spec.dump());
        for(const auto& offer:list(spec,"market",128))next.addOffer(owner,offer.dump());
        if(spec.contains("content")){
            const auto& content=spec.at("content");
            fields(content,{"items","recipes","imports"});
            for(const auto& item:list(content,"items",128))next.addOffer(owner,item.dump(),true);
        }
        for (const auto& member : list(spec,"members",max_characters))
            next.join(qualify(member.get<std::string>(),owner));
        for (const auto& item : list(spec,"actions",max_actions)) {
            fields(item,{"event","handler","result","commands"});
            const auto event = item.at("event").get<std::string>();
            const auto handler = item.at("handler").get<std::string>();
            const auto result = number(item,"result",INT32_MIN,INT32_MAX);
            if ((event != "ui" && event != "load" && event != "battle" && event != "victory" && event != "scene") ||
                !token(handler) || next.actions_.size() >= max_actions ||
                !bindings.emplace(owner,event,handler,result).second)
                reject("invalid or duplicate action");
            auto rows = item.at("commands");
            if(rows.is_array() && rows.size()==1 && rows.at(0).at("op")=="trade"){
                if(event!="ui" || !next.signers_.contains(owner))reject("trade requires persistent owner UI");
                fields(rows.at(0),{"op","request"});
            }else commands(rows,owner,next.characters_,nullptr);
            next.actions_.push_back({owner,event,handler,result,rows.dump()});
        }
    }
    // Resolve imports only after every signer, local definition and role
    // exists. Resource sorting cannot change which supplier a recipe uses.
    for(std::size_t i=0;i<specs.size();++i)if(specs[i].contains("content"))
        next.loadContent(documents[i].owner,specs[i].at("content").dump());
    for(std::size_t i=0;i<specs.size();++i)if(specs[i].contains("content"))
        for(const auto& row:list(specs[i].at("content"),"recipes",128))
            next.recipe(documents[i].owner,row.dump());
    for(const auto& action:next.actions_){
        auto rows=parse(action.commands);
        if(rows.at(0).at("op")=="trade")
            next.validateOrder(action.owner,rows.at(0).at("request").dump());
    }
    next.documents_ = std::move(documents);
    next.touch();
    *this = std::move(next);
    return true;
}

PartyCharacter& Party::character(std::string_view id) {
    auto it = characters_.find(id);
    if (it == characters_.end()) reject("unknown character " + std::string(id));
    return it->second;
}

PartyCharacter Party::projected(const PartyCharacter& base) const {
    auto c = base;
    c.revision = revision_;
    if(auto* rank=companion(base.id)){
        c.max_hp=std::clamp(c.max_hp+rank->bonus(0)+rank->clothing(0),1,max_stat);
        c.max_mp=std::clamp(c.max_mp+rank->bonus(1)+rank->clothing(2),0,max_stat);
        c.attack+=rank->bonus(2);c.defense+=rank->bonus(3);c.speed+=rank->bonus(4);
        c.attack+=rank->clothing(3);c.defense+=rank->clothing(4);c.speed+=rank->clothing(5);
    }
    // Derive, never accumulate. Removing a weapon removes its bonuses and
    // borrowed skills without deleting independently learned skills.
    std::set<std::string_view> skills(base.skills.begin(),base.skills.end());
    for (const auto& [slot,item] : base.equipment) {
        const auto it = gear_.find(qualify(item,base.owner));
        if (it == gear_.end()) continue; // opaque item handled by another system
        const auto& gear = it->second;
        c.attack += gear.attack;
        c.defense += gear.defense;
        c.speed += gear.speed;
        for (const auto& skill : gear.skills)
            if (skills.insert(skill).second) c.skills.push_back(skill);
    }
    c.attack = std::clamp(c.attack,0,max_stat);
    c.defense = std::clamp(c.defense,0,max_stat);
    c.speed = std::clamp(c.speed,1,max_stat);
    return c;
}

std::optional<PartyCharacter> Party::find(std::string_view id) const {
    auto it = characters_.find(id);
    if (it == characters_.end()) return {};
    return projected(it->second);
}

std::vector<PartyCharacter> Party::scene() const {
    std::vector<PartyCharacter> out;
    out.reserve(members_.size());
    for (const auto& id : members_) out.push_back(projected(characters_.at(id)));
    return out;
}

std::vector<PartyCharacter> Party::battle() const { return scene(); }

void Party::join(std::string_view id) {
    const auto& c = character(id);
    if (std::find(members_.begin(),members_.end(),id) != members_.end()) reject("already in party");
    members_.push_back(c.id);
    touch();
}

void Party::leave(std::string_view id) {
    const auto it = std::find(members_.begin(),members_.end(),id);
    if (it == members_.end()) reject("not in party");
    members_.erase(it);
    touch();
}

void Party::move(std::string_view id, std::size_t position) {
    const auto it = std::find(members_.begin(),members_.end(),id);
    if (it == members_.end() || position >= members_.size()) reject("invalid party position");
    const auto dest = members_.begin() + static_cast<std::ptrdiff_t>(position);
    if (it == dest) return;
    if (it < dest) std::rotate(it,it+1,dest+1);
    else std::rotate(dest,it,it+1);
    touch();
}

void Party::update(std::string_view id, std::int32_t hp, std::int32_t mp) {
    auto& c = character(id);
    const auto caps=projected(c);
    if (hp < 0 || hp > caps.max_hp || mp < 0 || mp > caps.max_mp) reject("invalid health or mana");
    c.hp = hp;
    c.mp = mp;
    touch();
}

void Party::equip(std::string_view id, std::string_view slot, std::string_view item) {
    auto& equipment = character(id).equipment;
    if (!token(slot)) reject("invalid equipment slot");
    const auto key = std::string(slot);
    if (item.empty()) equipment.erase(key);
    else {
        asset(item);
        if (!equipment.contains(key) && equipment.size() >= 64) reject("equipment limit");
        equipment.insert_or_assign(key,std::string(item));
    }
    if(auto owner=markets_.find(character(id).owner);owner!=markets_.end()){
        auto& worn=owner->second.worn;
        if(auto it=worn.find(std::string(id));it!=worn.end()){
            it->second.erase(key);
            if(it->second.empty())worn.erase(it);
        }
    }
    touch();
}

void Party::learn(std::string_view id, std::string_view skill) {
    asset(skill);
    auto& skills = character(id).skills;
    if (std::find(skills.begin(),skills.end(),skill) != skills.end()) return;
    if (skills.size() >= 256) reject("skill limit");
    skills.emplace_back(skill);
    touch();
}

void Party::settle(const std::vector<PartyCharacter>& snapshot) {
    if (snapshot.size() != members_.size()) reject("battle size changed");
    for (std::size_t i = 0; i < snapshot.size(); ++i) {
        const auto& c = snapshot[i];
        auto expected = projected(characters_.at(members_[i]));
        if (c.hp < 0 || c.hp > expected.max_hp || c.mp < 0 || c.mp > expected.max_mp)
            reject("invalid battle result");
        expected.hp = c.hp;
        expected.mp = c.mp;
        if (expected != c) reject("stale or altered battle snapshot");
    }
    for (const auto& c : snapshot) {
        auto& target = characters_.at(c.id);
        target.hp = c.hp;
        target.mp = c.mp;
    }
    if (!snapshot.empty()) touch();
}

void Party::apply(std::string_view input) {
    Party next = *this;
    auto rows = parse(input);
    commands(rows,{},characters_,&next);
    *this = std::move(next);
}

void Party::dispatch(std::string_view event, std::int32_t value, const Handler& handler) {
    if (event == "ui") reject("UI dispatch requires a signed action receipt");
    std::map<std::pair<std::string,std::string>,std::int32_t> results;
    std::optional<Party> next;
    for (const auto& action : actions_) {
        if (event != action.event) continue;
        auto [it, inserted] = results.try_emplace(std::pair{action.owner,action.handler},0);
        if (inserted) it->second = handler(action.owner,action.handler,value);
        if (it->second != action.result) continue;
        if (!next) next = *this;
        auto rows = parse(action.commands);
        commands(rows,{},characters_,&*next);
    }
    if (next) *this = std::move(*next);
}

void Party::receipt(std::string_view owner, std::string_view method, std::int32_t result) {
    for (const auto& action : actions_) {
        if (action.event == "ui" && action.owner == owner && action.handler == method && action.result == result) {
            auto rows=parse(action.commands);
            if(rows.at(0).at("op")=="trade"){
                if(this!=&ActiveParty() || !livePartyTrade)reject("no active trade authority");
                const auto package=action.owner;
                (*livePartyTrade)(package,rows.at(0).at("request").dump());
            }else apply(action.commands);
            return;
        }
    }
}

#include "core/mods/party_store.inc"

std::string Party::describe() const {
    auto list = J::array();
    for (const auto& [id,base] : characters_) {
        const auto c = projected(base);
        list.push_back({{"id",id},{"owner",c.owner},{"name",c.name},{"model",c.model},
                        {"hp",c.hp},{"maxHp",c.max_hp},{"mp",c.mp},{"maxMp",c.max_mp},
                        {"attack",c.attack},{"defense",c.defense},{"speed",c.speed},
                        {"skills",c.skills},{"equipment",c.equipment}});
    }
    return J{{"schema",1},{"characters",std::move(list)},{"members",members_},
             {"revision",revision_},{"actions",actions_.size()}}.dump();
}
} // namespace pal4::mods
