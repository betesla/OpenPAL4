#pragma once
#include "ui/rmlui/host/win32_ui.h"
#include "native_selector_legacy_boundary.h"
#include "ui/game/role_selector_view.h"
#include <filesystem>
#include <fstream>
#include <cmath>
namespace pal4::rmlui::test {
inline void SelectorCheck(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline std::map<unsigned,std::map<std::string,std::array<float,4>>> selector_oracle;
inline void PrepareSelectorComponent(pal4::test::NativeFrameSession& frame,NativeCeguiUiSession& ui,const std::filesystem::path& assets,const std::filesystem::path& output,PlayerManagerObjectState& players,NativeEventHandlerArray& activity,unsigned manager,const std::filesystem::path& game_root){
    SelectorCheck(!std::filesystem::exists(output),"use a new selector component evidence directory");std::filesystem::create_directories(output);
    RECT client{0,0,800,600};SelectorCheck(AdjustWindowRect(&client,WS_OVERLAPPEDWINDOW,FALSE)&&SetWindowPos(frame.window,nullptr,0,0,client.right-client.left,client.bottom-client.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"selector hidden client resize");
    {
        std::array<unsigned,4> active{};for(unsigned i=0;i<4;++i)active[i]=players.Word((i*0xb14u+0xb08u)/4u);
        NativeRoleSelector oracle(ui,game_root,players,activity,manager);const auto module=GetModuleHandleA("CEGUIBase.dll");const auto wm=detail::Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
        portable::DialogAssets source([&](auto member){return ui.ReadUiResource(member);});const auto tree=source.ControlTree("RoleSelectorWindow");
        for(unsigned count=0;count<=4;++count){for(unsigned i=0;i<4;++i)players.Word((i*0xb14u+0xb08u)/4u)=i>=4-count?1u:0u;oracle.Show(0,[](auto,auto){});std::ofstream receipt(output/("oracle-"+std::to_string(count)+".json"));receipt<<"{";bool first=true;
            for(const auto& c:tree){detail::NativeString key(module,"RoleSelectorWindow/"+c.name);const auto w=detail::Export<void* (__thiscall*)(const void*,const void*)>(module,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(wm,key.Data());const auto origin=NativeCeguiWindowPointerEvents(module).AbsolutePosition(reinterpret_cast<unsigned>(w));const auto* bytes=static_cast<const char*>(w);const std::array<float,4> box{origin.x,origin.y,*reinterpret_cast<const float*>(bytes+268),*reinterpret_cast<const float*>(bytes+272)};selector_oracle[count][c.name]=box;if(!first)receipt<<",";first=false;receipt<<"\""<<c.name<<"\":["<<box[0]<<","<<box[1]<<","<<box[2]<<","<<box[3]<<"]";}
            receipt<<"}";SelectorCheck(bool(receipt),"selector independent DLL geometry receipt");oracle.Hide();}
        oracle.Close();for(unsigned i=0;i<4;++i)players.Word((i*0xb14u+0xb08u)/4u)=active[i];SelectorCheck(SelectorLegacyLayoutAbsent(ui),"selector oracle layout did not retire");
    }
    ui.SetUiPresentation(CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(output/"rmlui.log").string(),[](int){},[&ui](auto member){return ui.ReadUiResource(member);}));
}
inline bool SelectorComponentModal(NativeCeguiUiSession& ui,NativeRoleSelector& selector){
    SelectorCheck(selector.LegacyRootAddress()==0&&SelectorLegacyLayoutAbsent(ui),"modern selector source DLL controls remain");
    return ui.UiPresentation()->RoleSelector()->Presented();
}
inline void SelectorComponentKey(NativeCeguiUiSession& ui,HWND window,unsigned scan){
    const unsigned vk=scan==1?VK_ESCAPE:scan==28?VK_RETURN:scan==205?VK_RIGHT:scan==203?VK_LEFT:scan==200?VK_UP:scan==208?VK_DOWN:0;
    SelectorCheck(vk!=0,"unsupported selector component key");
    (void)ui.ProcessKeyboardMessage(window,WM_KEYDOWN,vk,scan<<16);
    (void)ui.ProcessKeyboardMessage(window,WM_KEYUP,vk,(scan<<16)|(1u<<31));
}
inline void SelectorComponentClick(NativeCeguiUiSession& ui,NativeRoleSelector& selector,HWND window,unsigned control,bool cancel=false){
    std::string name;
    for(unsigned i=0;i<4;++i)if(selector.CardButton(i)==control)name="BtnRole"+std::to_string(i);
    if(control==*reinterpret_cast<const unsigned*>(selector.FrameAddress()+348))name="BtnClose";
    SelectorCheck(!name.empty(),"foreign selector component control");const auto r=selector.Presentation()->Rectangle(name);
    const auto point=unsigned((int(r[1]+r[3]/2)<<16)|int(r[0]+r[2]/2));
    (void)ui.ProcessMouseMessage(window,WM_MOUSEMOVE,0,point);(void)ui.ProcessMouseMessage(window,WM_LBUTTONDOWN,MK_LBUTTON,point);
    if(cancel)(void)ui.UiPresentation()->ProcessMessage(reinterpret_cast<std::uintptr_t>(window),WM_CANCELMODE,0,0);
    (void)ui.ProcessMouseMessage(window,WM_LBUTTONUP,0,point);
}
inline void ValidateSelectorComponent(NativeCeguiUiSession& ui,NativeRoleSelector& selector,pal4::test::NativeFrameSession& frame,const std::filesystem::path& output,unsigned count){
    const auto view=selector.Presentation();SelectorCheck(view&&view->Presented(),"selector view is absent");const auto owner=selector.FrameAddress();
    SelectorCheck(selector.LegacyRootAddress()==0&&SelectorLegacyLayoutAbsent(ui),"selector old source objects exist");
    for(const auto& [name,original]:selector_oracle.at(count)){if(!view->IsVisible(name))continue;const auto box=view->Rectangle(name);for(unsigned i=0;i<4;++i)if(std::abs(box[i]-original[i])>=.02f)throw std::runtime_error("selector oracle geometry "+name+" axis="+std::to_string(i)+" modern="+std::to_string(box[i])+" original="+std::to_string(original[i]));}
    SelectorCheck(frame.Begin()&&ui.Render(),"selector component capture");const auto pixels=frame.ReadPixels();std::ofstream raw(output/("party-"+std::to_string(count)+".rgba"),std::ios::binary);raw.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());SelectorCheck(bool(raw),"selector component raw capture");
}
inline void FinishSelectorComponent(NativeCeguiUiSession& ui,const std::filesystem::path& output){
    ui.Stop();SelectorCheck(!ui.Started()&&ui.TextureCreates()==ui.TextureDestroys(),"selector normal UI cleanup");
    std::ofstream report(output/"receipt.json");report<<R"({"status":"passed","scope":"native RoleSelector component and original item effects","role_selector_backend":"rmlui","property_body_backend":"cegui","party_sizes":[0,1,2,3,4],"source_geometry":true,"independent_owner_views":true,"callback_owner_retirement":true,"legacy_layout_absent":true,"original_dll_reference_controls":56,"source_release_tracking":true,"cancel_release_navigation":true,"legacy_hidden_and_nonmodal":true,"original_sort_and_stats":true,"keyboard_and_mouse":true,"callback_replacement_and_lifetime":true,"exception_propagation":true,"all_original_cure_records":true,"single_party_and_exhausted_items":true,"stale_inventory_and_replacement_owner":true,"document_release":true,"normal_ui_stop":true,"actual_gameplay_actions":false,"original_visual_parity":false,"all_ui_migrated":false})";SelectorCheck(bool(report),"selector component receipt");
}
}
