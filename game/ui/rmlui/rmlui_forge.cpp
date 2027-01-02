#include "rmlui_forge.h"
#include "ui/game/ui_i18n.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/prompt_view.h"
#include "core/session/game_session.h"
#include "core/characters/player_equipment.h"
#include "core/inventory/equipment_inventory.h"
#include "core/inventory/inventory.h"
#include "equipment_display_text.h"
#include "equipment_level.h"
#include "forge_columns.h"
#include "forge_recipe_details.h"
#include "game_info_panel.h"
#include "recipe_product_cells.h"
#include "media/audio/sound.h"
#include <algorithm>
#include <bit>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
namespace forgeLang = portable::i18n;
namespace {
using portable::ForgeStatus;
std::string StatusText(ForgeStatus status) {
    namespace i18n = portable::i18n;
    switch(status) {
    case ForgeStatus::ready: return {};
    case ForgeStatus::unknown_recipe: return i18n::Tr("forge.status.unknown_recipe");
    case ForgeStatus::wrong_type: return i18n::Tr("forge.status.wrong_type");
    case ForgeStatus::not_learned: return i18n::Tr("forge.status.not_learned");
    case ForgeStatus::insufficient_money: return i18n::Tr("forge.status.insufficient_money");
    case ForgeStatus::missing_material: return i18n::Tr("forge.status.missing_material");
    case ForgeStatus::product_limit: return i18n::Tr("forge.status.product_limit");
    case ForgeStatus::missing_product: return i18n::Tr("forge.status.missing_product");
    case ForgeStatus::material_selection_required: return i18n::Tr("forge.status.select_material");
    case ForgeStatus::invalid_material: return i18n::Tr("forge.status.invalid_material");
    case ForgeStatus::material_owner_unavailable: return i18n::Tr("forge.status.owner_unavailable");
    }
    return i18n::Tr("forge.status.failed");
}
std::string StrengthStatusText(portable::StrengthenStatus status) {
    namespace i18n = portable::i18n;
    using S=portable::StrengthenStatus;
    switch(status) {
    case S::ready: return {};
    case S::success: return i18n::Tr("strengthen.status.success");
    case S::failed: return i18n::Tr("strengthen.status.failed");
    case S::unknown_recipe: return i18n::Tr("forge.status.unknown_recipe");
    case S::not_learned: return i18n::Tr("forge.status.not_learned");
    case S::insufficient_money: return i18n::Tr("forge.status.insufficient_money");
    case S::missing_material: return i18n::Tr("forge.status.missing_material");
    case S::invalid_material: return i18n::Tr("strengthen.status.invalid_material");
    case S::invalid_target: return i18n::Tr("strengthen.status.invalid_target");
    case S::equipped_target: return i18n::Tr("strengthen.status.equipped_target");
    case S::no_potential: return i18n::Tr("strengthen.status.no_potential");
    case S::wrong_category: return i18n::Tr("strengthen.status.wrong_category");
    }
    return i18n::Tr("strengthen.status.cannot");
}
std::string EnchantStatusText(portable::EnchantStatus status) {
    namespace i18n = portable::i18n;
    using S=portable::EnchantStatus;
    switch(status) {
    case S::ready: return {};
    case S::success: return i18n::Tr("enchant.status.success");
    case S::unknown_recipe: return i18n::Tr("forge.status.unknown_recipe");
    case S::not_learned: return i18n::Tr("forge.status.not_learned");
    case S::insufficient_money: return i18n::Tr("forge.status.insufficient_money");
    case S::missing_material: return i18n::Tr("forge.status.missing_material");
    case S::invalid_material: return i18n::Tr("strengthen.status.invalid_material");
    case S::invalid_target: return i18n::Tr("strengthen.status.invalid_target");
    case S::equipped_target: return i18n::Tr("strengthen.status.equipped_target");
    case S::wrong_category: return i18n::Tr("strengthen.status.wrong_category");
    case S::insufficient_magic: return i18n::Tr("enchant.status.insufficient_magic");
    case S::same_skill: return i18n::Tr("enchant.status.same_skill");
    }
    return i18n::Tr("enchant.status.cannot");
}
}

struct RmlForgePresentation::Impl {
    enum class Mode { foundry, strengthening, enchantment };
    enum class Modal { none, confirm_replace, confirm, result };
    portable::PortableForge& forge;
    portable::PortableStrengthening& strengthening;
    portable::PortableEnchantment& enchantment;
    Mode mode{Mode::foundry};
    std::vector<portable::StrengthenRecipe> strengthenRecipes;
    std::vector<portable::EnchantRecipe> enchantRecipes;
    ForgePresentationCallbacks callbacks;
    std::shared_ptr<portable::ControlPageView> page,shopFrame,shopInfo;
    std::shared_ptr<portable::PromptView> confirmation,result;
    portable::ForgeOrigin origin{portable::ForgeOrigin::system};
    std::vector<const portable::ForgeRecipe*> recipes;
    std::map<unsigned,std::vector<ForgeMaterialChoice>> materialGroups;
    unsigned materialCategory{7u};
    std::span<const ForgeMaterialChoice> materials;
    std::optional<std::size_t> selectedRecipe,selectedMaterial;
    std::optional<std::uint32_t> enchantOldSkill;
    std::optional<bool> lastEnabled;
    Modal modal{Modal::none};
    bool active{},dirty{},closePending{},recipesDirty{},materialsDirty{},materialFocus{};
    std::string message;
    std::uint64_t order{};

