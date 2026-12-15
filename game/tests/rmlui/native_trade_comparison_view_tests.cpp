#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/inventory/native_trade_window_layout.h"
#include "core/inventory/native_trade_window_comparison.h"
#include "core/inventory/native_trade_window_details.h"
#include "core/inventory/native_trade_window_preview.h"
#include "ui/game/native_control_list_binding.h"
#include "core/inventory/native_inventory_session.h"
#include "core/resources/native_game_database.h"
#include "core/inventory/native_prescription_record_catalog.h"
#include "core/characters/native_role_record_image.h"
#include "core/characters/native_player_slot_copy_runtime.h"
#include "core/characters/player_manager_slot_data_copier.h"
#include "core/characters/native_player_script_property_runtime.h"
#include "core/combat/native_skill_record_catalog.h"
#include "core/characters/native_player_script_refresh_runtime.h"
#include "core/characters/native_player_skill_callbacks.h"
#include "core/characters/native_player_skill_runtime.h"
#include "core/combat/native_skill_system_owner.h"
#include "core/characters/native_player_combat_events.h"
#include "core/characters/native_player_snapshot.h"
#include "core/base/random_number_generator.h"
#include "core/characters/player_manager_slot.h"
#include "core/characters/player_manager_object.h"
#include "core/resources/native_pk_file_manager_runtime.h"
#include "core/session/native_pal_game_iv_texture_storage.h"
#include "ui/game/native_ui_collection_objects.h"
#include "ui/game/native_ui_component_resource.h"
#include "core/effects/native_normal_map_lights.h"
#include "ports/windows_rw/ui/native_cegui_widget_images.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/game/tutorial_assets.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../support/native_exception_trace.h"
#include "core/compat/rw_plugin_8451_native.h"
#include "core/compat/rw_plugin_8449_native.h"
#include "core/compat/rw_plugin_8450_native.h"
#include "core/compat/rw_plugin_8452_native.h"
#include <RmlUi/Core.h>
#include <rtfsyst.h>
#include <rpusrdat.h>
#include <rphanim.h>
#include <rpskin.h>
#include <rpmatfx.h>
#include <rpnormmap.h>
#include <rpuvanim.h>
#include <rtanim.h>
#include <fstream>
#include <iostream>
#include <bit>
#include <cmath>
#include <cstring>
#include <iomanip>

