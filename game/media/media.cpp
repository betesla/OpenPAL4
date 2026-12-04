#include "media/media.h"
#include "media/audio/background_music_player.h"
#include "core/base/gbk.h"
#include <algorithm>
#include <cctype>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
struct MusicStopPlan {
    bool stop_requested{};
    bool threshold_requested{};
    std::uint32_t target_handle{};
    std::uint32_t threshold_bits{};
    float fade_seconds{};
};
// Adapter for the existing music controller. It plans platform actions without
// pretending that scene music initializers or one-shot restoration are bound.
class MusicPlan:public pal4::IBackgroundMusicRuntime {
public:
    MusicPlayback& playback;
    MusicStopPlan* stop{};
    explicit MusicPlan(MusicPlayback& value,MusicStopPlan* stop_plan=nullptr):playback(value),stop(stop_plan) {}
    std::string_view DefaultTrack() override{return {};}
    std::string_view MusicDirectory() override{return {};}
    std::uint32_t PlaySound(std::string_view path,bool once,bool on_script_finish) override {playback.member=path;playback.loop=!once;playback.on_script_finish=on_script_finish;return 1;}
    std::uint32_t FadeInAudio(std::uint32_t,float seconds) override {playback.fade_in_seconds=seconds;return 0;}
    std::uint32_t FadeOutAudio(std::uint32_t handle,float seconds) override {playback.fade_out_seconds=seconds;if(stop){stop->stop_requested=true;stop->target_handle=handle;stop->fade_seconds=seconds;}return 0;}
    std::uint32_t StopAudioImmediately(std::uint32_t handle) override {playback.fade_out_seconds=0;if(stop){stop->stop_requested=true;stop->target_handle=handle;stop->fade_seconds=0;}return 0;}
    std::uint32_t CleanupTemporaryText() override{return 0;}
    std::uint32_t CleanupTemporaryPath() override{return 0;}
    [[noreturn]] static void Missing(){throw std::runtime_error("scene music/restoration service is not bound");}
    void InitializeScript() override{Missing();}
    std::uint32_t CreateInterpreter(std::string_view,std::string_view,std::string_view) override{Missing();}
    bool ExecuteInterpreter(std::uint32_t,pal4::BackgroundMusicPlayer&) override{Missing();}
    void HandleException(std::uint32_t) override{Missing();}
    void ReleaseException(std::uint32_t) override{Missing();}
    void CleanupScripts() override{Missing();}
    bool IsAudioActive(std::uint32_t) override{Missing();}
    std::uint8_t PauseAudio(std::uint32_t) override{Missing();}
    std::uint32_t SetAudioProperty(std::uint32_t handle,std::uint32_t value_bits) override{if(!stop)Missing();stop->threshold_requested=true;stop->target_handle=handle;stop->threshold_bits=value_bits;return handle?value_bits:0u;}
    std::uint8_t SavedTextAssignmentResult(std::string_view,bool) override{Missing();}
};
class SceneMusicPlan final : public MusicPlan, public IScriptServices {
    ScriptGlobals& globals_;
    std::span<const std::uint8_t> bytes_;
    std::string scene_, entry_;
    pal4::BackgroundMusicPlayer* player_{};
public:
    SceneMusicPlan(MusicPlayback& playback,MusicStopPlan& stop,ScriptGlobals& globals,
        std::span<const std::uint8_t> bytes,std::string_view scene)
        :MusicPlan(playback,&stop),globals_(globals),bytes_(bytes),scene_(scene) {}
    void InitializeScript() override {}
    std::uint32_t CreateInterpreter(std::string_view,std::string_view name,std::string_view) override {
        entry_=std::string(name);return 1;
    }
    bool ExecuteInterpreter(std::uint32_t,pal4::BackgroundMusicPlayer& player) override {
        ScriptSession script(globals_,*this);script.LoadCsb("music",bytes_,DecodeGbk);
        const auto declaration="void "+entry_+"()";
        if(!script.HasFunction("music",declaration))return false;
        player_=&player;script.Start("music",declaration);
        const auto state=script.Execute();player_=nullptr;
        if(state!=ScriptState::finished)throw std::runtime_error("scene music initializer failed: "+script.Error());
        return false;
    }
    void CleanupScripts() override {}
    std::uint8_t SavedTextAssignmentResult(std::string_view,bool) override {return 0;}
    ScriptResponse Invoke(const ScriptCall& call) override {
        if(call.system_id==200 && call.arguments.empty())
            return {!scene_.empty() && std::tolower(static_cast<unsigned char>(scene_.back()))=='y',false};
        if(call.arguments.size()!=1)throw std::runtime_error("invalid music initializer arguments");
        const auto& argument=std::get<std::string>(call.arguments[0]);
        if(call.system_id==124 && player_){(void)player_->AssignSavedTrack(argument,*this);return {};}
        if(call.system_id==125){
            const bool equal=argument.size()==scene_.size() && std::equal(argument.begin(),argument.end(),scene_.begin(),
                [](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);});
            return {equal,false};
        }
        throw std::runtime_error("unbound scene music initializer service "+std::to_string(call.system_id));
    }
};
}
struct MediaServices::MusicState {pal4::BackgroundMusicPlayer player;};
MediaServices::MediaServices(IScriptContextServices& next,std::uint64_t generation):next_(next),generation_(generation),music_(std::make_shared<MusicState>()) {
    if(!generation)throw std::invalid_argument("media generation must be nonzero");
}
void MediaServices::BindMusicStopTransport(const void* owner){
    if(!owner)throw std::invalid_argument("music stop transport owner is null");
    if(music_stop_transport_owner_ && music_stop_transport_owner_!=owner)
        throw std::logic_error("music stop transport already has an owner");
    music_stop_transport_owner_=owner;
}
void MediaServices::UnbindMusicStopTransport(const void* owner) noexcept{
    if(music_stop_transport_owner_==owner)music_stop_transport_owner_=nullptr;
}
void MediaServices::ResetForSaveLoad(){
    if(pending_ || !commands_.empty())throw std::logic_error("save BGM reset requires an idle media owner");
    music_->player.SetState(0);
}
void MediaServices::RestoreSceneMusic(std::string_view world,std::string_view scene,ScriptGlobals& globals,
    std::span<const std::uint8_t> bytes){
    InitializeMusic(world,scene,globals,bytes,false);
}
void MediaServices::StartCombatMusic(std::string_view world,std::string_view scene,ScriptGlobals& globals,
    std::span<const std::uint8_t> bytes){
    InitializeMusic(world,scene,globals,bytes,true);
}
void MediaServices::InitializeMusic(std::string_view world,std::string_view scene,ScriptGlobals& globals,
    std::span<const std::uint8_t> bytes,bool combat){
    if(world.empty() || scene.empty() || bytes.empty())throw std::invalid_argument("scene music requires world, scene and CSB");
    if(pending_)throw std::logic_error("scene music requires idle media");
    auto planned=std::make_shared<MusicState>(*music_);MusicPlayback playback;MusicStopPlan stop;
    SceneMusicPlan plan(playback,stop,globals,bytes,scene);
    if(combat)(void)planned->player.RestoreNormalBackgroundMusic(world,plan);
    else (void)planned->player.SetBackgroundMusic(world,{},plan);
    if(!playback.member.empty() && (playback.member.size()>128 || playback.member.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=std::string::npos || playback.member.find("..")!=std::string::npos || playback.member.front()=='.'))
        throw std::invalid_argument("invalid scene music member");
    if(stop.stop_requested && stop.target_handle && music_operation_){
        if(next_id_==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("media operation ID exhausted");
        MediaCommand command;command.generation=generation_;command.id=++next_id_;command.kind=MediaKind::stop_music;
        command.requires_completion=false;command.target_music_operation=music_operation_;command.music_stop_seconds=stop.fade_seconds;
        commands_.push_back(std::move(command));
    }
    if(!playback.member.empty()){
        for(auto& c:playback.member)if(c>='A' && c<='Z')c=static_cast<char>(c+('a'-'A'));
        if(next_id_==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("media operation ID exhausted");
        MediaCommand command;command.generation=generation_;command.id=++next_id_;command.kind=MediaKind::play_music;
        command.requires_completion=false;command.music=std::move(playback);music_operation_=command.id;commands_.push_back(std::move(command));
    }
    music_=std::move(planned);
}
void MediaServices::PlaySpecialMusic(std::string_view track,float fade_seconds,bool restore){
    if(track.empty() || track.size()>128 || track.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=std::string_view::npos || track.find("..")!=std::string_view::npos || track.front()=='.' || !std::isfinite(fade_seconds))
        throw std::invalid_argument("invalid special music");
    if(pending_)throw std::logic_error("special music requires idle media");
    auto planned=std::make_shared<MusicState>(*music_);MusicPlayback playback;MusicStopPlan stop;MusicPlan plan(playback,&stop);
    (void)planned->player.FadeInSpecialBackgroundMusic(track,fade_seconds,restore,plan);
    if(stop.stop_requested && stop.target_handle && music_operation_){
        if(next_id_==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("media operation ID exhausted");
        MediaCommand command;command.generation=generation_;command.id=++next_id_;command.kind=MediaKind::stop_music;
        command.requires_completion=false;command.target_music_operation=music_operation_;command.music_stop_seconds=stop.fade_seconds;
        commands_.push_back(std::move(command));
    }
    if(!playback.member.empty()){
        for(auto& c:playback.member)if(c>='A' && c<='Z')c=static_cast<char>(c+('a'-'A'));
        if(next_id_==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("media operation ID exhausted");
        MediaCommand command;command.generation=generation_;command.id=++next_id_;command.kind=MediaKind::play_music;
        command.requires_completion=false;command.music=std::move(playback);music_operation_=command.id;commands_.push_back(std::move(command));
    }
    music_=std::move(planned);
}
void MediaServices::CompleteBackgroundMusic(std::uint64_t generation,std::uint64_t id,bool success){
    if(generation!=generation_ || id!=music_operation_)return;
    if(success){++music_started_;music_paused_=false;}else music_operation_=0;
}
ScriptResponse MediaServices::Invoke(const ScriptRequest& request) {
    const auto& call=request.call;
    if(call.system_id!=127 && call.system_id!=128 && call.system_id!=237 && call.system_id!=238 && call.system_id!=297)return next_.Invoke(request);
    if(call.system_id==128 && !MusicStopTransportAvailable())
        throw std::runtime_error("script music stop transport is not bound");
    if(pending_)throw std::logic_error("another media operation is pending");
    MediaCommand command;command.generation=generation_;
    command.kind=call.system_id==127?MediaKind::play_music:call.system_id==128?MediaKind::stop_music:call.system_id==297?MediaKind::movie:call.system_id==237?MediaKind::pause_music:MediaKind::resume_music;
    std::shared_ptr<MusicState> planned_music;
    if(call.system_id==127) {
        if(call.arguments.size()!=4)throw std::invalid_argument("invalid script music arguments");
        const auto& track=std::get<std::string>(call.arguments[0]);const auto mode=std::get<std::int32_t>(call.arguments[1]);
        const auto fade=std::get<float>(call.arguments[2]),restore=std::get<float>(call.arguments[3]);
        if(!std::isfinite(fade) || !std::isfinite(restore))throw std::invalid_argument("non-finite music fade");
        if(track.size()>128 || track.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=std::string::npos || track.find("..")!=std::string::npos || (!track.empty() && track.front()=='.'))
            throw std::invalid_argument("invalid music member name");
        planned_music=std::make_shared<MusicState>(*music_);MusicPlan plan(command.music);
        command.music.restore_fade_bits=std::bit_cast<std::uint32_t>(restore);
        (void)planned_music->player.PlayScriptTrack(track,static_cast<std::uint32_t>(mode),fade,command.music.restore_fade_bits,plan);
        if(track.empty()){music_=std::move(planned_music);return {};}
        for(auto& c:command.music.member)if(c>='A' && c<='Z')c=static_cast<char>(c+('a'-'A'));
    } else if(call.system_id==128) {
        if(call.arguments.size()!=2)throw std::invalid_argument("invalid script music stop arguments");
        const auto mode=std::get<std::int32_t>(call.arguments[0]);
        const auto seconds=std::get<float>(call.arguments[1]);
        planned_music=std::make_shared<MusicState>(*music_);MusicStopPlan stop;MusicPlan plan(command.music,&stop);
        command.music_stop_mode=static_cast<std::uint32_t>(mode);
        command.music_stop_seconds=seconds;
        command.music_stop_threshold_bits=std::bit_cast<std::uint32_t>(seconds);
        command.target_music_operation=music_operation_;
        (void)planned_music->player.ApplyScriptStopMode(command.music_stop_mode,seconds,plan);
        music_=std::move(planned_music);
        const bool target_exists=stop.target_handle!=0u && command.target_music_operation!=0u;
        const bool physical_stop=(command.music_stop_mode==0u && stop.stop_requested) ||
            (command.music_stop_mode==1u && stop.threshold_requested);
        if(target_exists && physical_stop) {
            if(next_id_==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("media operation ID exhausted");
            command.id=++next_id_;command.requires_completion=false;
            if(command.music_stop_mode==0u)command.music_stop_seconds=stop.fade_seconds;
            if(command.music_stop_mode==1u)command.music_stop_threshold_bits=stop.threshold_bits;
            commands_.push_back(std::move(command));
        }
        return {};
    } else if(call.system_id==297) {
        if(call.arguments.size()!=1)throw std::invalid_argument("invalid movie arguments");
        command.movie=std::get<std::string>(call.arguments[0]);
        const auto& name=command.movie;
        if(name.size()<5 || name.size()>128 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=std::string::npos ||
            name.find("..")!=std::string::npos || name.front()=='.')throw std::invalid_argument("invalid movie member name");
        auto extension=name.substr(name.size()-4);
        for(auto& c:extension)if(c>='A' && c<='Z')c=static_cast<char>(c+('a'-'A'));
        if(extension!=".bik")throw std::invalid_argument("unsupported movie member extension");
    } else if(!call.arguments.empty())throw std::invalid_argument("invalid music transport arguments");
    if(next_id_==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("media operation ID exhausted");
    command.id=++next_id_;pending_=Pending{std::move(command),request.token,false,std::move(planned_music)};return {{},true};
}
std::optional<MediaCommand> MediaServices::TakeCommand() {
    if(!commands_.empty()){auto command=std::move(commands_.front());commands_.pop_front();return command;}
    if(!pending_ || pending_->dispatched)return {};
    pending_->dispatched=true;return pending_->command;
}
std::optional<MediaCompletion> MediaServices::Complete(std::uint64_t generation,std::uint64_t id,bool success,std::string error) {
    return Finish(generation,id,success,std::move(error),false);
}
std::optional<MediaCompletion> MediaServices::SkipMovie(std::uint64_t generation,std::uint64_t id){
    return Finish(generation,id,true,{},true);
}
void MediaServices::MusicTrackFinished(std::uint64_t generation,std::uint64_t operation){
    if(generation!=generation_ || operation==0u || operation!=music_operation_)return;
    MusicPlayback playback;MusicStopPlan stop;MusicPlan plan(playback,&stop);
    (void)music_->player.OnScriptTrackFinished(plan);
    if(stop.stop_requested && stop.target_handle!=0u){
        if(next_id_==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("media operation ID exhausted");
        MediaCommand command;command.generation=generation_;command.id=++next_id_;command.kind=MediaKind::stop_music;
        command.requires_completion=false;command.target_music_operation=operation;command.music_stop_mode=0u;
        command.music_stop_seconds=stop.fade_seconds;commands_.push_back(std::move(command));
    }
    if(!playback.member.empty()){
        if(playback.member.size()>128 || playback.member.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=std::string::npos || playback.member.find("..")!=std::string::npos || playback.member.front()=='.')
            throw std::invalid_argument("invalid restored music member");
        for(auto& c:playback.member)if(c>='A' && c<='Z')c=static_cast<char>(c+('a'-'A'));
        if(next_id_==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("media operation ID exhausted");
        MediaCommand command;command.generation=generation_;command.id=++next_id_;command.kind=MediaKind::play_music;
        command.requires_completion=false;command.music=std::move(playback);music_operation_=command.id;commands_.push_back(std::move(command));
    }
}
std::optional<MediaCompletion> MediaServices::Finish(std::uint64_t generation,std::uint64_t id,bool success,std::string error,bool skipped){
    if(generation!=generation_ || !pending_ || !pending_->dispatched || pending_->command.id!=id)return {};
    const auto kind=pending_->command.kind;
    if(skipped && kind!=MediaKind::movie)return {};
    if(success) {
        if(kind==MediaKind::pause_music)music_paused_=true;
        if(kind==MediaKind::resume_music)music_paused_=false;
        if(kind==MediaKind::movie){if(skipped)++movies_skipped_;else ++movies_completed_;}
        if(kind==MediaKind::play_music){music_=std::move(pending_->music);++music_started_;music_operation_=id;music_paused_=false;}
        error.clear();
    } else if(error.empty())error="platform media operation failed";
    MediaCompletion result{pending_->token,kind,std::move(error)};pending_.reset();return result;
}
void MediaServices::Cancel() {pending_.reset();commands_.clear();music_operation_=0;}
std::string_view MediaServices::MusicTrack() const{return music_->player.CurrentTrack();}
} // namespace pal4::portable