    Impl(Rml::Context& context,std::string root,portable::UiReader reader,
         portable::PortableForge& owner,portable::PortableStrengthening& strength,
         portable::PortableEnchantment& enchant,ForgePresentationCallbacks ports)
        :forge(owner),strengthening(strength),enchantment(enchant),callbacks(std::move(ports)),
         page(rmlui::CreateControlPageView(context,root,reader,"SmithWindow")),
         shopFrame(rmlui::CreateControlPageView(context,root,reader,"frameToolbar")),
         shopInfo(rmlui::CreateControlPageView(context,root,reader,"gameInfo")),
         confirmation(rmlui::CreatePromptView(context,root,reader,portable::PromptKind::common,[this]{return ++order;})),
         result(rmlui::CreatePromptView(context,std::move(root),std::move(reader),portable::PromptKind::common,[this]{return ++order;})) {
        if(!callbacks.products || !callbacks.material_choices || !callbacks.material_name || !callbacks.material_count || !callbacks.foundry_enabled || !callbacks.closed || !callbacks.strengthen_choices || !callbacks.strengthen_sound || !callbacks.enchant_choices)
            throw std::invalid_argument("Forge presentation requires inventory and close callbacks");
        // The shared centered layout moves BtOk along with BtYes/BtNo, so it
        // requires CommonDialog, even when OK is hidden for confirmation.
        confirmation->SetVisible(portable::PromptControl::ok,false);
        result->SetVisible(portable::PromptControl::yes,false);
        result->SetVisible(portable::PromptControl::no,false);
        result->SetVisible(portable::PromptControl::ok,true);
        // The system menu already owns its toolbar. A shop has no such parent.
        shopFrame->BindInput([this](const portable::ControlPointerEvent& event){
            if(active && modal==Modal::none && event.kind==portable::ControlPointerEvent::Kind::activate
                && event.control=="btnClose")closePending=true;
        });
        page->BindInput([this](const portable::ControlPointerEvent& event){
            if(!active || modal!=Modal::none || !callbacks.foundry_enabled(origin) || event.kind!=portable::ControlPointerEvent::Kind::activate)return;
            if(event.control=="ButtonFound") SetMode(Mode::foundry);
            else if(event.control=="ButtonSmithery") SetMode(Mode::strengthening);
            else if(event.control=="ButtonAddMagic") SetMode(Mode::enchantment);
            else if(event.control=="ButtonLeft" || event.control=="ButtonRight") CycleMaterials(event.control=="ButtonRight");
            else if(event.control=="ListPrescription" && event.row>=0) SelectRecipe(static_cast<std::size_t>(event.row));
            else if(event.control=="ListEquipment" && event.row>=0) SelectMaterial(static_cast<std::size_t>(event.row));
            else if(event.control=="anniu1") Request();
        });
        confirmation->BindInput([this](bool key,std::uint32_t value){
            if(key && value==28u) Confirm(true);
            else if(key && value==1u) Confirm(false);
            else if(!key && value==static_cast<std::uint32_t>(portable::PromptControl::yes)) Confirm(true);
            else if(!key && value==static_cast<std::uint32_t>(portable::PromptControl::no)) Confirm(false);
        });
        result->BindInput([this](bool key,std::uint32_t value){
            if((key && (value==28u || value==1u)) || (!key && value==static_cast<std::uint32_t>(portable::PromptControl::ok))) {
                modal=Modal::none;dirty=true;
            }
        });
    }
    const portable::ForgeRecipe* Recipe()const {
        return selectedRecipe && *selectedRecipe<recipes.size()?recipes[*selectedRecipe]:nullptr;
    }
    const portable::StrengthenRecipe* StrengthRecipe()const {
        return selectedRecipe && *selectedRecipe<strengthenRecipes.size()?&strengthenRecipes[*selectedRecipe]:nullptr;
    }
    const portable::EnchantRecipe* EnchantRecipe()const {
        return selectedRecipe && *selectedRecipe<enchantRecipes.size()?&enchantRecipes[*selectedRecipe]:nullptr;
    }
    void ApplyModeVisuals() {
        for(const auto* panel:{"WindowEquipment","WindowEquipmentInfo","WindowEquipmentAttr"})
            page->SetVisible(panel,mode!=Mode::foundry);
        page->SetSelected("ButtonFound",mode==Mode::foundry);
        page->SetSelected("ButtonSmithery",mode==Mode::strengthening);
        page->SetSelected("ButtonAddMagic",mode==Mode::enchantment);
        const auto variant=mode==Mode::foundry?0u:mode==Mode::strengthening?1u:2u;
        page->SetVariant("StaticPrescriptionCaption",variant);
        page->SetVariant("ListPrescription",variant);
        page->SetListRows("ListPrescription",{});
        page->SetListColumns("ListPrescription",rmlui::ForgeColumns(mode==Mode::foundry),true);
        page->SetVariant("zuozi",variant);
    }
    void SetMode(Mode next) {
        if(mode==next)return;
        mode=next;selectedRecipe.reset();selectedMaterial.reset();materialFocus=false;
        ApplyModeVisuals();
        RefreshRecipes();
    }
    std::optional<std::uint32_t> Sequence()const {
        return selectedMaterial && *selectedMaterial<materials.size()?std::optional<std::uint32_t>{materials[*selectedMaterial].sequence}:std::nullopt;
    }
    void RefreshRecipes() {
        recipesDirty=true;
        if(mode==Mode::enchantment) {
            const auto old=EnchantRecipe()?std::optional<std::uint32_t>{EnchantRecipe()->id}:std::nullopt;
            enchantRecipes=enchantment.LearnedRecipes();selectedRecipe.reset();
            if(old)for(std::size_t i=0;i<enchantRecipes.size();++i)if(enchantRecipes[i].id==*old){selectedRecipe=i;break;}
            if(!selectedRecipe && !enchantRecipes.empty())selectedRecipe=0;
            RefreshMaterials();return;
        }
        if(mode==Mode::strengthening) {
            const auto old=StrengthRecipe()?std::optional<std::uint32_t>{StrengthRecipe()->id}:std::nullopt;
            strengthenRecipes=strengthening.LearnedRecipes();selectedRecipe.reset();
            if(old)for(std::size_t i=0;i<strengthenRecipes.size();++i)if(strengthenRecipes[i].id==*old){selectedRecipe=i;break;}
            if(!selectedRecipe && !strengthenRecipes.empty())selectedRecipe=0;
            RefreshMaterials();return;
        }
        const auto old=Recipe()?std::optional<std::uint32_t>{Recipe()->id}:std::nullopt;
        recipes.clear();
        for(const auto& recipe:forge.Recipes())
            if(forge.Evaluate(recipe.id,origin).status!=ForgeStatus::not_learned)recipes.push_back(&recipe);
        selectedRecipe.reset();
        if(old)for(std::size_t i=0;i<recipes.size();++i)if(recipes[i]->id==*old){selectedRecipe=i;break;}
        if(!selectedRecipe && !recipes.empty())selectedRecipe=0;
        RefreshMaterials();
    }
    void ShowMaterials(unsigned category){
        materialCategory=category;
        materials=materialGroups.at(category);
        selectedMaterial.reset();
        materialsDirty=dirty=true;
    }
    void CycleMaterials(bool forward){
        if(materialGroups.size()<2)return;
        auto group=materialGroups.find(materialCategory);
        if(forward){
            if(++group==materialGroups.end())group=materialGroups.begin();
        }else{
            if(group==materialGroups.begin())group=materialGroups.end();
            --group;
        }
        ShowMaterials(group->first);
        materialFocus=true;
    }
    void RefreshMaterials() {
        std::vector<ForgeMaterialChoice> choices;
        if(mode==Mode::enchantment) {
            if(const auto* recipe=EnchantRecipe())choices=callbacks.enchant_choices(*recipe);
        } else if(mode==Mode::strengthening) {
            if(const auto* recipe=StrengthRecipe())choices=callbacks.strengthen_choices(*recipe);
        } else if(const auto* recipe=Recipe())choices=callbacks.material_choices(*recipe);
        // Foundry lists the recipe's specific materials together. The other
        // tabs page through nonempty equipment types in the native order.
        materials={};
        materialGroups.clear();
        if(choices.empty() || mode==Mode::foundry){
            const unsigned category=choices.empty()?7u:choices.back().category;
            materialGroups.emplace(category,std::move(choices));
        }else{
            for(auto& item:choices)materialGroups[item.category].push_back(std::move(item));
        }
        ShowMaterials(materialGroups.begin()->first);
    }
    void SelectRecipe(std::size_t index) {
        if(index>=(mode==Mode::enchantment?enchantRecipes.size():mode==Mode::strengthening?strengthenRecipes.size():recipes.size()))return;
        if(!selectedRecipe || *selectedRecipe!=index){selectedRecipe=index;RefreshMaterials();}
        materialFocus=false;dirty=true;
    }
    void SelectMaterial(std::size_t index) {
        if(index>=materials.size())return;
        selectedMaterial=index;materialFocus=true;dirty=true;
    }
    void Request() {
        if(mode==Mode::enchantment) {
            const auto* recipe=EnchantRecipe();if(!recipe || !callbacks.foundry_enabled(origin))return;
            const auto sequence=Sequence();
            if(!sequence){message=forgeLang::Tr("strengthen.status.equipped_target");modal=Modal::result;dirty=true;return;}
            const auto evaluation=enchantment.Evaluate(recipe->id,*sequence,origin);
            if(evaluation.status!=portable::EnchantStatus::ready){message=EnchantStatusText(evaluation.status);modal=Modal::result;dirty=true;return;}
            enchantOldSkill=evaluation.current_skill;
            if(evaluation.replacing){
                message=forgeLang::Trf("forge.confirm.replace",{std::to_string(evaluation.current_skill)});
                modal=Modal::confirm_replace;
            } else {
                message=forgeLang::Trf("forge.confirm.enchant",{materials[*selectedMaterial].name,recipe->name,std::to_string(evaluation.fee)});
                modal=Modal::confirm;
            }
            dirty=true;return;
        }
        if(mode==Mode::strengthening) {
            const auto* recipe=StrengthRecipe();if(!recipe || !callbacks.foundry_enabled(origin))return;
            if(!Sequence()){message=forgeLang::Tr("strengthen.status.equipped_target");modal=Modal::result;dirty=true;return;}
            const auto evaluation=strengthening.Evaluate(recipe->id,*Sequence(),origin);
            if(evaluation.status!=portable::StrengthenStatus::ready){message=StrengthStatusText(evaluation.status);modal=Modal::result;dirty=true;return;}
            message=forgeLang::Trf("forge.confirm.strengthen",{materials[*selectedMaterial].name,std::to_string(evaluation.chance),std::to_string(evaluation.fee)});
            modal=Modal::confirm;dirty=true;return;
        }
        const auto* recipe=Recipe();if(!recipe || !callbacks.foundry_enabled(origin))return;
        const auto evaluation=forge.Evaluate(recipe->id,origin,Sequence());
        if(evaluation.status!=ForgeStatus::ready){message=StatusText(evaluation.status);modal=Modal::result;dirty=true;return;}
        message=forgeLang::Trf("forge.confirm.smelt",{recipe->name,std::to_string(evaluation.fee)});
        if(Sequence() && materials[*selectedMaterial].equipped)
            message+=forgeLang::Trf("forge.confirm.replace_equipped",{materials[*selectedMaterial].name});
        modal=Modal::confirm;dirty=true;
    }
    void Confirm(bool yes) {
        if(modal==Modal::confirm_replace) {
            if(!yes || !callbacks.foundry_enabled(origin)){modal=Modal::none;dirty=true;return;}
            const auto* recipe=EnchantRecipe();const auto sequence=Sequence();
            if(!recipe || !sequence){modal=Modal::none;dirty=true;return;}
            const auto evaluation=enchantment.Evaluate(recipe->id,*sequence,origin);
            if(evaluation.status!=portable::EnchantStatus::ready){message=EnchantStatusText(evaluation.status);modal=Modal::result;dirty=true;return;}
            if(!enchantOldSkill || evaluation.current_skill!=*enchantOldSkill){message=forgeLang::Tr("forge.status.skill_changed");modal=Modal::result;dirty=true;return;}
            message=forgeLang::Trf("forge.confirm.enchant",{materials[*selectedMaterial].name,recipe->name,std::to_string(evaluation.fee)});
            modal=Modal::confirm;dirty=true;return;
        }
        if(modal!=Modal::confirm)return;
        if(!yes || !callbacks.foundry_enabled(origin)){modal=Modal::none;dirty=true;return;}
        if(mode==Mode::enchantment) {
            const auto* recipe=EnchantRecipe();const auto sequence=Sequence();
            if(!recipe || !sequence){modal=Modal::none;dirty=true;return;}
            const auto evaluation=enchantment.Evaluate(recipe->id,*sequence,origin);
            if(evaluation.status!=portable::EnchantStatus::ready){message=EnchantStatusText(evaluation.status);modal=Modal::result;dirty=true;return;}
            if(!enchantOldSkill || evaluation.current_skill!=*enchantOldSkill){message=forgeLang::Tr("forge.status.skill_changed");modal=Modal::result;dirty=true;return;}
            const auto outcome=enchantment.Apply(recipe->id,*sequence,origin);
            if(outcome.status==portable::EnchantStatus::success){message=forgeLang::Tr("enchant.status.success");callbacks.strengthen_sound(true);}
            else message=EnchantStatusText(outcome.status);
            modal=Modal::result;RefreshRecipes();dirty=true;return;
        }
        if(mode==Mode::strengthening) {
            const auto* recipe=StrengthRecipe();const auto sequence=Sequence();
            if(!recipe || !sequence){modal=Modal::none;dirty=true;return;}
            const auto outcome=strengthening.Apply(recipe->id,*sequence,origin);
            if(outcome.status==portable::StrengthenStatus::success || outcome.status==portable::StrengthenStatus::failed) {
                const bool success=outcome.status==portable::StrengthenStatus::success;
                message=success?forgeLang::Tr("strengthen.status.success"):forgeLang::Tr("strengthen.status.failed");callbacks.strengthen_sound(success);
            } else message=StrengthStatusText(outcome.status);
            modal=Modal::result;RefreshRecipes();dirty=true;return;
        }
        const auto* recipe=Recipe();
        if(!recipe){modal=Modal::none;dirty=true;return;}
        const auto outcome=forge.Craft(recipe->id,origin,Sequence());
        if(outcome.status==ForgeStatus::ready)callbacks.strengthen_sound(true);
        message=outcome.status==ForgeStatus::ready?forgeLang::Tr("forge.status.done"):StatusText(outcome.status);
        modal=Modal::result;RefreshRecipes();dirty=true;
    }
    void Hide() {
        closePending=false;active=false;modal=Modal::none;
        page->PointerCancel();page->SetPresented(false);
        if(shopFrame->Presented()){shopFrame->PointerCancel();shopFrame->SetPresented(false);}
        if(shopInfo->Presented())shopInfo->SetPresented(false);
        confirmation->SetPresented(false);result->SetPresented(false);
    }
    void Sync() {
        if(closePending){Hide();callbacks.closed(origin);return;}
        if(!active)return;
        const bool enabled=callbacks.foundry_enabled(origin);
        if(!lastEnabled || *lastEnabled!=enabled){lastEnabled=enabled;dirty=true;}
        if(!dirty)return;
        dirty=false;
        // Replacing rows cancels pointer capture and resets the viewport.
        // A selection or dialog change alone does not invalidate the data.
        if(recipesDirty){
            recipesDirty=false;
            std::vector<portable::ControlListRow> rows;
            const auto requirementRow=[&](const auto& recipe,auto requirement){
                portable::ControlListRow row;row.key=recipe.id;row.text=recipe.name;
                row.cells={{recipe.id,recipe.name},{recipe.id,std::to_string(requirement)}};
                rows.push_back(std::move(row));
            };
            if(mode==Mode::enchantment) {
                for(const auto& recipe:enchantRecipes)requirementRow(recipe,recipe.required_magic);
            } else if(mode==Mode::strengthening) {
                for(const auto& recipe:strengthenRecipes)requirementRow(recipe,recipe.required_potential);
            } else for(const auto* recipe:recipes){
                portable::ControlListRow row;row.key=recipe->id;row.text=recipe->name;
                row.cells.push_back({recipe->id,recipe->name});
                rmlui::AppendRecipeProductCells(row,*callbacks.products,recipe->product);
                rows.push_back(std::move(row));
            }
            page->SetListRows("ListPrescription",rows);
        }
        if(materialsDirty){
            materialsDirty=false;
            page->SetVariant("StaticEquipmentCaption",std::min(materialCategory,7u));
            page->SetVisible("ButtonLeft",materialGroups.size()>1);
            page->SetVisible("ButtonRight",materialGroups.size()>1);
            std::vector<portable::ControlListRow> rows;
            for(const auto& material:materials){
                portable::ControlListRow row;row.key=material.sequence;
                row.text=material.name+(material.equipped?forgeLang::Tr("forge.label.equipped"):"");
                row.cells.push_back({material.sequence,row.text});
                row.cells.push_back({material.sequence,material.level});
                rows.push_back(std::move(row));
            }
            page->SetListRows("ListEquipment",rows);
        }
        const auto select=[this](const char* list, std::optional<std::size_t> index){
            page->SetListSelected(list,index?static_cast<int>(*index):-1);
            if(index)page->ScrollListRow(list,static_cast<unsigned>(*index),false);
        };
        select("ListPrescription",selectedRecipe);
        select("ListEquipment",selectedMaterial);
        std::string description,details,equipmentDetails;
        if(mode==Mode::enchantment) {
            if(const auto* recipe=EnchantRecipe()){
                description=recipe->description+"  "+forgeLang::Trf("forge.label.need_spirit",{std::to_string(recipe->required_magic)});
                details=ForgeRecipeAttributes(*recipe,callbacks);
            }
        } else if(mode==Mode::strengthening) {
            if(const auto* recipe=StrengthRecipe()){
                description=recipe->description+"  "+forgeLang::Trf("forge.label.need_potential",{std::to_string(recipe->required_potential)});
                details=ForgeRecipeAttributes(*recipe,callbacks);
            }
        } else if(const auto* recipe=Recipe()){
            description=recipe->description;
            for(const auto& m:recipe->materials){if(!details.empty())details+='\n';details+=callbacks.material_name(m.id)+" ×"+std::to_string(m.quantity);
                if(m.equipment)details+=forgeLang::Trf("forge.label.available",{std::to_string(materials.size())});
                else details+=forgeLang::Trf("forge.label.owned",{std::to_string(callbacks.material_count(m.id))});}
        }
        page->SetEnabled("ListPrescription",enabled);
        page->SetEnabled("ListEquipment",enabled && mode!=Mode::foundry);
        page->SetVisible("ImgDisusedMask",!enabled);
        page->SetText("EditPrescriptionInfo",description);
        page->SetText("EditPrescriptionAttr",details);
        page->SetText("EditEquipmentInfo",selectedMaterial && *selectedMaterial<materials.size()?materials[*selectedMaterial].name:std::string{});
        if(mode==Mode::foundry)if(const auto* recipe=Recipe()){
            const auto evaluation=forge.Evaluate(recipe->id,origin,Sequence());
            equipmentDetails=StatusText(evaluation.status);
            if(evaluation.fee){
                if(!equipmentDetails.empty())equipmentDetails+='\n';
                equipmentDetails+=forgeLang::Trf("forge.label.cost",{std::to_string(evaluation.fee)});
            }
        }
        if(((mode==Mode::strengthening && StrengthRecipe()) || (mode==Mode::enchantment && EnchantRecipe())) && !Sequence())
            equipmentDetails=forgeLang::Tr("strengthen.status.equipped_target");
        if(mode==Mode::strengthening)if(const auto* recipe=StrengthRecipe())if(const auto sequence=Sequence()){
            const auto evaluation=strengthening.Evaluate(recipe->id,*sequence,origin);
            equipmentDetails=forgeLang::Trf("forge.label.potential",{std::to_string(evaluation.current_potential)});
            if(evaluation.status==portable::StrengthenStatus::ready)
                equipmentDetails+="\n"+forgeLang::Trf("forge.label.remaining",{std::to_string(evaluation.result_potential)})
                    +"\n"+forgeLang::Trf("forge.label.chance",{std::to_string(evaluation.chance)});
            else equipmentDetails+="\n"+StrengthStatusText(evaluation.status);
            if(evaluation.fee)equipmentDetails+="\n"+forgeLang::Trf("forge.label.cost",{std::to_string(evaluation.fee)});
        }
        if(mode==Mode::enchantment)if(const auto* recipe=EnchantRecipe())if(const auto sequence=Sequence()){
            const auto evaluation=enchantment.Evaluate(recipe->id,*sequence,origin);
            equipmentDetails=forgeLang::Trf("forge.label.spirit",{std::to_string(evaluation.current_magic)});
            if(evaluation.fee)equipmentDetails+="\n"+forgeLang::Trf("forge.label.cost",{std::to_string(evaluation.fee)});
            if(evaluation.status!=portable::EnchantStatus::ready)equipmentDetails+="\n"+EnchantStatusText(evaluation.status);
            if(evaluation.current_skill)equipmentDetails+="\n"+forgeLang::Trf("forge.label.skill",{std::to_string(evaluation.current_skill)});
        }
        page->SetText("EditEquipmentAttr",equipmentDetails);
        const bool hasRecipe=mode==Mode::enchantment?EnchantRecipe()!=nullptr:mode==Mode::strengthening?StrengthRecipe()!=nullptr:Recipe()!=nullptr;
        page->SetVisible("anniu1",hasRecipe);page->SetEnabled("anniu1",enabled && hasRecipe);page->SetText("anniu1",mode==Mode::enchantment?forgeLang::Tr("rml.smith.enchant"):mode==Mode::strengthening?forgeLang::Tr("rml.smith.strengthen"):forgeLang::Tr("forge.label.smelt"));
        if(modal==Modal::confirm || modal==Modal::confirm_replace){confirmation->SetText(message);portable::LayoutGamePrompt(*confirmation);confirmation->SetPresented(true);}else confirmation->SetPresented(false);
        if(modal==Modal::result){result->SetText(message);portable::LayoutGamePrompt(*result);result->SetPresented(true);}else result->SetPresented(false);
    }
    template<typename Dispatch> void Pointer(Dispatch dispatch){
        if(!active)return;
        if(auto* prompt=Prompt()){dispatch(*prompt);return;}
        if(shopFrame->Presented())dispatch(*shopFrame);
        dispatch(*page);
    }
    portable::PromptView* Prompt()const {return modal==Modal::confirm || modal==Modal::confirm_replace?confirmation.get():modal==Modal::result?result.get():nullptr;}
};

