#include "vulkan_player_options.h"
#include "core/session/quality_policy.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/effects/dialog_manager_settings.h"
#include "core/session/game_session.h"
#include "ui/game/dialog.h"
#include "core/effects/atomic_distance.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace pal4::sdl_game {
namespace {
std::vector<std::string> Percent(int maximum){
    std::vector<std::string> result;result.reserve(static_cast<std::size_t>(maximum)+1);
    for(int n=0;n<=maximum;++n)result.push_back(std::to_string(n)+"%");
    return result;
}
int Level(float value){
    if(!std::isfinite(value))throw std::runtime_error("invalid saved audio level");
    return std::clamp(static_cast<int>(std::lround(std::clamp(value,0.f,1.f)*100.f)),0,100);
}
portable::PlayerSettingOption RenderOption(const char* id,std::string label,const auto& levels,
                                           std::uint32_t value,std::string first,const char* suffix){
    portable::PlayerSettingOption row{id,"Display",std::move(label),{std::move(first)}};
    for(std::size_t i=1;i<levels.size();++i)row.choices.push_back(std::to_string(levels[i])+suffix);
    row.value=static_cast<int>(std::find(levels.begin(),levels.end(),value)-levels.begin());
    return row;
}
}
VulkanPlayerOptions::VulkanPlayerOptions(portable::ChapterHost& host,ApplyAudio audio,std::string backend)
    :host_(host),audio_(std::move(audio)),controller_backend_(std::move(backend)){}

bool VulkanPlayerOptions::ReducedDetail() const noexcept {
    return host_.settings.reduce_distant_detail_override.value_or(prefer_smooth_detail_ || host_.settings.ReduceDistantDetail());
}

void VulkanPlayerOptions::ConfigureRendering(vulkan::RenderPreferences prefs,
                                             std::function<void(vulkan::RenderPreferences)> save){
    rendering_=prefs.Normalized();
    host_.SetRenderDistanceMultiplier(rendering_.renderDistance);
    save_rendering_=std::move(save);
}

void VulkanPlayerOptions::ConfigureVirtualPad(bool force,std::function<void(bool)> save){
    force_virtual_pad_=force;
    save_virtual_pad_=std::move(save);
}

void VulkanPlayerOptions::SelectLanguage(portable::i18n::Locale locale){
    if(language_==locale || !save_language_)return;
    save_language_(locale);
    language_=locale;
    portable::i18n::SetActiveLocale(locale);
}
void VulkanPlayerOptions::ConfigureLanguage(portable::i18n::Locale locale,std::function<void(portable::i18n::Locale)> save){
    language_=locale;
    portable::i18n::SetActiveLocale(locale);
    save_language_=std::move(save);
}

