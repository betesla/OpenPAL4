#pragma once
#include "native_smoke_observation.h"
#include "native_smoke_pointer.h"
#include "core/scene/native_scene_hud_input.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>

namespace pal4::rmlui::test {
class NativeMinimapPointerSmoke final {
    unsigned stage_{},due_{},initial_{},trace_{},signposts_{};
    bool enabled_{},image_{},saw_hidden_{},saw_reopen_{};std::weak_ptr<portable::ControlPageView> owner_;
    static void CheckMapRegion(const NativeSmokeObservation& o, portable::ControlPageView& page) {
        if(!o.minimap_draw_region)return;
        RECT client{};
        if(!GetClientRect(o.window,&client))throw std::runtime_error("minimap region client");
        const UiViewport viewport(client.right,client.bottom);
        const auto frame = page.Rectangle("ImgMinimap");
        const auto top_left = viewport.ToPixels(frame[0],frame[1]);
        const auto bottom_right = viewport.ToPixels(frame[0]+frame[2],frame[1]+frame[3]);
        const auto& region = *o.minimap_draw_region;
        if(region[2]==0 || region[3]==0 ||
           float(region[0])+1<top_left[0] || float(region[1])+1<top_left[1] ||
           float(region[0]+region[2])>bottom_right[0]+1 ||
           float(region[1]+region[3])>bottom_right[1]+1 ||
           std::abs(float(region[2])-173*viewport.Scale())>1.f ||
           std::abs(float(region[3])-173*viewport.Scale())>1.f)
            throw std::runtime_error("minimap raster region no longer fits its RmlUi frame");
    }
    void Finish(const NativeSmokeObservation& o,const std::filesystem::path& output,bool marker){
        std::ofstream report(output/"minimap-pointer.json");
        report<<"{\"status\":\"passed\",\"ordinary_window_input\":true,\"original_toggle\":true,\"renderer_visibility\":true,\"pointer_cancel\":true,\"original_gesture_order\":true,\"legacy_hidden_detached\":true,\"original_geometry\":true,\"restored\":true,\"marker_validated\":"<<(marker?"true":"false")<<",\"marker_source_unavailable\":"<<(marker?"false":"true")<<",\"actual_signpost_actors\":"<<o.hud_signposts<<",\"skill_validated\":false,\"hover_validated\":false,\"full_minimap_migration\":false";
        if(o.minimap_draw_region){
            const auto& r=*o.minimap_draw_region;
            report<<",\"draw_region\":["<<r[0]<<','<<r[1]<<','<<r[2]<<','<<r[3]<<']';
        }
        report<<'}';
        if(!report)throw std::runtime_error("minimap pointer receipt");stage_=8;
    }
public:
    void AfterArchive(const NativeSmokeObservation& o,const std::filesystem::path& output){
        const auto page=o.presentation->Minimap();
        if(stage_!=8||!page||owner_.lock()!=page||!page->Presented()||!page->Snapshot().document_open||
            !saw_hidden_||!saw_reopen_||!o.minimap_legacy_hidden||o.game_state!=1||
            page->IsVisible("ImgMinimap",true)!=o.minimap_enabled)
            throw std::runtime_error("minimap actual load/modal lifecycle did not restore selected owner");
        CheckMapRegion(o,*page);
        std::ofstream report(output/"minimap-after-load.json");
        report<<"{\"status\":\"passed\",\"same_owner\":true,\"modal_document_release\":true,\"modal_reopen\":true,\"actual_load_restore\":true,\"legacy_hidden_detached\":true,\"renderer_visibility\":true}";
        if(!report)throw std::runtime_error("minimap after-load receipt");
    }
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
        const std::function<void(const std::filesystem::path&)>& capture){
        const auto page=o.presentation->Minimap(),hud=o.presentation->SceneHud();
        if(!page||!hud||page->Presented()!=hud->Presented()||!o.minimap_legacy_hidden)
            throw std::runtime_error("minimap selected owner/legacy retirement/lifecycle mismatch");
        if(stage_==8){
            if(owner_.lock()!=page)throw std::runtime_error("minimap owner changed across actual modal/load");
            if(!page->Presented()){if(page->Snapshot().document_open)throw std::runtime_error("hidden minimap retained document");saw_hidden_=true;}
            else if(saw_hidden_)saw_reopen_=true;
            return true;
        }
        if(frame<due_)return false;
        const auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto pointer=[&](unsigned message,bool cancel=false,std::string_view control="BtnMinimap"){
            const auto point=SmokeControlPoint(o.window,*page,control);
            require(PostMessageW(o.window,WM_MOUSEMOVE,0,point)!=FALSE,"minimap ordinary move");
            if(cancel)require(PostMessageW(o.window,WM_CANCELMODE,0,0)!=FALSE,"minimap ordinary cancel");
            require(PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"minimap ordinary pointer");due_=frame+2;};
        if(stage_==0){if(!o.hud_ready||!o.scene||o.game_state!=1||!page->Presented())return false;
            owner_=page;initial_=o.minimap_flag;enabled_=o.minimap_enabled;image_=page->IsVisible("ImgMinimap",true);trace_=o.hud_pointer_trace.size();
            const auto r=page->Rectangle("Root"),map=page->Rectangle("ImgMinimap");
            RECT client{};require(GetClientRect(o.window,&client)!=FALSE,"minimap anchor client");
            const auto bottom_left=UiViewport(client.right,client.bottom).ToSource(0,float(client.bottom));
            require(std::abs(r[0]-bottom_left[0])<.025f&&std::abs(r[1]-(bottom_left[1]-203))<.025f&&std::abs(r[2]-265)<.025f&&std::abs(r[3]-203)<.025f,"minimap viewport bottom-left anchor/source dimensions");
            require(std::abs(map[0]-r[0])<.025f&&std::abs(map[1]-r[1])<.025f&&std::abs(map[2]-176)<.025f&&std::abs(map[3]-176)<.025f,"minimap original map frame alignment");
            CheckMapRegion(o,*page);
            require(image_==enabled_,"minimap initial game renderer and UI visibility diverged");capture(output/"minimap-scene.rgba");pointer(WM_LBUTTONDOWN);stage_=1;}
        else if(stage_==1){require(o.hud_pressed&&o.minimap_flag==initial_,"minimap down changed original state");pointer(WM_LBUTTONUP,true);stage_=2;}
        else if(stage_==2){require(!o.hud_pressed&&o.minimap_flag==initial_&&o.minimap_enabled==enabled_&&page->IsVisible("ImgMinimap",true)==image_,"minimap cancelled pointer changed game/UI state");pointer(WM_LBUTTONDOWN);stage_=3;}
        else if(stage_==3){require(o.hud_pressed,"minimap press flag missing");pointer(WM_LBUTTONUP);stage_=4;}
        else if(stage_==4){require(!o.hud_pressed&&o.minimap_flag!=initial_&&o.minimap_enabled!=enabled_&&page->IsVisible("ImgMinimap",true)!=image_,"minimap original toggle not applied to renderer and new frame");capture(output/"minimap-toggled.rgba");pointer(WM_LBUTTONDOWN);pointer(WM_LBUTTONUP);stage_=5;}
        else if(stage_==5){require(!o.hud_pressed&&o.minimap_flag==initial_&&o.minimap_enabled==enabled_&&page->IsVisible("ImgMinimap",true)==image_,"minimap toggle did not restore original state");
            using A=NativeSceneHudPointerAction;const std::vector<unsigned> expected{unsigned(A::press),unsigned(A::cancel),unsigned(A::press),unsigned(A::minimap),unsigned(A::release),unsigned(A::press),unsigned(A::minimap),unsigned(A::release)};
            require(std::vector<unsigned>(o.hud_pointer_trace.begin()+trace_,o.hud_pointer_trace.end())==expected,"minimap original synchronous mouse order mismatch");
            capture(output/"minimap-restored.rgba");
            if(!page->IsVisible("BtnMarker",true)||!page->IsEnabled("BtnMarker")){capture(output/"minimap-marker.rgba");Finish(o,output,false);return true;}signposts_=o.hud_signposts;trace_=o.hud_pointer_trace.size();pointer(WM_LBUTTONDOWN,false,"BtnMarker");stage_=6;}
        else if(stage_==6){require(o.hud_pressed,"minimap marker press missing");pointer(WM_LBUTTONUP,false,"BtnMarker");stage_=7;}
        else if(stage_==7){require(!o.hud_pressed&&o.hud_signposts>signposts_,"minimap marker did not create actual signpost actor");
            using A=NativeSceneHudPointerAction;const std::vector<unsigned> expected{unsigned(A::press),unsigned(A::marker),unsigned(A::release)};
            require(std::vector<unsigned>(o.hud_pointer_trace.begin()+trace_,o.hud_pointer_trace.end())==expected,"minimap marker original mouse order mismatch");
            capture(output/"minimap-marker.rgba");Finish(o,output,true);return true;}
        return false;
    }
};
} // namespace pal4::rmlui::test