RmlForgePresentation::RmlForgePresentation(Rml::Context& c,std::string root,portable::UiReader reader,portable::PortableForge& forge,portable::PortableStrengthening& strengthening,portable::PortableEnchantment& enchantment,ForgePresentationCallbacks callbacks)
    :impl_(std::make_unique<Impl>(c,std::move(root),std::move(reader),forge,strengthening,enchantment,std::move(callbacks))){}
RmlForgePresentation::~RmlForgePresentation()=default;
void RmlForgePresentation::Open(portable::ForgeOrigin origin) {
    auto& p=*impl_;
    if(p.active)throw std::logic_error("Forge already active");
    if(origin==portable::ForgeOrigin::shop && !p.callbacks.refresh_shop_info)
        throw std::logic_error("Shop forge requires a game info source");
    p.origin=origin;
    p.mode=Impl::Mode::foundry;
    p.active=true;
    p.closePending=false;
    p.lastEnabled.reset();
    p.modal=Impl::Modal::none;
    p.materialFocus=false;
    if(origin==portable::ForgeOrigin::shop){
        p.shopFrame->SetPresented(true);
        p.shopInfo->SetPresented(true);
        // The shop has no system help controller.
        p.shopInfo->SetVisible("btnHelp",false);
        p.callbacks.refresh_shop_info(*p.shopInfo);
    }
    p.page->SetPresented(true);
    p.page->SetVisible("StaticImageSystemBar",origin==portable::ForgeOrigin::shop);
    p.page->SetVisible("ImgDisusedMask",false);
    p.page->SetEnabled("ButtonSmithery",true);
    p.page->SetEnabled("ButtonAddMagic",true);
    // SmithWindow paints its own headings. Reserve their band for drawing
    // and hit testing instead of placing the first item over the labels.
    p.page->SetListColumns("ListEquipment",rmlui::ForgeColumns(false),true);
    p.ApplyModeVisuals();
    p.RefreshRecipes();
}
void RmlForgePresentation::Close(){impl_->Hide();}
bool RmlForgePresentation::IsActive()const noexcept{return impl_->active;}
bool RmlForgePresentation::ModalActive()const noexcept{return impl_->active && impl_->modal!=Impl::Modal::none;}
bool RmlForgePresentation::Hit(float x,float y)const{if(!impl_->active)return false;if(impl_->Prompt())return true;const auto r=impl_->page->Rectangle("Root");return x>=r[0] && y>=r[1] && x<r[0]+r[2] && y<r[1]+r[3];}
void RmlForgePresentation::Update(float elapsed){
    auto& p=*impl_;p.Sync();
    if(!p.active)return;
    if(p.shopFrame->Presented())p.shopFrame->Update(elapsed);
    if(p.shopInfo->Presented()){
        p.callbacks.refresh_shop_info(*p.shopInfo);
        p.shopInfo->Update(elapsed);
    }
    p.page->Update(elapsed);
}
void RmlForgePresentation::Draw(float elapsed){auto& p=*impl_;if(!p.active)return;if(auto* modal=p.Prompt())modal->Draw(elapsed);else p.page->Draw(elapsed);}
bool RmlForgePresentation::Key(std::uint32_t key){auto& p=*impl_;if(!p.active)return false;if(auto* modal=p.Prompt()){modal->Key(key);return true;}
    if(key==1u){p.closePending=true;return true;}if(key==28u){p.Request();return true;}
    if(key==2u || key==3u || key==4u || key==15u){
        const auto next=key==2u?Impl::Mode::foundry:key==3u?Impl::Mode::strengthening:key==4u?Impl::Mode::enchantment:
            p.mode==Impl::Mode::foundry?Impl::Mode::strengthening:p.mode==Impl::Mode::strengthening?Impl::Mode::enchantment:Impl::Mode::foundry;
        p.SetMode(next);return true;
    }
    if(!p.callbacks.foundry_enabled(p.origin))return false;
    if(key==203u || key==205u){p.materialFocus=key==203u;return true;}
    if(key==200u || key==208u){
        p.page->SetListHover(p.materialFocus?"ListEquipment":"ListPrescription",-1,false);
        const bool forward=key==208u;if(p.materialFocus){if(p.materials.empty())return true;if(!p.selectedMaterial){p.SelectMaterial(0);return true;}const auto i=*p.selectedMaterial;p.SelectMaterial(forward?std::min(i+1,p.materials.size()-1):(i?i-1:0));}else{const auto count=p.mode==Impl::Mode::enchantment?p.enchantRecipes.size():p.mode==Impl::Mode::strengthening?p.strengthenRecipes.size():p.recipes.size();if(!count)return true;const auto i=p.selectedRecipe.value_or(0);p.SelectRecipe(forward?std::min(i+1,count-1):(i?i-1:0));}return true;}return false;}
