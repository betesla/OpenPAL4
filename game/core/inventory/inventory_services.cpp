#include "core/inventory/inventory_services.h"
#include "core/base/game_text_format.h"
#include "core/resources/original_database.h"
#include <algorithm>
#include "core/scripting/script_inventory_change.h"
#include <stdexcept>
namespace pal4::portable {
namespace {
void Require(bool ok,const char* error){if(!ok)throw std::logic_error(error);}
}
struct InventoryServices::Impl final:pal4::IScriptInventoryChangeRuntime {
    ::pal4::portable::Inventory& inventory;const PropertyCatalog& catalog;TextLookup text;Hint hint;Sound sound;std::string buffer;bool buffer_active{};
    LayerLedger* layers{};std::function<LayerContext()> context;std::function<std::set<std::string>()> active;bool notify{true};
    Impl(::pal4::portable::Inventory& i,const PropertyCatalog& c,TextLookup t,Hint h,Sound s):inventory(i),catalog(c),text(std::move(t)),hint(std::move(h)),sound(std::move(s)){Require(bool(text) && bool(hint) && bool(sound),"inventory presentation services are missing");}
    std::uint32_t UiFrameManager() override{return 1;}
    std::uint32_t CreateHintWindow(std::uint32_t frames) override{Require(frames==1,"invalid inventory hint manager");return 2;}
    std::uint32_t GameDatabase() override{return 0x100;}
    std::uint8_t HasProperty(std::uint32_t db,std::uint32_t id) override{Require(db==0x100,"invalid inventory database");return catalog.contains(id);}
    std::uint32_t FindProperty(std::uint32_t db,std::uint32_t id) override{Require(db==0x100 && catalog.contains(id),"invalid inventory property lookup");return id;}
    std::uint32_t Inventory() override{return 3;}
    void AddItem(std::uint32_t owner,std::uint32_t id,std::int32_t count) override{Require(owner==3,"invalid inventory owner");if(layers){if(count<0)throw std::invalid_argument("negative grant");LayerDelta d;d.items[id]=count;notify=layers->Commit(inventory,context(),d,active());}else inventory.Add(id,count);}
    void RemoveItem(std::uint32_t owner,std::uint32_t id,std::int32_t count) override{Require(owner==3,"invalid inventory owner");if(layers){if(count<0)throw std::invalid_argument("negative consumption");LayerDelta d;d.items[id]=-std::int64_t(count);notify=layers->Commit(inventory,context(),d,active());}else inventory.Remove(id,count);}
    void InitializeTextBuffer() override{Require(!buffer_active,"inventory text buffer reentry");buffer.clear();buffer_active=true;}
    std::string_view PropertyName(std::uint32_t id) override{return catalog.at(id).name;}
    std::string format;
    std::string_view GameString(std::uint32_t table,std::uint32_t id) override{Require(table==0x134 && (id==251 || id==252),"invalid inventory GameString request");const auto value=text(id);Require(value.has_value(),"original inventory message is missing");format=*value;return format;}
    void FormatText(std::string_view pattern,std::string_view name,std::int32_t count) override{
        Require(buffer_active && pattern.size()<=65536,"invalid inventory message format");unsigned names{},counts{};
        for(std::size_t p=0;p<pattern.size();++p){if(pattern[p]!='%'){buffer+=pattern[p];continue;}
            Require(++p<pattern.size(),"truncated inventory format token");
            if(pattern[p]=='%')buffer+='%';else if(pattern[p]=='s'){buffer+=name;++names;}else if(pattern[p]=='d'){buffer+=std::to_string(count);++counts;}
            else throw std::runtime_error("unsupported inventory message format token");
        }
        Require(names==1 && counts==1,"inventory message substitutions differ from original");
    }
    std::string_view TextBuffer() override{Require(buffer_active,"inventory text buffer is inactive");return buffer;}
    void ShowHint(std::uint32_t window,std::string_view value,float x,float y,float duration,std::uint32_t mode,std::uint32_t enabled) override{Require(window==2 && mode==0 && enabled==1,"invalid inventory hint binding");if(notify)hint(value,x,y,duration);}
    std::uint32_t AudioManager() override{return 4;}
    void PlaySound(std::uint32_t audio,std::uint8_t flag,std::string_view path,std::uint32_t mode) override{Require(audio==4 && flag==1 && mode==1,"invalid inventory sound binding");
        if(path=="gamedata\\PALSound\\WA06.wav"){if(notify)sound("WA06",mode);}else if(path=="gamedata\\PALSound\\WA07.wav"){if(notify)sound("WA07",mode);}else throw std::logic_error("invalid inventory sound resource");}
    std::uint8_t CleanupTextBuffer() noexcept override{buffer.clear();buffer_active=false;return 1;}
};
InventoryServices::InventoryServices(Inventory& i,const PropertyCatalog& c,TextLookup t,Hint h,Sound s):impl_(std::make_unique<Impl>(i,c,std::move(t),std::move(h),std::move(s))){}
InventoryServices::~InventoryServices()=default;
void InventoryServices::BindLayers(LayerLedger* ledger,std::function<LayerContext()> context,std::function<std::set<std::string>()> active){
    if(ledger && (!context || !active))throw std::invalid_argument("layer host callbacks required");
    impl_->layers=ledger;impl_->context=std::move(context);impl_->active=std::move(active);
}
bool InventoryServices::ApplyLayerAction(const LayerDelta& delta){if(!impl_->layers)throw std::logic_error("layer host is not bound");return impl_->layers->Commit(impl_->inventory,impl_->context(),delta,impl_->active());}
void InventoryServices::Add(std::uint32_t id,std::int32_t count,bool hint){impl_->notify=true;(void)pal4::ScriptInventoryChange::Add(id,count,hint,*impl_);}
void InventoryServices::Remove(std::uint32_t id,std::int32_t count,bool hint){impl_->notify=true;(void)pal4::ScriptInventoryChange::Remove(id,count,hint,*impl_);}
void InventoryServices::AddPrescription(const OriginalTable& table,std::uint32_t id,bool show_hint){
    if(impl_->layers)throw std::logic_error("layered prescription is not implemented");
    const auto column=[&](std::string_view name){
        const auto field=std::ranges::find(table.fields,name,&RoleField::name);
        if(field==table.fields.end())throw std::logic_error("original prescription field is missing");
        return static_cast<std::size_t>(field-table.fields.begin());
    };
    const auto id_column=column("ID");
    const auto record=std::ranges::find_if(table.rows,[&](const auto& row){
        return std::get<std::uint32_t>(row.at(id_column))==id;
    });
    if(record==table.rows.end())return;

    auto& p=*impl_;
    (void)p.inventory.LearnPrescription(std::get<std::uint32_t>(record->at(column("TYPE"))),id);
    if(!show_hint)return;
    const auto pattern=p.text(0x7au);
    if(!pattern)throw std::logic_error("original prescription message is missing");
    const auto& name=std::get<std::string>(record->at(column("PRA_NAME")));
    p.hint(pal4::FormatGameTextArgument(*pattern,name),0.5f,0.15f,1.f);
    p.sound("WA06",1u);
}
}
