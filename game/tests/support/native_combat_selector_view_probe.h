#pragma once
#include "core/combat/native_combat_selector_layout.h"
#include "core/combat/native_combat_list_selector.h"
#include "ui/game/native_control_list_binding.h"
#include "core/combat/native_magic_window_records.h"
#include "core/inventory/native_inventory_session.h"
#include "core/scripting/native_event_handler_array.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_presentation.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "../rmlui/native_source_layout_absence.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <iostream>
#include <cmath>
namespace pal4::test {
// Explicit learned/MP/eligibility fixture; actual catalogs, original algorithms,
// native inventory and DLL controls form the comparison. No combat is claimed.
inline void VerifyNativeCombatSelectorViews(NativeCeguiUiSession& ui,const std::filesystem::path& root,
    const NativeGameDatabase& db,std::uintptr_t window,unsigned manager){
    const auto check=[](bool v,const char* m){if(!v)throw std::runtime_error(m);};
    const auto module=GetModuleHandleW(L"CEGUIBase.dll");
    const auto word=[](unsigned a){return *reinterpret_cast<const unsigned*>(a);};
    const auto text=[&](unsigned item,bool control){const auto value=detail::Export<const void* (__thiscall*)(const void*)>(module,control?"?getText@Window@CEGUI@@QBEABVString@2@XZ":"?getText@ListboxItem@CEGUI@@QBEABVString@2@XZ")(reinterpret_cast<void*>(item));return std::string(detail::Export<const char* (__thiscall*)(const void*)>(module,"?c_str@String@CEGUI@@QBEPBDXZ")(value));};
    NativeMagicWindowRecords records(db);NativeInventorySession inventory;check(inventory.Start()!=0,"selector fixture inventory starts");inventory.BindDatabase(db);
    std::vector<unsigned> stock_notifications;inventory.BindItemObserver([&](unsigned id){check(inventory.PropertyAddress(id)!=0,"fixture item observer receives real property ID");stock_notifications.push_back(id);});
    for(unsigned i=0;i<inventory.PropertyRecordCount();++i)(void)inventory.AddItem(word(inventory.PropertyRecordAt(i)),7);
    std::array<std::vector<unsigned>,5> learned;unsigned n{};for(const auto& record:records.Magic())learned[n++%5].push_back(record.key);
    std::vector<unsigned> stunts;for(const auto& record:records.Stunts())stunts.push_back(record[0]);
    struct Cell{unsigned key{};std::string text;bool disabled{};std::array<float,2> image{};bool operator==(const Cell&)const=default;};
    struct Page{std::vector<std::array<Cell,2>> rows;std::vector<std::array<bool,3>> buttons;std::string description;int hover{-1};bool operator==(const Page&)const=default;};
    std::vector<Page> reference;unsigned states{},cells{},pointer_selections{},contexts{},disabled_checks{};
    constexpr std::array layouts{"CombatMagicSelectWindow","CombatPropertySelectWindow","CombatStuntSelectWindow"};
    constexpr std::array prefixes{"MagicSelectWindow","PropertySelectWindow","StuntSelectWindow"};
    std::array<std::map<std::string,std::array<float,4>>,3> source_rectangles;unsigned geometry_controls{};
    portable::DialogAssets assets([&ui](auto member){return ui.ReadUiResource(member);});
    const auto menu_visible=ui.UiPresentation()->Visible();ui.UiPresentation()->SetVisible(false);
    for(unsigned modern=0;modern<2;++modern){unsigned index{};
        for(unsigned kind=0;kind<3;++kind){
            std::shared_ptr<portable::ControlPageView> view;
            if(modern)view=kind==0?ui.UiPresentation()->CreateCombatMagicSelector():kind==1?ui.UiPresentation()->CreateCombatPropertySelector():ui.UiPresentation()->CreateCombatStuntSelector();
            NativeCombatSelectorLayout layout(static_cast<NativeCombatSelectorKind>(kind),ui,root,{},view);
            check(layout.SubscriptionCount()==(modern?0u:kind==0?8u:kind==1?6u:3u),"selector DLL subscription count");
            check(layout.PresentationSubscriptionCount()==(modern?(kind==0?8u:kind==1?6u:3u):0u),"selector value subscription count");
            NativeCombatListSelector* current{};NativeEventHandlerArray active(
                [&](auto f,auto slot){return current->InvokeVirtual(f,slot);},
                [&](auto f,auto slot,auto event){return current->InvokePredicate(f,slot,event);});
            unsigned selected_count{},selected_id{};int mp=100000;bool eligible=true;
            const auto selected=[&](unsigned record){if(record){++selected_count;selected_id=word(record);}bool rejected{};try{current->Close();}catch(const std::logic_error&){rejected=true;}check(rejected,"selector synchronous callback retains controller");current->Reset();};
            std::unique_ptr<NativeCombatListSelector> selector;
            if(kind==0)selector=std::make_unique<NativeCombatListSelector>(layout,records,db,active,manager,0x1000u,
                [&](unsigned,unsigned group){return learned.at(group);},[&](unsigned,unsigned){return mp;},selected);
            else if(kind==1)selector=std::make_unique<NativeCombatListSelector>(layout,inventory,db,active,manager,0x1000u,selected);
            else selector=std::make_unique<NativeCombatListSelector>(layout,records,db,active,manager,0x1000u,
                NativeCombatListSelector::StuntServices{[&](unsigned){return stunts;},[&](unsigned,unsigned){return eligible;}},selected);
            current=selector.get();
            const auto press=[&](unsigned scan){std::array<unsigned,5> event{};event[4]=scan;const auto handled=active.DispatchKeyDown(active.GetLast(),reinterpret_cast<unsigned>(event.data()));layout.RethrowEventError();return handled;};
            const auto snapshot=[&]{Page page;
                if(modern){const auto state=layout.Presentation()->Snapshot(layout.List());page.hover=state.hover;page.description=view->Snapshot().controls.at("EditDescription").text.value_or("");
                    for(const auto& row:state.rows){check(row.cells.size()==2,"selector two value columns");std::array<Cell,2> cells;for(unsigned c=0;c<2;++c){const auto& source=row.cells[c];cells[c]={source.key,source.text,source.dimmed,{}};if(source.image)cells[c].image={source.image->logical_width,source.image->logical_height};}page.rows.push_back(std::move(cells));}
                    check(rmlui::test::SourceLayoutAbsent(ui,layouts[kind],prefixes[kind]),"modern selector source DLL controls remain");
                }else{page.description=text(layout.Description(),true);const auto list=reinterpret_cast<void*>(layout.List());const auto count=detail::Export<unsigned (__thiscall*)(const void*)>(module,"?getRowCount@MultiColumnList@CEGUI@@QBEIXZ")(list);
                    const auto hovered=reinterpret_cast<unsigned>(detail::Export<void* (__thiscall*)(const void*)>(module,"?getHoverItem@MultiColumnList@CEGUI@@QBEPAVListboxItem@2@XZ")(list));
                    for(unsigned row=0;row<count;++row){std::array<Cell,2> cells;for(unsigned c=0;c<2;++c){const std::array grid{row,c};const auto item=reinterpret_cast<unsigned>(detail::Export<void* (__thiscall*)(const void*,const void*)>(module,"?getItemAtGridReference@MultiColumnList@CEGUI@@QBEPAVListboxItem@2@ABUMCLGridRef@2@@Z")(list,grid.data()));cells[c]={word(item+312u),text(item,false),*reinterpret_cast<const unsigned char*>(item+421u)!=0,{}};if(!c){if(item==hovered)page.hover=int(row);if(kind!=1)if(const auto image=word(item+528u))cells[c].image={*reinterpret_cast<const float*>(image+28u),*reinterpret_cast<const float*>(image+32u)};}}page.rows.push_back(std::move(cells));}
                }
                for(unsigned i=0;i<(kind==0?5u:kind==1?3u:0u);++i){const auto control=layout.Word(68u+i*4u);
                    if(modern){const auto& name=layout.Presentation()->controls.Name(control);page.buttons.push_back({view->IsEnabled(name),view->IsSelected(name),view->IsVisible(name,false)});}
                    else page.buttons.push_back({!detail::Export<bool (__thiscall*)(const void*,bool)>(module,"?isDisabled@Window@CEGUI@@QBE_N_N@Z")(reinterpret_cast<void*>(control),false),detail::Export<bool (__thiscall*)(const void*)>(module,"?isSelected@ButtonBase@CEGUI@@QBE_NXZ")(reinterpret_cast<void*>(control)),detail::Export<bool (__thiscall*)(const void*,bool)>(module,"?isVisible@Window@CEGUI@@QBE_N_N@Z")(reinterpret_cast<void*>(control),false)});
                }return page;
            };
            const auto compare=[&]{const auto state=snapshot();if(!modern)reference.push_back(state);else{if(!(reference.at(index)==state)){std::cerr<<"selector mismatch kind="<<kind<<" state="<<index<<" rows="<<state.rows.size()<<" reference="<<reference.at(index).rows.size()<<" hover="<<state.hover<<'\n';throw std::runtime_error("selector original/value state mismatch");}++states;cells+=unsigned(state.rows.size()*2);}++index;};
            for(unsigned variant=0;variant<(kind==0?2u:kind==2?2u:1u);++variant){mp=variant?0:100000;eligible=variant==0;selector->Setup(0x20000u);
                if(!variant)for(const auto& c:assets.ControlTree(layouts[kind])){
                    if(!modern){
                        const auto manager=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
                        detail::NativeString name(module,std::string(prefixes[kind])+c.name);
                        const auto control=reinterpret_cast<unsigned>(detail::Export<void* (__thiscall*)(const void*,const void*)>(module,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,name.Data()));
                        const auto pos=NativeCeguiWindowPointerEvents(module).AbsolutePosition(control);
                        source_rectangles[kind][c.name]={pos.x,pos.y,*reinterpret_cast<const float*>(control+268u),*reinterpret_cast<const float*>(control+272u)};
                    }else{
                        const auto actual=view->Rectangle(c.name);const auto expected=source_rectangles[kind].at(c.name);
                        for(unsigned i=0;i<4;++i)if(std::abs(actual[i]-expected[i])>=.025f){std::cerr<<"selector geometry "<<kind<<" "<<c.name<<" metric "<<i<<" expected "<<expected[i]<<" actual "<<actual[i]<<'\n';throw std::runtime_error("selector source geometry mismatch");}
                        ++geometry_controls;
                    }
                }
                for(unsigned category=0;category<(kind==0?5u:kind==1?3u:1u);++category){compare();const auto first=snapshot();if(!first.rows.empty()&&first.rows.front()[0].disabled){(void)press(28u);check(!selected_count&&active.Size()!=0,"disabled selector Enter preserves activity without command");if(modern)++disabled_checks;}
                    (void)press(208u);compare();(void)press(200u);compare();if(kind!=2)(void)press(205u);}
                (void)press(1u);check(!active.Size()&&!selector->ActiveIterators(),"selector original Escape retires activity and cursors");if(modern)check(!view->Snapshot().document_open,"selector Escape releases document");
            }
            if(modern){mp=100000;eligible=true;selector->Setup(0x20000u);auto rows=layout.Presentation()->Snapshot(layout.List());
                if(!rows.rows.empty()&&!rows.rows[0].dimmed){const auto area=view->Rectangle("List");const int x=int(area[0]+rows.area[2]+20),y=int(area[1]+rows.area[0]+rows.heights[0]/2);
                    const auto click=[&](bool cancel){for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&message==WM_LBUTTONUP)(void)ui.UiPresentation()->ProcessMessage(window,WM_CANCELMODE,0,0);check(ui.ProcessMouseMessage(reinterpret_cast<HWND>(window),message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,MAKELPARAM(x,y)),"selector native list pointer");}layout.RethrowEventError();};
                    click(true);check(!selected_count&&view->Presented(),"selector cancelled click preserves selection service");click(false);check(selected_count==1&&selected_id==rows.rows[0].key,"selector pointer synchronously delivers actual DB record");++pointer_selections;
                }
                selector->Reset();selector->Setup(0x20000u);const auto area=view->Rectangle("Root");const auto point=MAKELPARAM(int(area[0]+5),int(area[1]+5));
                (void)ui.ProcessMouseMessage(reinterpret_cast<HWND>(window),WM_MOUSEMOVE,0,point);(void)ui.ProcessMouseMessage(reinterpret_cast<HWND>(window),WM_RBUTTONDOWN,MK_RBUTTON,point);(void)ui.ProcessMouseMessage(reinterpret_cast<HWND>(window),WM_RBUTTONUP,0,point);layout.RethrowEventError();
                check(!active.Size()&&!view->Presented(),"selector source right-click cancellation");++contexts;
            }
            selector->Close();check(!active.Size()&&!selector->ItemCount()&&!selector->ActiveIterators(),"selector owner releases values/cursors/activity");
            if(modern)check(!layout.Presentation()->OwnedItems()&&!view->Snapshot().document_open,"selector value rows/document released");
            active.ReleaseStorage();layout.Close();
        }
    }
    check(!stock_notifications.empty(),"fixture stock additions delivered original inventory notifications");inventory.Close();ui.UiPresentation()->SetVisible(menu_visible);
    check(states&&cells&&disabled_checks&&pointer_selections==3&&contexts==3&&geometry_controls==25,"all selector kinds must exercise cells, disabled gates, pointer confirmation and context cancellation");
    std::cout<<"Native Combat selector source boundary: 25 DLL controls absent; 25 source rectangles compared\n";
    std::cout<<"Native Combat selector views: states="<<states<<" cells="<<cells<<" disabled="<<disabled_checks<<" actual DLL comparison, three native pointer confirmations/cancels, source context/keyboard navigation and value/document cleanup pass (fixture services, not natural battle commands)\n";
}
}
