// Thin preview/test host; uses upstream platform and renderer implementations.
// Automated tests create an invisible WGL window and never claim focus.
#include <RmlUi_Backend.h>
#include <RmlUi_Platform_Win32.h>
#include <RmlUi_Renderer_GL2.h>
#include <RmlUi/Core.h>
#include <memory>
#include "ports/windows_rw/game_window/display_target.h"

namespace {
bool visible{};
constexpr wchar_t window_class[]=L"OpenPAL4RmlUiGallery";
struct State {
    SystemInterface_Win32 system;
    RenderInterface_GL2 renderer;
    TextInputMethodEditor_Win32 ime;
    HWND window{};HDC dc{};HGLRC gl{};
    Rml::Context* context{};
    bool running{true};
    int width{},height{};
};
std::unique_ptr<State> state;
LRESULT CALLBACK Procedure(HWND window,UINT message,WPARAM wparam,LPARAM lparam) {
    if(state) {
        if(message==WM_CLOSE){state->running=false;return 0;}
        if(message==WM_SIZE) {
            state->width=LOWORD(lparam);state->height=HIWORD(lparam);
            if(state->gl)state->renderer.SetViewport(state->width,state->height);
            if(state->context && state->width>0 && state->height>0)
                state->context->SetDimensions({state->width,state->height});
            return 0;
        }
        if(state->context && !RmlWin32::WindowProcedure(state->context,state->ime,window,message,wparam,lparam))return 0;
    }
    return DefWindowProcW(window,message,wparam,lparam);
}
}
void ConfigureGalleryWindow(bool show) {visible=show;}
bool Backend::Initialize(const char* title,int width,int height,bool) {
    using SetDpi=HANDLE(WINAPI*)(HANDLE);
    const auto set_dpi=reinterpret_cast<SetDpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetThreadDpiAwarenessContext"));
    if(set_dpi)set_dpi(reinterpret_cast<HANDLE>(-4));
    state=std::make_unique<State>();state->width=width;state->height=height;
    auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW definition{};definition.style=CS_OWNDC;
    definition.lpfnWndProc=Procedure;definition.hInstance=instance;
    definition.hCursor=LoadCursor(nullptr,IDC_ARROW);definition.lpszClassName=window_class;
    if(!RegisterClassW(&definition))return false;
    const auto target=pal4::SelectNativeDisplayTarget();
    int x=target.bounds.left,y=target.bounds.top;
    if(visible){width=target.bounds.right-x;height=target.bounds.bottom-y;state->width=width;state->height=height;}
    // A caption would push the client below the monitor origin and clip a
    // full-height WGL capture when the monitor matches the requested viewport.
    state->window=CreateWindowExW(0,window_class,RmlWin32::ConvertToUTF16(title).c_str(),WS_POPUP,
        x,y,width,height,nullptr,nullptr,instance,nullptr);
    if(!state->window)return false;
    RECT client{};
    if(!GetClientRect(state->window,&client) || client.right!=width || client.bottom!=height)return false;
    state->dc=GetDC(state->window);
    PIXELFORMATDESCRIPTOR pixel{};pixel.nSize=sizeof(pixel);pixel.nVersion=1;
    pixel.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;pixel.iPixelType=PFD_TYPE_RGBA;
    pixel.cColorBits=32;pixel.cAlphaBits=8;pixel.cDepthBits=24;pixel.cStencilBits=8;
    const int format=ChoosePixelFormat(state->dc,&pixel);
    if(!format || !SetPixelFormat(state->dc,format,&pixel))return false;
    state->gl=wglCreateContext(state->dc);
    if(!state->gl || !wglMakeCurrent(state->dc,state->gl))return false;
    state->renderer.SetViewport(width,height);state->system.SetWindow(state->window);
    Rml::SetTextInputHandler(&state->ime);
    if(visible)ShowWindow(state->window,SW_SHOWNOACTIVATE);
    return true;
}
void Backend::Shutdown() {
    if(!state)return;
    if(Rml::GetTextInputHandler()==&state->ime)Rml::SetTextInputHandler(nullptr);
    if(state->gl){wglMakeCurrent(nullptr,nullptr);wglDeleteContext(state->gl);}
    if(state->dc)ReleaseDC(state->window,state->dc);
    if(state->window)DestroyWindow(state->window);
    UnregisterClassW(window_class,GetModuleHandleW(nullptr));state.reset();
}
Rml::SystemInterface* Backend::GetSystemInterface(){return &state->system;}
Rml::RenderInterface* Backend::GetRenderInterface(){return &state->renderer;}
bool Backend::ProcessEvents(Rml::Context* context,KeyDownCallback,bool) {
    state->context=context;
    if(state->width>0 && state->height>0)context->SetDimensions({state->width,state->height});
    MSG message{};
    while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
        if(message.message==WM_QUIT){state->running=false;break;}
        TranslateMessage(&message);DispatchMessageW(&message);
    }
    state->context=nullptr;
    return state->running;
}
void Backend::RequestExit(){state->running=false;}
void Backend::BeginFrame(){state->renderer.BeginFrame();state->renderer.Clear();}
void Backend::PresentFrame(){state->renderer.EndFrame();SwapBuffers(state->dc);}