void RmlForgePresentation::PointerMove(float x,float y){impl_->Pointer([=](auto& view){view.PointerMove(x,y);});}
void RmlForgePresentation::PointerDown(){impl_->Pointer([](auto& view){view.PointerDown();});}
void RmlForgePresentation::PointerUp(){impl_->Pointer([](auto& view){view.PointerUp();});}
void RmlForgePresentation::PointerCancel(){impl_->Pointer([](auto& view){view.PointerCancel();});}
void RmlForgePresentation::Scroll(float steps){if(impl_->active && !impl_->Prompt())impl_->page->Scroll(-steps*30.f);}
namespace {
std::string EquipmentDisplayName(const portable::EquipmentCatalog& catalog,const portable::EquipmentDefinition& definition) {
    auto text=rmlui::EquipmentDisplayText(catalog,definition,"EA_NAME");
    if(text.empty())return "#"+std::to_string(definition.id);
    return text;
}
}
std::unique_ptr<RmlForgePresentation> CreateRmlChapterForgePresentation(
    portable::ChapterHost& host,Rml::Context& context,std::string assets,portable::UiReader reader,
    std::function<void(portable::ForgeOrigin)> closed) {
    if(!host.player_equipment || !host.inventory || !closed)
        throw std::invalid_argument("Forge requires live chapter equipment and close callback");
    auto& forge=portable::EnsureChapterForge(host);
    auto& strengthening=portable::EnsureChapterStrengthening(host);
    auto& enchantment=portable::EnsureChapterEnchantment(host);
    ForgePresentationCallbacks callbacks;
    callbacks.products=&host.equipment_catalog;
    callbacks.refresh_shop_info=[&host](portable::ControlPageView& info){
        UpdateGameInfo(info,*host.inventory,host.game_clock);
    };
    callbacks.material_choices=[&host](const portable::ForgeRecipe& recipe){
        std::vector<ForgeMaterialChoice> choices;
        for(const auto& material:recipe.materials){
            if(!material.equipment)continue;
            for(const auto& instance:host.player_equipment->Instances())
                if(instance.definition==material.id && host.player_equipment->CanUseForgeMaterial(instance.sequence))
                    choices.push_back({instance.sequence,EquipmentDisplayName(host.equipment_catalog,instance.snapshot),
                                       host.player_equipment->IsEquipped(instance.sequence),
                                       rmlui::EquipmentLevel(instance.snapshot),instance.snapshot.type});
        }
        return choices;
    };
    callbacks.material_name=[&host](std::uint32_t id){
        if(const auto it=host.property_catalog.find(id);it!=host.property_catalog.end())return it->second.name;
        const auto& definitions=host.player_equipment->Stock().Catalog().definitions;
        if(const auto it=definitions.find(id);it!=definitions.end())return EquipmentDisplayName(host.equipment_catalog,it->second);
        return std::string("#")+std::to_string(id);
    };
    callbacks.material_count=[&host](std::uint32_t id){return host.inventory->Count(id);};
    callbacks.strengthen_choices=[&host](const portable::StrengthenRecipe& recipe){
        std::vector<ForgeMaterialChoice> choices;
        for(const auto& instance:host.player_equipment->Stock().Instances()) {
            const auto category=instance.snapshot.type;
            if(category>=recipe.eligible_categories.size() || recipe.eligible_categories[category]<=0 || host.player_equipment->IsEquipped(instance.sequence))continue;
            choices.push_back({instance.sequence,EquipmentDisplayName(host.equipment_catalog,instance.snapshot),false,rmlui::EquipmentLevel(instance.snapshot),category});
        }
        return choices;
    };
    callbacks.enchant_choices=[&host](const portable::EnchantRecipe& recipe){
        std::vector<ForgeMaterialChoice> choices;
        for(const auto& instance:host.player_equipment->Stock().Instances()) {
            const auto category=instance.snapshot.type;
            if(category>=recipe.eligible_categories.size() || recipe.eligible_categories[category]<=0 || host.player_equipment->IsEquipped(instance.sequence))continue;
            choices.push_back({instance.sequence,EquipmentDisplayName(host.equipment_catalog,instance.snapshot),false,rmlui::EquipmentLevel(instance.snapshot),category});
        }
        return choices;
    };
    callbacks.strengthen_sound=[&host](bool success){
        if(!host.sound_services)throw std::logic_error("strengthening sound service is unavailable");
        (void)host.sound_services->PlayUiSound(success?"wa09":"wa09a",1u);
    };
    callbacks.foundry_enabled=[&host](portable::ForgeOrigin origin){
        if(origin==portable::ForgeOrigin::system)return true;
        return std::bit_cast<std::int32_t>(host.game_entries.Get(16).value_or(0u))>0;
    };
    callbacks.closed=std::move(closed);
    return std::make_unique<RmlForgePresentation>(context,std::move(assets),std::move(reader),forge,strengthening,enchantment,std::move(callbacks));
}
}
