#include "render/librw/librw_combat_screen_catalog.h"
#ifndef PAL4_COMBAT_SCREEN_PORTABLE_ONLY
#include "render/librw/librw_device.h"
#endif
#include "core/effects/render_device.h"
#include <rw.h>
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/session/game_manager_initializer.h"
#include "core/session/game_manager_reset.h"
#include "core/effects/screen_effect_camera.h"
#include <map>
#include <stdexcept>
#include <utility>

namespace pal4::graphics {
namespace {void Require(bool v,const char* what){if(!v)throw std::logic_error(what);}}
struct LibrwCombatScreenCatalog::Impl final:IGameManagerResetRuntime,
    IScreenEffectCameraRuntime,IScreenEffectDispatchRuntime {
    portable::ChapterCombatSystemOwner& system;portable::CombatActorManagerIdentity& manager;portable::RenderDevice& device;std::function<rw::Camera*()> gameCamera;CombatScreenDeviceBindings bindings;
    portable::ObjectMemory& memory;ScreenEffectDispatcherState state{};ScreenEffectCameraRecord capture{};
    std::map<std::uint32_t,std::uint32_t> handlers;std::uint32_t sentinel{},record{};
    rw::Raster *color{},*depth{};rw::Camera* camera{};rw::Frame* frame{};rw::Texture* texture{};
    explicit Impl(portable::ChapterCombatSystemOwner& s,portable::CombatActorManagerIdentity& m,CombatScreenDeviceBindings d)
        :system(s),manager(m),device(d.device),gameCamera(d.camera),bindings(std::move(d)),memory(s.Memory()){Require(bool(gameCamera),"Combat screen camera binding missing");}
    void Check()const{Require(manager.Token() && system.ReadWord(system.Token()+424u)==manager.Token(),"Combat screen manager identity changed");Require(device.resourceChangesAllowed() && gameCamera() && gameCamera()->getFrame(),"Combat screen capture requires idle framed device");}
    void Sync(){const auto base=manager.Token()+260u;memory.WriteByte(base,state.enabled);memory.WriteDword(base+4u,static_cast<std::uint32_t>(state.active));memory.WriteDword(base+8u,static_cast<std::uint32_t>(state.current_key));memory.WriteDword(base+12u,state.current_handler);memory.WriteDword(base+16u,state.frame_state);memory.WriteDword(base+20u,state.tree_field);memory.WriteDword(base+24u,state.tree_sentinel);memory.WriteDword(base+32u,static_cast<std::uint32_t>(handlers.size()));}
    void Rollback(){
        for(const auto& [key,a]:handlers){(void)key;(void)memory.Free(a);}handlers.clear();
        ScreenEffectCamera::Cleanup(capture,*this);
        if(camera){if(camera->world)camera->world->removeCamera(camera);camera->setFrame(nullptr);camera->frameBuffer=nullptr;camera->zBuffer=nullptr;camera->destroy();camera=nullptr;}
        if(frame){frame->destroy();frame=nullptr;}
        if(texture){texture->destroy();texture=nullptr;color=nullptr;if(bindings.color_retired)bindings.color_retired();}
        if(color){color->destroy();color=nullptr;if(bindings.color_retired)bindings.color_retired();}
        if(depth){depth->destroy();depth=nullptr;}
        if(record){(void)memory.Free(record);record=0;}
        if(sentinel){(void)memory.Free(sentinel);sentinel=0;}
        state={};Sync();
    }
    void SyncCapture(){Require(record!=0,"Combat capture record absent");memory.WriteByte(record,capture.active);memory.WriteDword(record+4u,capture.texture);memory.WriteDword(record+8u,capture.camera);memory.WriteDword(record+12u,static_cast<std::uint32_t>(capture.width));memory.WriteDword(record+16u,static_cast<std::uint32_t>(capture.height));memory.WriteDword(record+20u,capture.clear_color);}
    struct Init final:IGameManagerInitRuntime {
        Impl& p;explicit Init(Impl& value):p(value){}
        void ResetExisting(ScreenEffectDispatcherState& s)override{(void)GameManagerReset::Reset(s,0u,p);}
        std::uint32_t AllocateCameraRecord()override{p.record=p.memory.Allocate(sizeof(ScreenEffectCameraRecord));if(!p.record)throw std::bad_alloc();return p.record;}
        bool InitializeCamera(std::uint32_t a)override{Require(a==p.record,"foreign Combat capture record");return ScreenEffectCamera::Initialize(p.capture,p)!=0;}
        void DestroyCameraRecord(std::uint32_t a)override{Require(a==p.record,"foreign Combat capture record");ScreenEffectCamera::Cleanup(p.capture,p);(void)p.memory.Free(p.record);p.record=0;}
        std::uint32_t AllocateObject(std::uint32_t n)override{const auto a=p.memory.Allocate(n);if(!a)throw std::bad_alloc();return a;}
        void InitializeObject(std::uint32_t a,const ManagerObjectImage& image)override{for(std::uint32_t i=0;i<image.size;++i)if(image.written[i])p.memory.WriteByte(a+i,image.bytes[i]);}
        void MakePair(std::uint32_t,std::uint32_t)override{}
        void InsertManager(std::uint32_t key,std::uint32_t a)override{try{if(!p.handlers.emplace(key,a).second)throw std::logic_error("duplicate Combat screen handler");}catch(...){(void)p.memory.Free(a);throw;}}
        void SetNodeData(std::uint32_t key)override{(void)p.handlers.at(key);}
    };
    void CallHandler(std::uint32_t a,std::uint32_t slot)override{
        if(slot==0x10u){Require(bool(bindings.shutdown_handler),"active Combat screen handler cannot stop without backend");
            if(memory.ReadByte(a+4u))memory.WriteByte(a+5u,0u);return;}
        Require(slot==0x34u,"invalid Combat screen shutdown slot");
        if((memory.ReadByte(a+4u) || memory.ReadByte(a+5u)) && bindings.shutdown_handler)bindings.shutdown_handler(a);
        Require(memory.ReadByte(a+4u)==0 && memory.ReadByte(a+5u)==0,"active Combat screen handler cannot retire without backend");}
    std::uint32_t FirstNode(std::uint32_t end)override{return handlers.empty()?end:handlers.begin()->first;}
    std::uint32_t NodeObject(std::uint32_t n)override{return handlers.at(n);}
    void InvokeShutdown(std::uint32_t a,std::uint32_t slot)override{CallHandler(a,slot);}
    void DeleteObject(std::uint32_t a,std::uint8_t flags)override{Require(flags==1u,"Combat screen deletion flags");(void)memory.Free(a);}
    std::uint32_t RemoveNode(ScreenEffectDispatcherState& s,std::uint32_t n)override{Require(handlers.erase(n)==1u,"foreign Combat screen node");return FirstNode(s.tree_sentinel);}
    void CleanupCamera(std::uint32_t a)override{Require(a==record,"foreign Combat capture cleanup");ScreenEffectCamera::Cleanup(capture,*this);}
    std::uint32_t DestroyCameraRecord(std::uint32_t a)override{Require(a==record,"foreign Combat capture destruction");(void)memory.Free(record);record=0;return 0;}
    std::int32_t ScreenWidth()override{return device.info().width;}
    std::int32_t ScreenHeight()override{return device.info().height;}
    std::uint32_t CreateRaster(std::int32_t w,std::int32_t h,std::uint32_t bits,std::uint32_t flags)override{
        Require(bits==0u && (flags==5u || flags==1u),"Combat capture raster arguments");
        auto*& raster=flags==5u?color:depth;raster=bindings.create_raster?bindings.create_raster(w,h,flags):rw::Raster::create(w,h,flags==5u?32:24,flags==5u?rw::Raster::CAMERATEXTURE:rw::Raster::ZBUFFER);return raster?flags:0u;
    }
    void DestroyRaster(std::uint32_t a)override{auto*& raster=a==5u?color:depth;Require((a==5u || a==1u) && raster,"foreign Combat capture raster");raster->destroy();raster=nullptr;if(a==5u && bindings.color_retired)bindings.color_retired();}
    std::uint32_t CreateCamera()override{camera=rw::Camera::create();if(!camera)throw std::bad_alloc();return 2u;}
    void SetCameraRaster(std::uint32_t c,std::uint32_t offset,std::uint32_t r)override{Require(c==2u && camera && (offset==96u || offset==100u),"foreign Combat capture camera raster");if(offset==96u){Require(!r || r==5u,"foreign color raster");camera->frameBuffer=r?color:nullptr;}else{Require(!r || r==1u,"foreign depth raster");camera->zBuffer=r?depth:nullptr;}}
    std::uint32_t CameraRaster(std::uint32_t c,std::uint32_t offset)override{Require(c==2u && camera,"foreign Combat capture camera");if(offset==96u)return camera->frameBuffer?5u:0u;if(offset==100u)return camera->zBuffer?1u:0u;throw std::invalid_argument("Combat capture raster offset");}
    std::uint32_t CreateFrame()override{frame=rw::Frame::create();if(!frame)throw std::bad_alloc();return 3u;}
    void AttachFrame(std::uint32_t c,std::uint32_t f)override{Require(c==2u && f==3u && camera && frame,"foreign Combat capture frame");camera->setFrame(frame);}
    float GameNearClip()override{return gameCamera()->nearPlane;}
    float GameFarClip()override{return gameCamera()->farPlane;}
    void SetNearClip(std::uint32_t c,float v)override{Require(c==2u,"foreign camera");camera->setNearPlane(v);}
    void SetFarClip(std::uint32_t c,float v)override{Require(c==2u,"foreign camera");camera->setFarPlane(v);}
    std::array<float,2> ActiveViewWindow()override{return {gameCamera()->viewWindow.x,gameCamera()->viewWindow.y};}
    void SetViewWindow(std::uint32_t c,const std::array<float,2>& v)override{Require(c==2u,"foreign camera");const rw::V2d window{v[0],v[1]};camera->setViewWindow(&window);}
    std::uint32_t CreateTexture(std::uint32_t r)override{Require(r==5u && color,"foreign Combat capture texture raster");texture=rw::Texture::create(color);if(!texture)throw std::bad_alloc();return 4u;}
    void ClearCamera(std::uint32_t c,const std::uint32_t&,std::uint32_t flags)override{Require(c==2u && flags==3u,"Combat capture clear arguments");rw::RGBA rgba{0,0,0,255};if(bindings.clear_camera)bindings.clear_camera(camera,rgba,flags);else camera->clear(&rgba,flags);}
    std::uint32_t EndUpdate(std::uint32_t)override{throw std::logic_error("Combat capture frame is not active");}
    std::uint32_t ActiveGameCamera()override{return gameCamera()?6u:0u;}
    std::uint32_t WorldForCamera(std::uint32_t c)override{Require(c==2u || c==6u,"foreign camera world");return (c==2u?camera->world:gameCamera()->world)?7u:0u;}
    void RemoveCamera(std::uint32_t w,std::uint32_t c)override{Require(w==7u && c==2u && camera->world,"foreign capture world removal");camera->world->removeCamera(camera);}
    void AddCamera(std::uint32_t w,std::uint32_t c)override{Require(w==7u && c==2u && gameCamera()->world,"foreign capture world addition");gameCamera()->world->addCamera(camera);}
    void DestroyTexture(std::uint32_t t)override{Require(t==4u && texture,"foreign capture texture");texture->destroy();texture=nullptr;color=nullptr;if(bindings.color_retired)bindings.color_retired();}
    void DestroyCamera(std::uint32_t c)override{Require(c==2u && camera,"foreign capture camera");camera->setFrame(nullptr);camera->destroy();camera=nullptr;if(frame){frame->destroy();frame=nullptr;}}
    ScreenEffectCameraRecord* AllocateRecord(std::uint32_t)override{throw std::logic_error("borrowed Combat capture record");}
    std::uint32_t FreeRecord(ScreenEffectCameraRecord*)override{throw std::logic_error("borrowed Combat capture record");}
    void PrepareSearch(ScreenEffectDispatcherState&)override{}
    std::uint32_t SearchNode(const ScreenEffectDispatcherState& s,std::int32_t key)override{const auto i=handlers.lower_bound(static_cast<std::uint32_t>(key));return i==handlers.end()?s.tree_sentinel:i->first;}
    std::int32_t NodeKey(std::uint32_t n)override{return static_cast<std::int32_t>(n);}
    std::uint32_t NodeHandler(std::uint32_t n)override{return handlers.at(n);}
    bool TestHandler(std::uint32_t a,std::uint32_t slot)override{if(bindings.test_handler)return bindings.test_handler(a,slot);throw std::logic_error("Combat screen effect shader backend is not bound");}
    void ActivateHandler(std::uint32_t a)override{if(bindings.activate_handler){bindings.activate_handler(a);return;}throw std::logic_error("Combat screen effect shader backend is not bound");}
};
#ifndef PAL4_COMBAT_SCREEN_PORTABLE_ONLY
LibrwCombatScreenCatalog::LibrwCombatScreenCatalog(portable::ChapterCombatSystemOwner& s,portable::CombatActorManagerIdentity& m,LibrwDevice& d):LibrwCombatScreenCatalog(s,m,CombatScreenDeviceBindings{d,[&d]{return d.camera();},{},{},{},{},{},{}}){}
#endif
LibrwCombatScreenCatalog::LibrwCombatScreenCatalog(portable::ChapterCombatSystemOwner& s,portable::CombatActorManagerIdentity& m,CombatScreenDeviceBindings d):impl_(std::make_unique<Impl>(s,m,std::move(d))){}
LibrwCombatScreenCatalog::~LibrwCombatScreenCatalog(){try{Close();}catch(...){std::terminate();}}
void LibrwCombatScreenCatalog::Initialize(){auto& p=*impl_;p.Check();Require(!p.state.enabled && !p.sentinel,"Combat screen catalog already initialized");p.sentinel=p.memory.Allocate(24u);if(!p.sentinel)throw std::bad_alloc();p.state.tree_sentinel=p.sentinel;try{Impl::Init init(p);if(!GameManagerInitializer::Initialize(p.state,0u,init))throw std::runtime_error("Combat capture initialization failed");ScreenEffectCamera::SyncWorld(p.capture,p);p.SyncCapture();std::string error;if(!p.bindings.create_raster && !p.device.restoreAfterExternalRenderer(error))throw std::runtime_error(error);p.Sync();}catch(...){p.Rollback();std::string error;if(!p.bindings.create_raster)(void)p.device.restoreAfterExternalRenderer(error);throw;}}
void LibrwCombatScreenCatalog::Close(){auto& p=*impl_;if(!p.sentinel)return;p.Check();(void)GameManagerReset::Reset(p.state,0u,p);(void)p.memory.Free(p.sentinel);p.sentinel=0;p.state={};p.Sync();}
void LibrwCombatScreenCatalog::HandleScript(std::int32_t key){auto& p=*impl_;Require(p.state.enabled,"Combat screen catalog is not initialized");ScreenEffectDispatcher::HandleScript(p.state,key,p);p.Sync();}
std::size_t LibrwCombatScreenCatalog::HandlerCount()const noexcept{return impl_->handlers.size();}
std::uint32_t LibrwCombatScreenCatalog::HandlerToken(std::uint32_t key)const{return impl_->handlers.at(key);}
bool LibrwCombatScreenCatalog::Initialized()const noexcept{return impl_->state.enabled!=0;}
std::int32_t LibrwCombatScreenCatalog::ActiveKey()const noexcept{return impl_->state.active?impl_->state.current_key:0;}
}
