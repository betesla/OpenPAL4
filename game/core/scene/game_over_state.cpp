#include "core/scene/game_over_state.h"
#include "core/combat/combat_transition_overlay.h"
#include <array>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct ChapterGameOverState::Impl final : ICombatTransitionRuntime {
    static constexpr std::uint32_t object=0x1000u,config=0x2000u,texture=0x3000u;
    ChapterGameOverServices services;
    std::array<std::uint32_t,5> image{};
    bool active{},loaded{},package_open{},logo_requested{};
    explicit Impl(ChapterGameOverServices value):services(std::move(value)) {
        if(!services.reset_screen_effect || !services.open_ui_package || !services.load_image || !services.close_ui_package || !services.release_image ||
           !services.draw_image || !services.request_logo || !services.width || !services.height)
            throw std::invalid_argument("GameOver requires live screen, image and Logo owners");
        (void)CombatTransitionOverlay::Construct(object,*this);
    }
    std::uint32_t& Word(std::uint32_t address){
        if(address<object || address>=object+20u || (address-object)%4u)throw std::out_of_range("GameOver state word");
        return image[(address-object)/4u];
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==config)return services.width;if(address==config+4u)return services.height;return Word(address);
    }
    float ReadFloat(std::uint32_t address) override {return std::bit_cast<float>(Word(address));}
    void WriteWord(std::uint32_t address,std::uint32_t value) override {Word(address)=value;}
    void WriteFloat(std::uint32_t address,float value) override {Word(address)=std::bit_cast<std::uint32_t>(value);}
    void Free(std::uint32_t) override {throw std::logic_error("GameOver image is owned by its state");}
    std::uint32_t ScreenEffect() override {return 1u;}
    void InitializeEffectParameters(std::uint32_t value) override {if(value!=1u)throw std::invalid_argument("GameOver screen effect");services.reset_screen_effect();}
    void ProcessScript6() override {if(package_open)throw std::logic_error("GameOver UI package already open");services.open_ui_package();package_open=true;}
    std::uint32_t TextureDictionary() override {return 1u;}
    std::uint32_t LoadTexture(std::uint32_t dictionary,std::uint32_t name) override {
        if(dictionary!=1u || name!=CombatTransitionOverlay::kTextureName || loaded || !package_open)throw std::logic_error("GameOver image ownership");
        services.load_image();loaded=true;return texture;
    }
    void CleanupScripts() override {if(!package_open)throw std::logic_error("GameOver UI package is not open");services.close_ui_package();package_open=false;}
    std::uint32_t GameConfig() override {return config;}
    std::int32_t Ftol(double value) override {return static_cast<std::int32_t>(value);}
    std::uint32_t DrawRectangle(std::uint32_t frame,std::uint32_t x,std::uint32_t y,std::uint32_t width,
        std::uint32_t height,std::uint32_t image_token,std::uint32_t r,std::uint32_t g,std::uint32_t b,std::int32_t alpha) override {
        if(!frame || x || y || width!=services.width || height!=services.height || image_token!=texture ||
           !loaded || r!=255u || g!=255u || b!=255u || alpha<0 || alpha>255)
            throw std::logic_error("GameOver draw parameters");
        services.draw_image(frame,width,height,static_cast<std::uint8_t>(alpha));return 1u;
    }
    std::uint32_t GameInstance() override {return 1u;}
    void InitializeStateAndUI(std::uint32_t game,std::uint32_t state,std::uint32_t document) override {
        if(game!=1u || state || document || logo_requested)throw std::logic_error("GameOver Logo request");
        services.request_logo();logo_requested=true;
    }
    void Leave(){
        if(!active)throw std::logic_error("GameOver is not active");
        (void)CombatTransitionOverlay::ResetProperties(object,*this);
        if(loaded){services.release_image();loaded=false;}active=false;logo_requested=false;
    }
};
ChapterGameOverState::ChapterGameOverState(ChapterGameOverServices services):impl_(std::make_unique<Impl>(std::move(services))){}
ChapterGameOverState::~ChapterGameOverState(){if(impl_->active || impl_->loaded || impl_->package_open)std::terminate();}
bool ChapterGameOverState::Enter(std::uint32_t,std::uint32_t){
    auto& p=*impl_;if(p.active || p.loaded)throw std::logic_error("GameOver already active");
    try{(void)CombatTransitionOverlay::Initialize(Impl::object,p);p.active=true;return true;}
    catch(...){(void)CombatTransitionOverlay::ResetProperties(Impl::object,p);if(p.package_open)p.CleanupScripts();if(p.loaded){p.services.release_image();p.loaded=false;}throw;}
}
void ChapterGameOverState::Leave(std::uint32_t){impl_->Leave();}
std::uint32_t ChapterGameOverState::Update(float elapsed){
    auto& p=*impl_;if(!p.active || p.logo_requested || !std::isfinite(elapsed) || elapsed<0)throw std::logic_error("GameOver update unavailable");
    CombatTransitionOverlay::AdvanceTimer(Impl::object,elapsed,p);return 0u;
}
void ChapterGameOverState::Render(std::uint32_t frame){auto& p=*impl_;if(!p.active || p.logo_requested)throw std::logic_error("GameOver render unavailable");(void)CombatTransitionOverlay::Draw(Impl::object,frame,p);}
bool ChapterGameOverState::NeedsLeave()const noexcept{return impl_->active;}
bool ChapterGameOverState::CanRetire()const noexcept{return !impl_->active && !impl_->loaded && !impl_->package_open;}
}
