#pragma once
#include "native_smoke_observation.h"
#include "core/inventory/item_use_effects.h"
#include "core/combat/native_skill_numeric.h"
#include <bit>
namespace pal4::rmlui::test {
// Reuse the recovered formula on value copies to verify UI dispatch/targeting.
// The actual game keeps its normal RNG. This replay is only valid when the
// chosen live target meets the recipe potential (the original chance is 100).
inline ObservedSmithEquipment ExpectedSmithStrengthening(const ObservedSmithRecipe& recipe,
    const ObservedSmithEquipment& before,bool system){
    class Replay final:public IItemUseEffectsRuntime {
    public:
        const ObservedSmithRecipe& recipe;ObservedSmithEquipment result;bool system;
        Replay(const ObservedSmithRecipe& r,const ObservedSmithEquipment& e,bool s):recipe(r),result(e),system(s){}
        unsigned GameDb()override{return 0x4000;}
        unsigned FindRecipe(unsigned,unsigned key)override{if(key!=recipe.key)throw std::logic_error("Smith replay recipe");return 0x1000;}
        unsigned ReadWord(unsigned a)override{
            if(a>=0x1000&&a<0x1000+sizeof(recipe.words))return recipe.words.at((a-0x1000)/4);
            if(a>=0x2000&&a<0x2000+sizeof(result.attributes))return result.attributes.at((a-0x2000)/4);
            if(a==0x2184)return result.potential;
            throw std::logic_error("Smith replay scalar read");
        }
        void WriteWord(unsigned a,unsigned v)override{if(a==0x2184)result.potential=v;else if(a>=0x2000&&a<0x2000+sizeof(result.attributes))result.attributes.at((a-0x2000)/4)=v;else throw std::logic_error("Smith replay scalar write");}
        std::uint8_t ReadByte(unsigned a)override{if(a!=0x100)throw std::logic_error("Smith replay flag");return system?1:0;}
        bool IsDirectItem(unsigned,unsigned key)override{return recipe.materials.contains(key);}
        void FindOrLogDirectItem(unsigned,unsigned)override{}
        unsigned Inventory()override{return 0x3000;}
        void RemoveDirectItem(unsigned,unsigned,unsigned)override{}
        unsigned FindInventoryEntry(unsigned,unsigned,unsigned)override{return 0x2000;}
        unsigned CurrentTime()override{return 0;}
        void SetRandomSeed(unsigned)override{}
        int Random()override{return 0;}
        int FloatToInt(double value)override{return std::bit_cast<int>(static_cast<unsigned>(TruncateSkillFloat(value)));}
        void PlayMusic(std::string_view,unsigned)override{}
        void UpdateAndClampCounter(unsigned,int)override{}
    } replay(recipe,before,system);
    if(before.potential<recipe.words[0x6c/4])throw std::logic_error("Smith replay requires guaranteed success");
    if(ItemUseEffects::Apply(0x100,recipe.key,1,replay)!=0)throw std::logic_error("Smith replay failed");
    return replay.result;
}
}
