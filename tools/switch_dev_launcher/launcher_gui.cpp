#include "launcher_gui.h"
#include <cstring>
#include <utility>

namespace pal4::dev {
namespace {
constexpr uint32_t background=0x101521, panel=0x1e293b, accent=0x66e4cb;
constexpr uint32_t primary=0xf0f5fb, muted=0xadbace;

uint32_t Tick(){return static_cast<uint32_t>(armTicksToNs(armGetSystemTick())/1'000'000);}

lv_obj_t* Label(lv_obj_t* parent,int x,int y,int width,const char* text,const lv_font_t* font,uint32_t color){
    auto* label=lv_label_create(parent);
    lv_obj_set_pos(label,x,y);
    lv_obj_set_width(label,width);
    lv_obj_set_style_text_font(label,font,0);
    lv_obj_set_style_text_color(label,lv_color_hex(color),0);
    lv_label_set_text(label,text);
    return label;
}

void Card(lv_obj_t* screen,int x,int y,int width,int height,const char* title,
          const char* description,bool selected){
    auto* box=lv_obj_create(screen);
    lv_obj_remove_style_all(box);
    lv_obj_remove_flag(box,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(box,x,y);
    lv_obj_set_size(box,width,height);
    lv_obj_set_style_radius(box,18,0);
    lv_obj_set_style_bg_color(box,lv_color_hex(selected?0x213b45:panel),0);
    lv_obj_set_style_bg_opa(box,LV_OPA_COVER,0);
    lv_obj_set_style_border_width(box,selected?3:1,0);
    lv_obj_set_style_border_color(box,lv_color_hex(selected?accent:0x33435b),0);
    Label(box,22,14,width-44,title,&lv_font_montserrat_24,selected?accent:primary);
    if(*description)Label(box,22,48,width-44,description,&lv_font_montserrat_16,muted);
}

}

LauncherGui::LauncherGui(){
    if(R_FAILED(framebufferCreate(&framebuffer_,nwindowGetDefault(),width,height,PIXEL_FORMAT_RGB_565,2)))return;
    if(R_FAILED(framebufferMakeLinear(&framebuffer_))){framebufferClose(&framebuffer_);return;}
    pixels_.resize(width*height);
    lv_init();
    initialized_=true;
    lv_tick_set_cb(Tick);
    display_=lv_display_create(width,height);
    if(!display_){framebufferClose(&framebuffer_);return;}
    lv_display_set_user_data(display_,this);
    lv_display_set_color_format(display_,LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(display_,Flush);
    lv_display_set_buffers(display_,pixels_.data(),nullptr,
        static_cast<uint32_t>(pixels_.size()*sizeof(pixels_[0])),LV_DISPLAY_RENDER_MODE_FULL);
    Draw();
}

LauncherGui::~LauncherGui(){
    if(initialized_)lv_deinit();
    if(framebuffer_.has_init)framebufferClose(&framebuffer_);
}

void LauncherGui::Flush(lv_display_t* display,const lv_area_t*,uint8_t* pixels){
    auto& ui=*static_cast<LauncherGui*>(lv_display_get_user_data(display));
    u32 stride{};
    auto* dest=static_cast<uint8_t*>(framebufferBegin(&ui.framebuffer_,&stride));
    if(dest){
        for(int y=0;y<height;++y)
            std::memcpy(dest+y*stride,pixels+y*width*2,width*2);
        framebufferEnd(&ui.framebuffer_);
    }
    lv_display_flush_ready(display);
}

void LauncherGui::Update(){if(display_)lv_timer_handler();}

void LauncherGui::Status(std::string_view message){
    if(!display_)return;
    message_=message;
    lv_label_set_text(status_label_,message_.c_str());
    lv_refr_now(display_);
}

GuiAction LauncherGui::Input(u64 buttons){
    if(!display_)return GuiAction::None;
    constexpr std::size_t count=4;
    if(buttons&(HidNpadButton_Up|HidNpadButton_Left))focus_=(focus_+count-1)%count;
    else if(buttons&(HidNpadButton_Down|HidNpadButton_Right))focus_=(focus_+1)%count;
    else if(buttons&HidNpadButton_A){
        constexpr GuiAction actions[]{GuiAction::Vulkan,GuiAction::Update,GuiAction::Usb,GuiAction::Exit};
        return actions[focus_];
    }else return GuiAction::None;
    Draw();
    return GuiAction::None;
}

void LauncherGui::Draw(){
    auto* screen=lv_screen_active();
    lv_obj_clean(screen);
    lv_obj_remove_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen,lv_color_hex(background),0);
    lv_obj_set_style_bg_opa(screen,LV_OPA_COVER,0);
    Label(screen,56,34,900,"P4Dev " PAL4_P4DEV_VERSION,&lv_font_montserrat_36,primary);
    Label(screen,56,87,1100,"PAL4 VULKAN",&lv_font_montserrat_20,accent);
    Card(screen,56,145,1168,90,"Play PAL4","Start the installed Vulkan game.",focus_==0);
    Card(screen,56,245,1168,90,"Check for updates","Download and verify the latest Vulkan game.",focus_==1);
    Card(screen,56,345,1168,90,"USB upload","Transfer a game build or files from your PC.",focus_==2);
    Card(screen,56,445,1168,90,"Exit","Return to the Switch launcher.",focus_==3);
    status_label_=Label(screen,56,578,1168,message_.c_str(),&lv_font_montserrat_16,accent);
    Label(screen,56,658,1168,"D-pad  Select     A  Confirm     +  Exit",&lv_font_montserrat_20,muted);
}
}
