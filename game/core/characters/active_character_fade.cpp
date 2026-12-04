#include "core/characters/active_character_fade.h"
#include "core/scene/game_world_fade_queue.h"
#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <map>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
namespace {
constexpr std::uint32_t world=0x1000, records=0x10000, objects=0x10000000;
std::string Fold(std::string s) {
    for(auto& c:s)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
}
struct ActiveCharacterFade::Impl final : IGameWorldFadeRuntime {
    struct Owner {std::string name; AtomicDistanceInstance* material; Leave leave;};
    std::vector<std::uint32_t> words;
    std::map<std::uint32_t,Owner> owners;
    std::uint32_t next=objects;
    bool advancing{};
    std::uint32_t ReadWord(std::uint32_t a) override {
        if(a==world+652)return records;
        if(a==world+656)return records+static_cast<std::uint32_t>(words.size()*4);
        if(a>=records && a<records+words.size()*4 && (a-records)%4==0)return words[(a-records)/4];
        if(a>=objects && a%32==20 && owners.contains(a-20))return a-20;
        throw std::logic_error("invalid active character fade read");
    }
    void WriteWord(std::uint32_t a,std::uint32_t v) override {
        if(a==world+656){words.resize((v-records)/4);return;}
        if(a>=records && a<records+words.size()*4 && (a-records)%4==0){words[(a-records)/4]=v;return;}
        throw std::logic_error("invalid active character fade write");
    }
    std::uint32_t SetMaterialFlags(std::uint32_t id,std::uint32_t rgba) override {
        owners.at(id).material->SetMaterialRgba(rgba);return id;
    }
    void ScriptOnRemove(std::uint32_t w,std::uint32_t id,GameWorldFadeRemoval kind) override {
        if(w!=world || kind!=GameWorldFadeRemoval::ScriptOnRemove5)throw std::logic_error("invalid fade removal");
        owners.at(id).leave();owners.erase(id);
    }
};
ActiveCharacterFade::ActiveCharacterFade():impl_(std::make_unique<Impl>()){}
ActiveCharacterFade::~ActiveCharacterFade()=default;
bool ActiveCharacterFade::Enqueue(std::string name,AtomicDistanceInstance& material,Leave leave) {
    auto& s=*impl_;if(s.advancing || name.empty() || !leave)throw std::invalid_argument("invalid active character fade owner");
    if(!material.SupportsMaterialFade())throw std::logic_error("active character fade requires original geometry flags");
    name=Fold(std::move(name));
    for(const auto& [id,owner]:s.owners)if(owner.name==name)return false;
    if(s.next>0xffffffe0u)throw std::overflow_error("active character fade ids exhausted");
    const auto id=s.next;s.next+=32;
    s.owners.emplace(id,Impl::Owner{std::move(name),&material,std::move(leave)});
    try{s.words.insert(s.words.end(),{id,std::bit_cast<std::uint32_t>(2.f),0});}
    catch(...){s.owners.erase(id);throw;}
    return true;
}
void ActiveCharacterFade::Advance(float seconds) {
    auto& s=*impl_;if(!std::isfinite(seconds) || seconds<0)throw std::invalid_argument("invalid active character fade time");
    if(s.advancing)throw std::logic_error("recursive active character fade");
    s.advancing=true;
    try{(void)GameWorldFadeQueue::AdvanceOutSecondary(world,seconds,s);s.advancing=false;}
    catch(...){s.advancing=false;throw;}
}
std::size_t ActiveCharacterFade::Size() const noexcept{return impl_->words.size()/3;}
}