std::vector<portable::PlayerSettingOption> VulkanPlayerOptions::Read() const {
    namespace i18n = portable::i18n;
    const bool global=host_.global_snapshot && host_.global_settings && bool(host_.save_global_settings);
    const bool live_audio=global && bool(audio_);
    const bool voice=global && bool(host_.settings_store);
    auto* snapshot=host_.global_snapshot;
    const std::vector<std::string> toggle{i18n::Tr("settings.val.off"),i18n::Tr("settings.val.on")};
    std::vector<portable::PlayerSettingOption> rows{
        {"GraphicsQuality","Display",i18n::Tr("settings.row.graphics_quality"),{i18n::Tr("settings.val.quality_full"),i18n::Tr("settings.val.quality_fast")},
            ReducedDetail()?1:0,bool(host_.settings_store)},
        {"MusicVolume","Audio",i18n::Tr("settings.row.music_volume"),Percent(100),snapshot?Level(snapshot->AudioLevel(0)):100,live_audio,false},
        {"SoundVolume","Audio",i18n::Tr("settings.row.sound_volume"),Percent(100),snapshot?Level(snapshot->AudioLevel(1)):100,live_audio,false},
        {"VoiceEnabled","Audio",i18n::Tr("settings.row.voice_enabled"),toggle,host_.settings.dialogue_voice_enabled?1:0,voice},
        {"Sequence","Game",i18n::Tr("settings.row.sequence"),{i18n::Tr("settings.val.ally"),i18n::Tr("settings.val.enemy"),i18n::Tr("settings.val.all")},host_.global_settings?int(std::min(host_.global_settings->Word(4u),2u)):0,false},
        {"AutoSave","Game",i18n::Tr("settings.row.auto_save"),{i18n::Tr("settings.val.off"),i18n::Tr("settings.val.on"),i18n::Tr("rml.common.ask")},host_.global_settings?int(std::min(host_.global_settings->Word(0u),2u)):0,false},
        {"ClipDistance","Game",i18n::Tr("settings.row.clip_distance"),{i18n::Tr("rml.system.far"),i18n::Tr("rml.system.near")},host_.global_settings?int(std::min(host_.global_settings->Word(12u),1u)):0,global},
        {"Tutorial","Game",i18n::Tr("settings.row.tutorial"),toggle,host_.settings.tutorials_enabled?1:0,false},
        {"FieldBattleMusicResume","Game",i18n::Tr("settings.row.field_music_resume"),toggle,
            host_.settings.field_battle_music_resume?1:0,bool(host_.settings_store)},
        {"ControllerEnabled","Controller",i18n::Tr("settings.row.controller_enabled"),{i18n::Tr("settings.val.unsupported")},0,false},
        {"LeftDeadzone","Controller",i18n::Tr("settings.row.left_deadzone"),{i18n::Tr("settings.val.unsupported")},0,false},
        {"RightDeadzone","Controller",i18n::Tr("settings.row.right_deadzone"),{i18n::Tr("settings.val.unsupported")},0,false},
        {"InvertCameraX","Controller",i18n::Tr("settings.row.invert_cam_x"),{i18n::Tr("settings.val.unsupported")},0,false},
        {"InvertCameraY","Controller",i18n::Tr("settings.row.invert_cam_y"),{i18n::Tr("settings.val.unsupported")},0,false},
        {"ControllerBackend","Controller",i18n::Tr("settings.row.controller_backend"),{controller_backend_.empty()?i18n::Tr("settings.val.no_controller"):controller_backend_},0,false}
    };
    if(save_language_){
        std::vector<std::string> names;
        names.reserve(i18n::kLocaleCount);
        for(int i=0;i<i18n::kLocaleCount;++i)names.emplace_back(i18n::LocaleName(static_cast<i18n::Locale>(i)));
        const auto gamePos=std::find_if(rows.begin(),rows.end(),[](const auto& row){return row.section=="Game";});
        rows.insert(gamePos,portable::PlayerSettingOption{
            "Language","Game",i18n::Tr("settings.row.language"),std::move(names),i18n::LocaleIndex(language_),true});
    }
    if(save_virtual_pad_){
        const auto first=std::find_if(rows.begin(),rows.end(),[](const auto& row){return row.section=="Controller";});
        rows.insert(first,portable::PlayerSettingOption{
            "ForceVirtualPad","Controller",i18n::Tr("settings.row.force_virtual_pad"),toggle,force_virtual_pad_?1:0,true});
    }
    if(save_rendering_){
        rows.insert(rows.begin()+1,{
            RenderOption("FrameRateLimit",i18n::Tr("settings.row.frame_rate_limit"),vulkan::FrameRateLimits,rendering_.frameRateLimit,i18n::Tr("settings.val.unlimited")," FPS"),
            RenderOption("Anisotropy",i18n::Tr("settings.row.anisotropy"),vulkan::AnisotropyLevels,rendering_.anisotropy,i18n::Tr("settings.val.off"),"×"),
            RenderOption("RenderDistance",i18n::Tr("settings.row.render_distance"),vulkan::RenderDistanceLevels,rendering_.renderDistance,"1×","×"),
            RenderOption("RenderScalePercent","渲染缩放",RenderScaleLevels,rendering_.renderScalePercent,"50%","%")
        });
    }
    if(const auto* q=portable::quality::active;q&&q->add)q->add(q->context,rows);
    return rows;
}