namespace {
void Check(bool value,const std::string& why){if(!value)throw std::runtime_error(why);}
unsigned Address(const void* p){return reinterpret_cast<unsigned>(p);}
unsigned Word(unsigned p){return *reinterpret_cast<const unsigned*>(p);}
struct Control {bool visible{};std::string text,image;std::array<float,4> colour{1,1,1,1};};
struct State {unsigned profile{},id{};std::array<Control,32> controls;};
void Run(const std::filesystem::path& root,const std::filesystem::path& assets,const std::filesystem::path& out){
    using pal4::detail::Export;
    Check(!std::filesystem::exists(out),"new comparison evidence required");std::filesystem::create_directories(out);
    pal4::test::NativeExceptionTrace trace;pal4::test::NativeFrameSession frame;
    Check(frame.Start(800,600,[]{(void)RpUserDataPluginAttach();return RpHAnimPluginAttach()&&RtAnimInitialize()&&RpSkinPluginAttach()&&RpNormMapPluginAttach()&&RpMatFXPluginAttach()&&RpUVAnimPluginAttach()&&pal4::NativeRwPlugin8451Lifecycle::Attach()&&pal4::NativeRwPlugin8449Lifecycle::Attach()&&pal4::NativeRwPlugin8450Lifecycle::Attach()&&pal4::NativeRwPlugin8452Lifecycle::Attach();},4u*1024u*1024u)&&!IsWindowVisible(frame.window),"hidden comparison host");
    struct Fs {bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}}fs;Check(fs.ready,"comparison filesystem");
    pal4::NativeCeguiUiSession ui;
    Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout()&&ui.LoadOriginalMinimapLayout(root)&&ui.SetMinimapLayoutVisible(false),"comparison original UI/font resources");
    {
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    (void)Export<bool (__thiscall*)(void*,float,float)>(module,"?injectMousePosition@System@CEGUI@@QAE_NMM@Z")(reinterpret_cast<void*>(ui.SystemAddress()),0,0);
    pal4::NativeGameDatabase db;Check(db.Load(root),"comparison database");pal4::NativePrescriptionRecordCatalog recipes(db);pal4::NativeRoleRecordCatalog roles(db);pal4::NativeSkillRecordCatalog skill_records(db);
    pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
    const auto string=[&](const void* value){return std::string(Export<const char* (__thiscall*)(const void*)>(module,"?c_str@String@CEGUI@@QBEPBDXZ")(value));};
    std::vector<State> original;unsigned compared{},controls{},differences{},dimmed{},captures{},oracles{},model_pixels{},weapon_id{};
    for(bool modern:{false,true}){
        pal4::NativeInventorySession inventory;inventory.BindDatabase(db);Check(inventory.Start()!=0,"comparison inventory");inventory.BindItemObserver([](auto){});inventory.BindEquipmentObserver([](auto){});
        pal4::NativeBaseObjectMemory memory;pal4::PlayerManagerObjectState players{};pal4::NativePlayerScriptRefreshRuntime refresh(memory,inventory);pal4::NativePlayerSkillCallbacks callbacks(skill_records,refresh);pal4::RandomNumberGenerator random;random.Seed(123);pal4::NativePlayerCombatEvents events;
        pal4::NativeSkillSystemOwner skill_system(random,events);Check(skill_system.Construct(out.string())!=0,"comparison skill system");pal4::NativePlayerSkillRuntime skills(memory,skill_records,callbacks,skill_system);refresh.BindSkills(&skills);
        std::shared_ptr<pal4::portable::ControlPageView> view;std::shared_ptr<pal4::NativeControlListBinding> binding;
        if(modern){view=pal4::rmlui::CreateControlPageView(host.Context(),host.AssetRoot(),[&](auto member){return ui.ReadUiResource(member);},"TradeWindow");binding=std::make_shared<pal4::NativeControlListBinding>("TradeWindow/",view,[&](auto member){return ui.ReadUiResource(member);});}
        std::array<unsigned,0x224/4> manager{};
        pal4::NativeTradeWindowLayout layout(ui,root,Address(manager.data()),[](auto,auto){return true;},[]{},binding);
        pal4::NativeTradeWindowComparison comparison(layout,inventory,players,memory,refresh,skills);layout.BindParent(true);if(modern)view->PointerMove(0,0);
        const auto snapshot=[&](unsigned profile,unsigned id){State s;s.profile=profile;s.id=id;if(modern)view->Update(0);
            const auto values=modern?view->Snapshot():pal4::portable::ControlPageSnapshot{};
            for(unsigned n=0;n<32;++n){const auto w=layout.Word(0x54+n*4);auto& c=s.controls[n];
                if(modern){const auto i=values.controls.find(binding->controls.Name(w));if(i!=values.controls.end()){c.visible=i->second.visible.value_or(true);c.text=i->second.text.value_or("");c.image=i->second.image.value_or("");c.colour=i->second.image_colour.value_or(c.colour);}c.visible=view->IsVisible(binding->controls.Name(w),true);}
                else{const auto p=reinterpret_cast<void*>(w);c.visible=Export<bool (__thiscall*)(const void*,bool)>(module,"?isVisible@Window@CEGUI@@QBE_N_N@Z")(p,false);c.text=string(Export<const void* (__thiscall*)(const void*)>(module,"?getText@Window@CEGUI@@QBEABVString@2@XZ")(p));
                    if(n%8==0){const auto image=Export<const void* (__thiscall*)(const void*)>(module,"?getImage@StaticImage@CEGUI@@QBEPBVImage@2@XZ")(p);if(image){const auto name=string(Export<const void* (__thiscall*)(const void*)>(module,"?getName@Image@CEGUI@@QBEABVString@2@XZ")(image));pal4::portable::DialogAssets images([&](auto member){return ui.ReadUiResource(member);});c.image=pal4::rmlui::OriginalImageUri(pal4::portable::ResolveTutorialImage(images,"gy0",name));}
                        alignas(4)std::array<std::byte,96> colour{};Export<void* (__thiscall*)(const void*,void*)>(module,"?getImageColours@StaticImage@CEGUI@@QBE?AVColourRect@2@XZ")(p,colour.data());const char* getters[]{"?getRed@colour@CEGUI@@QBEMXZ","?getGreen@colour@CEGUI@@QBEMXZ","?getBlue@colour@CEGUI@@QBEMXZ","?getAlpha@colour@CEGUI@@QBEMXZ"};for(unsigned k=0;k<4;++k)c.colour[k]=Export<float (__thiscall*)(const void*)>(module,getters[k])(colour.data());}}
            }return s;};
        const auto compare=[&](unsigned profile,unsigned id){auto s=snapshot(profile,id);if(!modern){original.push_back(std::move(s));return;}const auto& e=original.at(compared++);Check(s.profile==e.profile&&s.id==e.id,"comparison case order");
            for(unsigned n=0;n<32;++n){const auto& a=s.controls[n];const auto& b=e.controls[n];const auto context=std::to_string(profile)+":"+std::to_string(id)+":"+std::to_string(n);Check(a.visible==b.visible&&a.text==b.text&&a.image==b.image,"comparison visible/text/image "+context);for(unsigned k=0;k<4;++k)Check(std::abs(a.colour[k]-b.colour[k])<.00001f,"comparison tint "+context);++controls;if(a.text.find("</colour>")!=std::string::npos){++differences;auto* content=host.Context().GetDocument(0)->QuerySelector("[data-name='"+binding->controls.Name(layout.Word(0x54+n*4))+"']");Check(content&&content->GetInnerRML().find("&lt;font")==std::string::npos&&content->GetInnerRML().find("pal4-systembold")!=std::string::npos,"comparison rich text DOM uses actual bold spans");}if(n%8==0&&a.colour[0]<.9f)++dimmed;}};
        const auto capture=[&](std::string name){Check(frame.Begin(),"comparison frame");host.Draw([&]{view->Draw(0);});const auto pixels=frame.ReadPixels();Check(pixels.size()==800*600*4,"comparison framebuffer");std::ofstream f(out/(name+".rgba"),std::ios::binary);f.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());++captures;};
        for(unsigned profile=0;profile<4;++profile){
            pal4::NativePlayerSlotCopyRuntime copier;players.Fill(0);
            for(unsigned n=0;n<4;++n){const auto player=Address(&players.slots[n]);(void)pal4::PlayerManagerSlotDataCopier::Copy(player,roles.Address(profile==3&&n==0?1:n),copier);memory.WriteDword(player+0xb08,profile!=2||n==1||n==3);(void)pal4::NativePlayerScriptPropertyRuntime::Set(player+0x654,0x44,4,profile==1?1:99);memory.WriteDword(player+0x654,pal4::PlayerManagerSlot::kScriptVtable);}
            for(auto& entry:players.slots)(void)refresh.Refresh(Address(&entry)+0x654);
            const auto baseline=players;const auto allocation_baseline=memory.AllocationAddresses();bool captured{};
            for(const auto& row:db.Tables().at("Equip").rows){const auto id=std::get<unsigned>(row[0]),item=inventory.EquipmentDefinitionAddress(id);if(!weapon_id&&Word(item+0x94)<=2&&Word(item+0xdc)&&*reinterpret_cast<const char*>(Word(item+0xdc)))weapon_id=id;
                for(unsigned n=0;n<4;++n)comparison.Update(layout.FrameAddress()+0x54+n*32,n,item);compare(profile,id);
                Check(memory.AllocationAddresses()==allocation_baseline,"comparison temporary owner cleanup");
                // The baseline already completed the ordinary live refresh.
                // Comparison must preserve every player field, including the
                // equipped slots beyond the derived-stat prefix.
                Check(!std::memcmp(&players,&baseline,sizeof(players)),"comparison preserves complete refreshed players");
                if(modern&&!captured&&Word(item+0x168)>0){capture("comparison-profile-"+std::to_string(profile));captured=true;}
            }
            for(unsigned n=0;n<4;++n)comparison.Update(layout.FrameAddress()+0x54+n*32,n,0);compare(profile,0);
            comparison.Hide(layout.FrameAddress()+0x54);compare(profile,0xffffffff);
        }
        // Independent disposable-player refresh checks the actual snapshot used
        // by comparison without using a second formula in the view or test.
        pal4::NativePlayerSnapshot snapshots(memory,inventory,skills);const auto player=Address(&players.slots[0]);
        for(const auto& row:db.Tables().at("Equip").rows){const auto id=std::get<unsigned>(row[0]),item=inventory.EquipmentDefinitionAddress(id);pal4::InventoryItemSlotsState slots{};const auto slot=pal4::InventoryItemSlots::Classify(slots,item,inventory);if(slot>=6)continue;const auto instance=inventory.ProcessEquipment(inventory.Address()+0x7c,id);auto disposable=players.slots[0];memory.WriteDword(Address(&disposable)+0x920+slot*4,Word(instance+0x190));(void)refresh.Refresh(Address(&disposable)+0x654);const std::array selected{item};const auto result=snapshots.Build(player,selected);Check(!std::memcmp(result.data(),reinterpret_cast<const void*>(Address(&disposable)+0x7a8),57*4),"comparison independent equipment refresh");if(modern)++oracles;}
        if(modern){
            for(unsigned n=0;n<4;++n)comparison.Update(layout.FrameAddress()+0x54+n*32,n,inventory.EquipmentDefinitionAddress(weapon_id));
            capture("comparison-before-reopen");view->SetPresented(false);Check(!view->Snapshot().document_open,"comparison document close");view->SetPresented(true);capture("comparison-reopened");
            bool invalid{};try{view->SetImageColour(binding->controls.Name(layout.Word(0x54)),{NAN,1,1,1});}catch(const std::invalid_argument&){invalid=true;}Check(invalid,"comparison rejects invalid image colour");
            // Reuse original package/component/texture services. The fitted
            // camera below is diagnostic, not an original-game camera oracle.
            struct Directory {std::filesystem::path old=std::filesystem::current_path();~Directory(){std::filesystem::current_path(old);}}directory;std::filesystem::current_path(root);
            pal4::NativePkFileManagerRuntime packages;std::array<unsigned,20> filesystem{};filesystem[10]=0x1010;packages.ProcessPackFiles(packages.InitializePackFileManager(),Address(filesystem.data()));
            pal4::NativePalGameIVTextureStorage game([](unsigned dictionary){RwTexDictionaryDestroy(reinterpret_cast<RwTexDictionary*>(dictionary));});(void)game.Construct();
            RwBBox bounds{{10000,10000,10000},{-10000,-10000,-10000}};std::unique_ptr<RpWorld,decltype(&RpWorldDestroy)> world(RpWorldCreate(&bounds),&RpWorldDestroy);Check(bool(world)&&RpWorldAddCamera(world.get(),frame.camera),"model diagnostic world/camera");
            struct CameraWorld {RpWorld* world;RwCamera* camera;~CameraWorld(){RpWorldRemoveCamera(world,camera);}}camera_world{world.get(),frame.camera};
            std::unique_ptr<RpLight,decltype(&RpLightDestroy)> ambient(RpLightCreate(rpLIGHTAMBIENT),&RpLightDestroy);const RwRGBAReal white{1,1,1,1};Check(bool(ambient)&&RpLightSetColor(ambient.get(),&white)&&RpWorldAddLight(world.get(),ambient.get()),"model world ambient light");
            struct LightWorld {RpWorld* world;RpLight* light;~LightWorld(){RpWorldRemoveLight(world,light);}}light_world{world.get(),ambient.get()};
            pal4::CollectionState collection{};pal4::NativeUiCollectionObjects objects(collection,world.get(),root,packages,game);pal4::NativeTradeWindowPreview preview(layout,objects,packages,Address(manager.data()));pal4::NativeNormalMapLights lighting;
            const auto render_model=[&](const std::string& name){auto* object=objects.Find(layout.Word(0x11c));Check(object&&object->Clump(),"real Trade model clump");
                objects.Advance(object->Address(),0);const auto& sphere=*reinterpret_cast<const RwSphere*>(object->State().Data()+56);const float radius=std::max(1.f,sphere.radius);const RwV3d eye{sphere.center.x-radius*1.725f,sphere.center.y-radius*1.2f,sphere.center.z-radius*3.f};RwFrameSetIdentity(frame.frame);RwFrameTranslate(frame.frame,&eye,rwCOMBINEREPLACE);RwFrameUpdateObjects(frame.frame);RwCameraSetNearClipPlane(frame.camera,radius*.01f);RwCameraSetFarClipPlane(frame.camera,radius*10);
                Check(frame.Begin(),"model blank GPU begin");const auto blank=frame.ReadPixels();Check(frame.Begin(),"model GPU begin");objects.Render(Address(frame.camera));const auto pixels=frame.ReadPixels();unsigned lit{};for(std::size_t i=0;i<pixels.size();i+=4)if(pixels[i]!=blank[i]||pixels[i+1]!=blank[i+1]||pixels[i+2]!=blank[i+2])++lit;if(!lit){std::ofstream diagnostic(out/(name+"-render-state.txt"));diagnostic<<"sphere "<<sphere.center.x<<' '<<sphere.center.y<<' '<<sphere.center.z<<' '<<sphere.radius<<" enabled "<<object->State().Read(36)<<" frustum "<<RwCameraFrustumTestSphere(frame.camera,&sphere)<<'\n';RpClumpForAllAtomics(object->Clump(),[](RpAtomic* atomic,void* data)->RpAtomic*{auto& d=*static_cast<std::ofstream*>(data);const auto* bounds=RpAtomicGetWorldBoundingSphere(atomic);const auto* pos=RwMatrixGetPos(RwFrameGetLTM(RpAtomicGetFrame(atomic)));d<<"atomic "<<RpAtomicGetFlags(atomic)<<" geometry "<<RpGeometryGetFlags(RpAtomicGetGeometry(atomic))<<" position "<<pos->x<<' '<<pos->y<<' '<<pos->z<<" bounds "<<bounds->center.x<<' '<<bounds->center.y<<' '<<bounds->center.z<<' '<<bounds->radius<<'\n';return atomic;},&diagnostic);}Check(lit>0,"real Trade model produces GPU pixels");model_pixels+=lit;
                std::ofstream raw(out/(name+"-model.rgba"),std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());++captures;
                Check(frame.Begin(),"model plus RmlUi GPU begin");objects.Render(Address(frame.camera));host.Draw([&]{view->Draw(0);});const auto overlay=frame.ReadPixels();std::ofstream combined(out/(name+"-overlay.rgba"),std::ios::binary);combined.write(reinterpret_cast<const char*>(overlay.data()),overlay.size());++captures;
            };
            preview.Update("zza","ZZA1","PALObject\\");const auto book=layout.Word(0x11c);Check(book&&objects.Size()==1,"actual book resource");preview.Update("ZZA","ZZA2","palobject\\");Check(layout.Word(0x11c)==book&&objects.Size()==1,"case-insensitive same model reuses component");render_model("book");
            pal4::NativeTradeDetailServices detail_services;unsigned totals{};detail_services.model=[&](auto model,auto texture,auto path){preview.Update(model,texture,path);};detail_services.player_slot=[&](auto slot,auto player,auto item){comparison.Update(slot,player,item);};detail_services.hide_slot=[&](auto slot){comparison.Hide(slot);};detail_services.total=[&]{++totals;};
            pal4::NativeTradeWindowDetails details(layout,inventory,players,db,recipes,std::move(detail_services));layout.Word(0xe8)=0;layout.Word(0xf8)=1;details.Equipment(inventory.EquipmentDefinitionAddress(weapon_id));Check(layout.Word(0x11c)&&layout.Word(0x11c)!=book&&objects.Size()==1,"actual equipment details replace book");render_model("weapon");
            details.Clear();Check(!layout.Word(0x11c)&&!objects.Size(),"empty equipment details release model");details.Close();preview.Close();objects.Clear();Check(!objects.OutstandingQueueAllocations(),"model render queue released");

        }
        comparison.Close();layout.Close();refresh.BindSkills(nullptr);
    }
    Check(compared==original.size()&&compared>700&&differences&&dimmed&&captures==10&&oracles>100&&model_pixels,"comparison coverage");
    std::ofstream receipt(out/"receipt.json");receipt<<"{\"status\":\"passed\",\"compared_states\":"<<compared<<",\"compared_controls\":"<<controls<<",\"difference_labels\":"<<differences<<",\"dimmed_icons\":"<<dimmed<<",\"independent_refresh_oracles\":"<<oracles<<",\"framebuffer_captures\":"<<captures<<",\"model_pixels\":"<<model_pixels<<",\"source_comparison_values\":true,\"source_icon_tints\":true,\"close_reopen\":true,\"actual_model_rendering\":true,\"original_camera_equivalence\":false,\"production_trade_view\":false,\"actual_transactions\":false}";
    }
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"comparison UI textures released");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==4,"comparison-view GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("Trade comparison component");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