void VulkanPlayerOptions::Apply(const std::vector<portable::PlayerSettingOption>& requested){
    const auto before=Read();std::unordered_set<std::string> ids;
    auto pending=host_.settings;
    auto rendering=rendering_;
    bool forceVirtualPad=force_virtual_pad_;
    auto language=language_;
    bool voiceChanged=false,audioChanged=false,clipChanged=false;
    int music=0,sound=0,clip=0;
    for(const auto& option:requested){
        const auto old=std::find_if(before.begin(),before.end(),[&](const auto& row){return row.id==option.id;});
        if(old==before.end() || !ids.insert(option.id).second || option.value<0 ||
           static_cast<std::size_t>(option.value)>=old->choices.size() || (!old->enabled && option.value!=old->value))
            throw std::invalid_argument("invalid player options request");
        const bool changed=old->value!=option.value;
        if(option.id=="MusicVolume"){music=option.value;audioChanged|=changed;}
        else if(option.id=="SoundVolume"){sound=option.value;audioChanged|=changed;}
        else if(option.id=="VoiceEnabled"){pending.dialogue_voice_enabled=option.value!=0;voiceChanged=changed;}
        else if(option.id=="FieldBattleMusicResume")pending.field_battle_music_resume=option.value!=0;
        else if(option.id=="GraphicsQuality" && changed)pending.reduce_distant_detail_override=option.value!=0;
        else if(option.id=="FrameRateLimit")rendering.frameRateLimit=vulkan::FrameRateLimits[option.value];
        else if(option.id=="Anisotropy")rendering.anisotropy=vulkan::AnisotropyLevels[option.value];
        else if(option.id=="RenderDistance")rendering.renderDistance=vulkan::RenderDistanceLevels[option.value];
        else if(option.id=="RenderScalePercent")rendering.renderScalePercent=RenderScaleLevels[option.value];
        else if(option.id=="ForceVirtualPad")forceVirtualPad=option.value!=0;
        else if(option.id=="Language")language=static_cast<portable::i18n::Locale>(option.value);
        else if(option.id=="ClipDistance"){clip=option.value;clipChanged=changed;}
    }
    if(ids.size()!=before.size())throw std::invalid_argument("incomplete player options request");
    if(const auto* q=portable::quality::active;q&&q->save)q->save(q->context,requested);
    SelectLanguage(language);
    if(forceVirtualPad!=force_virtual_pad_){
        save_virtual_pad_(forceVirtualPad);
        force_virtual_pad_=forceVirtualPad;
    }
    if(rendering!=rendering_){
        save_rendering_(rendering);
        rendering_=rendering;
        host_.SetRenderDistanceMultiplier(rendering_.renderDistance);
    }
    // Commit portable preferences together. A graphics-only or enhancement-only edit
    // must not rewrite the original global data or touch mixer levels.
    if(pending!=host_.settings){
        host_.settings_store->Save(pending);host_.settings=pending;
    }
    if(!voiceChanged && !audioChanged && !clipChanged)return;
    if(voiceChanged)host_.global_settings->SetByte(20u,pending.dialogue_voice_enabled);
    if(audioChanged){
        host_.global_snapshot->SetAudioLevel(0,music/100.f);
        host_.global_snapshot->SetAudioLevel(1,sound/100.f);
        host_.global_snapshot->SetAudioLevel(2,sound/100.f);
        audio_(music/100.f,sound/100.f);
    }
    if(clipChanged){
        host_.global_settings->SetWord(12u,static_cast<std::uint32_t>(clip));
        if(host_.distance)host_.distance->SetScaleOption(static_cast<unsigned>(clip));
    }
    host_.save_global_settings();
}
}
